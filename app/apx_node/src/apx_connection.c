/*****************************************************************************
 * \file      apx_connection.c
 * \author    Conny Gustafsson
 * \date      2020-04-14
 * \brief     APX client connection
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_connection.h"
#include "apx/client.h"
#include "apx/event_listener.h"
#include "apx/node_instance.h"
#include "apx/port_instance.h"
#include "apx/util.h"
#include "dtl_json.h"
#include <assert.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#if defined(MSOCKET_ENABLE_TLS)
# include "msocket_tls.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
static void apx_connection_on_connect(void *arg, apx_client_connection_t *client_connection);
static void apx_connection_on_disconnect(void *arg, apx_client_connection_t *client_connection);
static void apx_connection_on_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms);
static void apx_connection_on_error(
  void *arg, apx_client_connection_t *client_connection, apx_error_t error_code, char const *name);
static void apx_connection_on_require_port_write(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);
static void apx_connection_on_provide_port_count_change(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count);
static void apx_connection_on_require_port_count_change(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count);
static void apx_connection_emit_ndjson_line(apx_connection_t *self, char const *line);
static adt_str_t *apx_connection_json_encode_cstr(char const *str);
static void apx_connection_emit_port_count(
  apx_connection_t *self, apx_port_instance_t *port_instance, char const *direction, apx_port_count_t count);
static apx_error_t apx_connection_prepare_provide_ports(apx_connection_t *self, apx_node_instance_t *node_instance);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static uint8_t m_ambiguous_port_marker = 0u;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_connection_create(apx_connection_t *self)
{
  if (self != NULL)
  {
    apx_client_event_listener_t listener;
    self->client = apx_client_new();
    if (self->client == NULL)
    {
      return APX_MEM_ERROR;
    }
    self->ndjson_mode = false;
    adt_hash_create(&self->provide_port_lookup_table, NULL);
    MUTEX_INIT(self->mutex);
    MUTEX_INIT(self->output_mutex);
    memset(&listener, 0, sizeof(listener));
    listener.arg = (void *)self;
    listener.connected = apx_connection_on_connect;
    listener.disconnected = apx_connection_on_disconnect;
    listener.reconnecting = apx_connection_on_reconnecting;
    listener.error_notify = apx_connection_on_error;
    listener.require_port_write = apx_connection_on_require_port_write;
    listener.provide_port_count_change = apx_connection_on_provide_port_count_change;
    listener.require_port_count_change = apx_connection_on_require_port_count_change;
    apx_client_register_event_listener(self->client, &listener);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_connection_destroy(apx_connection_t *self)
{
  if (self != NULL)
  {
    if (self->client != NULL)
    {
      apx_client_delete(self->client);
      self->client = NULL;
    }
    MUTEX_LOCK(self->mutex);
    adt_hash_destroy(&self->provide_port_lookup_table);
    MUTEX_UNLOCK(self->mutex);
    MUTEX_DESTROY(self->mutex);
    MUTEX_DESTROY(self->output_mutex);
  }
}

apx_connection_t *apx_connection_new(void)
{
  apx_connection_t *self = (apx_connection_t *)malloc(sizeof(apx_connection_t));
  if (self != NULL)
  {
    apx_error_t rc = apx_connection_create(self);
    if (rc != APX_NO_ERROR)
    {
      free(self);
      self = NULL;
    }
  }
  return self;
}

void apx_connection_delete(apx_connection_t *self)
{
  if (self != NULL)
  {
    apx_connection_destroy(self);
    free(self);
  }
}

void apx_connection_set_ndjson_mode(apx_connection_t *self, bool enabled)
{
  if (self != NULL)
  {
    self->ndjson_mode = enabled;
  }
}

bool apx_connection_is_ndjson_mode(apx_connection_t const *self)
{
  if (self != NULL)
  {
    return self->ndjson_mode;
  }
  return false;
}

apx_error_t apx_connection_set_reconnect_config(apx_connection_t *self, apx_client_reconnect_config_t const *config)
{
  if (self != NULL)
  {
    return apx_client_set_reconnect_config(self->client, config);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_connection_disconnect(apx_connection_t *self)
{
  if (self != NULL)
  {
    apx_client_disconnect(self->client);
  }
}

apx_error_t apx_connection_attach_node(apx_connection_t *self, adt_str_t *apx_definition)
{
  return apx_connection_attach_node_signed(self, apx_definition, RMF_SIGNATURE_TYPE_NONE, NULL);
}

apx_error_t apx_connection_attach_node_signed(
  apx_connection_t *self, adt_str_t *apx_definition, rmf_signature_type_t sig_type, uint8_t const *sig_data)
{
  if ((self != NULL) && (apx_definition != NULL))
  {
    MUTEX_LOCK(self->mutex);
    apx_error_t retval = apx_client_build_node(self->client, adt_str_cstr(apx_definition));
    if (retval == APX_NO_ERROR)
    {
      apx_node_instance_t *node_instance = apx_client_get_last_attached_node(self->client);
      if (node_instance != NULL)
      {
        if (sig_type != RMF_SIGNATURE_TYPE_NONE && sig_data != NULL)
        {
          apx_node_instance_set_signature(node_instance, sig_type, sig_data);
          apx_client_set_rmf_proto_id(self->client, RMF_PROTOCOL_VERSION_ID_1_1);
        }
        retval = apx_connection_prepare_provide_ports(self, node_instance);
      }
      else
      {
        retval = APX_NULL_PTR_ERROR;
      }
    }
    MUTEX_UNLOCK(self->mutex);
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

int32_t apx_connection_get_last_error_line(apx_connection_t *self)
{
  if (self != NULL)
  {
    return apx_client_get_error_line(self->client);
  }
  return -1;
}

int32_t apx_connection_get_last_error_column(apx_connection_t *self)
{
  if (self != NULL)
  {
    int32_t column;
    MUTEX_LOCK(self->mutex);
    column = apx_client_get_error_column(self->client);
    MUTEX_UNLOCK(self->mutex);
    return column;
  }
  return -1;
}

adt_str_t *apx_connection_format_parse_error(apx_connection_t *self, char const *file_name)
{
  if (self != NULL)
  {
    adt_str_t *diagnostic;
    MUTEX_LOCK(self->mutex);
    diagnostic = apx_client_format_parse_error(self->client, file_name);
    MUTEX_UNLOCK(self->mutex);
    return diagnostic;
  }
  return NULL;
}

int32_t apx_connection_num_warnings(apx_connection_t *self)
{
  if (self != NULL)
  {
    int32_t num_warnings;
    MUTEX_LOCK(self->mutex);
    num_warnings = apx_client_num_warnings(self->client);
    MUTEX_UNLOCK(self->mutex);
    return num_warnings;
  }
  return -1;
}

apx_parser_warning_t const *apx_connection_get_warning(apx_connection_t *self, int32_t index)
{
  if (self != NULL)
  {
    apx_parser_warning_t const *warning;
    MUTEX_LOCK(self->mutex);
    warning = apx_client_get_warning(self->client, index);
    MUTEX_UNLOCK(self->mutex);
    return warning;
  }
  return NULL;
}

apx_error_t apx_connection_get_last_error(apx_connection_t *self)
{
  if (self != NULL)
  {
    return apx_client_get_last_error(self->client);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

char const *apx_connection_get_last_error_node(apx_connection_t *self)
{
  if (self != NULL)
  {
    return apx_client_get_last_error_node(self->client);
  }
  return NULL;
}

apx_node_instance_t *apx_connection_get_last_attached_node(apx_connection_t *self)
{
  if (self != NULL)
  {
    return apx_client_get_last_attached_node(self->client);
  }
  return NULL;
}

#ifndef _WIN32
apx_error_t apx_connection_connect_unix(apx_connection_t *self, const char *socket_path)
{
  if (self != NULL)
  {
    return apx_client_connect_unix(self->client, socket_path);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_connection_connect_vsock(apx_connection_t *self, uint32_t cid, uint32_t port)
{
  if (self != NULL)
  {
    return apx_client_connect_vsock(self->client, cid, port);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}
#endif

apx_error_t apx_connection_connect_tcp(apx_connection_t *self, const char *address, uint16_t port)
{
  if (self != NULL)
  {
    return apx_client_connect_tcp(self->client, address, port);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_connection_connect_tls(
  apx_connection_t *self, const char *address, uint16_t port, const msocket_tls_config_t *tls_config)
{
  if (self != NULL)
  {
    return apx_client_connect_tls(self->client, address, port, tls_config);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_connection_write_provide_port_data(
  apx_connection_t *self, const char *provide_port_name, dtl_dv_t *dv_value)
{
  if ((self != NULL) && (provide_port_name != NULL) && (dv_value != NULL))
  {
    apx_error_t result;
    MUTEX_LOCK(self->mutex);
    void *entry = adt_hash_value(&self->provide_port_lookup_table, provide_port_name);
    if (entry == NULL)
    {
      MUTEX_UNLOCK(self->mutex);
      return APX_INVALID_NAME_ERROR;
    }
    if (entry == (void *)&m_ambiguous_port_marker)
    {
      MUTEX_UNLOCK(self->mutex);
      return APX_AMBIGUOUS_NODE_ERROR;
    }
    apx_port_instance_t *port_instance = (apx_port_instance_t *)entry;
    result = apx_client_write_port_data(self->client, port_instance, dv_value);
    MUTEX_UNLOCK(self->mutex);
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void apx_connection_emit_ndjson_line(apx_connection_t *self, char const *line)
{
  assert(self != NULL);
  assert(line != NULL);
  MUTEX_LOCK(self->output_mutex);
  fputs(line, stdout);
  fputc('\n', stdout);
  fflush(stdout);
  MUTEX_UNLOCK(self->output_mutex);
}

static adt_str_t *apx_connection_json_encode_cstr(char const *str)
{
  dtl_sv_t *sv = dtl_sv_make_cstr((str != NULL) ? str : "");
  if (sv == NULL)
  {
    return NULL;
  }
  adt_str_t *encoded = dtl_json_dumps((dtl_dv_t *)sv, 0, false);
  dtl_dec_ref(sv);
  return encoded;
}

static void apx_connection_emit_port_count(
  apx_connection_t *self, apx_port_instance_t *port_instance, char const *direction, apx_port_count_t count)
{
  if ((self == NULL) || (!self->ndjson_mode) || (port_instance == NULL) || (direction == NULL))
  {
    return;
  }
  apx_node_instance_t *node_instance = apx_port_instance_parent(port_instance);
  char const *node_name = (node_instance != NULL) ? apx_node_instance_get_name(node_instance) : "";
  char const *port_name = apx_port_instance_name(port_instance);
  if (port_name == NULL)
  {
    return;
  }
  adt_str_t *encoded_node = apx_connection_json_encode_cstr(node_name);
  adt_str_t *encoded_port = apx_connection_json_encode_cstr(port_name);
  if ((encoded_node != NULL) && (encoded_port != NULL))
  {
    adt_str_t line;
    adt_str_create(&line);
    char count_buf[32];
    (void)snprintf(count_buf, sizeof(count_buf), "%u", (unsigned int)count);
    adt_str_append_cstr(&line, "{\"event\":\"port_count\",\"node\":");
    adt_str_append(&line, encoded_node);
    adt_str_append_cstr(&line, ",\"port\":");
    adt_str_append(&line, encoded_port);
    adt_str_append_cstr(&line, ",\"direction\":\"");
    adt_str_append_cstr(&line, direction);
    adt_str_append_cstr(&line, "\",\"count\":");
    adt_str_append_cstr(&line, count_buf);
    adt_str_append_cstr(&line, "}");
    apx_connection_emit_ndjson_line(self, adt_str_cstr(&line));
    adt_str_destroy(&line);
  }
  if (encoded_node != NULL)
  {
    adt_str_delete(encoded_node);
  }
  if (encoded_port != NULL)
  {
    adt_str_delete(encoded_port);
  }
}

static void apx_connection_on_connect(void *arg, apx_client_connection_t *client_connection)
{
  apx_connection_t *self = (apx_connection_t *)arg;
  (void)client_connection;
  if (self == NULL)
  {
    return;
  }
  if (self->ndjson_mode)
  {
    apx_connection_emit_ndjson_line(self, "{\"event\":\"connected\"}");
  }
  else
  {
    MUTEX_LOCK(self->output_mutex);
    printf("[APX-CONNECTION] connected to APX server\n");
    fflush(stdout);
    MUTEX_UNLOCK(self->output_mutex);
  }
}

static void apx_connection_on_disconnect(void *arg, apx_client_connection_t *client_connection)
{
  apx_connection_t *self = (apx_connection_t *)arg;
  (void)client_connection;
  if (self == NULL)
  {
    return;
  }
  if (self->ndjson_mode)
  {
    apx_connection_emit_ndjson_line(self, "{\"event\":\"disconnected\"}");
  }
  else
  {
    MUTEX_LOCK(self->output_mutex);
    printf("[APX-CONNECTION] Disconnected from APX server\n");
    fflush(stdout);
    MUTEX_UNLOCK(self->output_mutex);
  }
}

static void apx_connection_on_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms)
{
  apx_connection_t *self = (apx_connection_t *)arg;
  if (self == NULL)
  {
    return;
  }
  if (self->ndjson_mode)
  {
    char line[128];
    (void)snprintf(line, sizeof(line), "{\"event\":\"reconnecting\",\"attempt\":%u,\"delay_ms\":%u}",
      (unsigned int)attempt, (unsigned int)delay_ms);
    apx_connection_emit_ndjson_line(self, line);
  }
  else
  {
    MUTEX_LOCK(self->output_mutex);
    printf("[APX-CONNECTION] Reconnecting (attempt=%u, delay=%u ms)\n", (unsigned int)attempt, (unsigned int)delay_ms);
    fflush(stdout);
    MUTEX_UNLOCK(self->output_mutex);
  }
}

static void apx_connection_on_error(
  void *arg, apx_client_connection_t *client_connection, apx_error_t error_code, char const *name)
{
  apx_connection_t *self = (apx_connection_t *)arg;
  (void)client_connection;
  if (self == NULL)
  {
    return;
  }
  if (self->ndjson_mode)
  {
    adt_str_t *encoded_msg = apx_connection_json_encode_cstr(apx_strerror(error_code));
    if (encoded_msg != NULL)
    {
      adt_str_t line;
      adt_str_create(&line);
      char code_buf[32];
      (void)snprintf(code_buf, sizeof(code_buf), "%d", (int)error_code);
      adt_str_append_cstr(&line, "{\"event\":\"error\"");
      if ((name != NULL) && (name[0] != '\0'))
      {
        adt_str_t *encoded_name = apx_connection_json_encode_cstr(name);
        if (encoded_name != NULL)
        {
          adt_str_append_cstr(&line, ",\"node\":");
          adt_str_append(&line, encoded_name);
          adt_str_delete(encoded_name);
        }
      }
      adt_str_append_cstr(&line, ",\"code\":");
      adt_str_append_cstr(&line, code_buf);
      adt_str_append_cstr(&line, ",\"message\":");
      adt_str_append(&line, encoded_msg);
      adt_str_append_cstr(&line, "}");
      apx_connection_emit_ndjson_line(self, adt_str_cstr(&line));
      adt_str_destroy(&line);
      adt_str_delete(encoded_msg);
    }
  }
  else
  {
    MUTEX_LOCK(self->output_mutex);
    if ((name != NULL) && (strlen(name) > 0u))
    {
      printf("[APX-CONNECTION] Server error for node '%s': %s (%d)\n", name, apx_strerror(error_code), (int)error_code);
    }
    else
    {
      printf("[APX-CONNECTION] Server error: %s (%d)\n", apx_strerror(error_code), (int)error_code);
    }
    fflush(stdout);
    MUTEX_UNLOCK(self->output_mutex);
  }
}

static void apx_connection_on_require_port_write(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size)
{
  apx_connection_t *self = (apx_connection_t *)arg;
  (void)data;
  (void)size;
  if ((self != NULL) && (port_instance != NULL))
  {
    apx_error_t result;
    char const *port_name;
    char const *node_name = "";
    dtl_dv_t *dv = NULL;
    MUTEX_LOCK(self->mutex);
    apx_node_instance_t *node_instance = apx_port_instance_parent(port_instance);
    if (node_instance != NULL)
    {
      if (apx_node_instance_has_require_port_count_data(node_instance))
      {
        apx_port_count_t const port_count = apx_port_instance_connection_count(port_instance);
        if (port_count == 0u)
        {
          MUTEX_UNLOCK(self->mutex);
          return;
        }
      }
      char const *name = apx_node_instance_get_name(node_instance);
      if (name != NULL)
      {
        node_name = name;
      }
    }
    port_name = apx_port_instance_name(port_instance);
    result = apx_client_read_port_data(self->client, port_instance, &dv);
    MUTEX_UNLOCK(self->mutex);
    if (result != APX_NO_ERROR)
    {
      if (self->ndjson_mode)
      {
        fprintf(stderr, "apx_client_read_port_data failed with error code %d\n", (int)result);
        fflush(stderr);
      }
      else
      {
        MUTEX_LOCK(self->output_mutex);
        printf("apx_client_read_port_data failed with error code %d\n", (int)result);
        fflush(stdout);
        MUTEX_UNLOCK(self->output_mutex);
      }
      return;
    }
    if ((dv != NULL) && (port_name != NULL))
    {
      adt_str_t *value = dtl_json_dumps(dv, 0, false);
      if (value != NULL)
      {
        if (self->ndjson_mode)
        {
          adt_str_t *encoded_node = apx_connection_json_encode_cstr(node_name);
          adt_str_t *encoded_port = apx_connection_json_encode_cstr(port_name);
          if ((encoded_node != NULL) && (encoded_port != NULL))
          {
            adt_str_t line;
            adt_str_create(&line);
            adt_str_append_cstr(&line, "{\"event\":\"signal\",\"node\":");
            adt_str_append(&line, encoded_node);
            adt_str_append_cstr(&line, ",\"port\":");
            adt_str_append(&line, encoded_port);
            adt_str_append_cstr(&line, ",\"value\":");
            adt_str_append(&line, value);
            adt_str_append_cstr(&line, "}");
            apx_connection_emit_ndjson_line(self, adt_str_cstr(&line));
            adt_str_destroy(&line);
          }
          if (encoded_node != NULL)
          {
            adt_str_delete(encoded_node);
          }
          if (encoded_port != NULL)
          {
            adt_str_delete(encoded_port);
          }
        }
        else
        {
          MUTEX_LOCK(self->output_mutex);
          printf("\"%s\": %s\n", port_name, adt_str_cstr(value));
          fflush(stdout);
          MUTEX_UNLOCK(self->output_mutex);
        }
        adt_str_delete(value);
      }
    }
    if (dv != NULL)
    {
      dtl_dec_ref(dv);
    }
  }
}

static void apx_connection_on_provide_port_count_change(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  apx_connection_emit_port_count((apx_connection_t *)arg, port_instance, "provide", count);
}

static void apx_connection_on_require_port_count_change(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  apx_connection_emit_port_count((apx_connection_t *)arg, port_instance, "require", count);
}

static apx_error_t apx_connection_prepare_provide_ports(apx_connection_t *self, apx_node_instance_t *node_instance)
{
  apx_error_t retval = APX_NO_ERROR;
  if ((self != NULL) && (node_instance != NULL))
  {
    apx_size_t num_provide_ports;
    apx_port_id_t port_id;
    num_provide_ports = apx_node_instance_get_num_provide_ports(node_instance);
    for (port_id = 0; port_id < num_provide_ports; port_id++)
    {
      char const *port_name = NULL;
      apx_port_instance_t *port_instance = apx_node_instance_get_provide_port(node_instance, port_id);
      if (port_instance != NULL)
      {
        port_name = apx_port_instance_name(port_instance);
      }

      if (port_name == NULL)
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
      void *existing = adt_hash_value(&self->provide_port_lookup_table, port_name);
      if (existing == NULL)
      {
        adt_hash_set(&self->provide_port_lookup_table, port_name, (void *)port_instance);
      }
      else
      {
        char const *node_name = apx_node_instance_get_name(node_instance);
        if (existing == (void *)&m_ambiguous_port_marker)
        {
          fprintf(stderr, "Warning: Provide-port '%s' in node '%s' is ambiguous and cannot be controlled via JSON\n",
            port_name, (node_name != NULL) ? node_name : "<unknown>");
        }
        else
        {
          apx_port_instance_t *first_port = (apx_port_instance_t *)existing;
          apx_node_instance_t *first_node_instance = apx_port_instance_parent(first_port);
          char const *first_node =
            (first_node_instance != NULL) ? apx_node_instance_get_name(first_node_instance) : "<unknown>";
          fprintf(stderr,
            "Warning: Ambiguous provide-port '%s' defined by multiple nodes ('%s' and '%s'); it cannot be controlled "
            "via JSON\n",
            port_name, (first_node != NULL) ? first_node : "<unknown>", (node_name != NULL) ? node_name : "<unknown>");
          adt_hash_set(&self->provide_port_lookup_table, port_name, (void *)&m_ambiguous_port_marker);
        }
        fflush(stderr);
      }
    }
  }
  else
  {
    retval = APX_INVALID_ARGUMENT_ERROR;
  }
  return retval;
}
