/*****************************************************************************
 * \file      client.c
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX client class
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/client.h"
#include "apx/client_connection.h"
#include "apx/client_internal.h"
#include "apx/compress.h"
#include "apx/file_manager.h"
#include "apx/node_data.h"
#include "apx/node_instance.h"
#include "apx/node_manager.h"
#include "apx/parser.h"
#include "apx/socket_client_connection.h"
#include "apx/util.h"
#include "apx/vm.h"
#include "dtl_sv.h"
#include "fileutil.h"
#include "msocket.h"
#include <assert.h>
#include <limits.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(MSOCKET_ENABLE_TLS)
# include "msocket_tls.h"
#endif
#include "adt_ary.h"
#include "adt_bytearray.h"
#include "adt_hash.h"
#include "adt_list.h"
#include "apx/compiler.h"
#include "apx/event_listener.h"
#include "pack.h"
#ifdef UNIT_TEST
# include "testsocket.h"
#endif
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define MAX_STACK_BUFFER_SIZE 256u

typedef enum apx_client_transport_kind_tag
{
  APX_CLIENT_TRANSPORT_NONE = 0,
  APX_CLIENT_TRANSPORT_TCP,
  APX_CLIENT_TRANSPORT_TLS,
  APX_CLIENT_TRANSPORT_UNIX,
  APX_CLIENT_TRANSPORT_VSOCK
} apx_client_transport_kind_t;

typedef struct apx_client_reconnect_state_tag
{
  MUTEX_T mutex;
  COND_T cond;
  COND_T state_cond;
  COND_T cancel_cond;
  apx_client_reconnect_config_t config;
  apx_client_transport_kind_t transport_kind;
  char *address;
  uint16_t tcp_port;
  uint32_t vsock_cid;
  uint32_t vsock_port;
  bool has_tls_config;
  char *tls_ca_cert_path;
  char *tls_client_cert_path;
  char *tls_client_key_path;
  uint32_t tls_handshake_timeout_ms;
  bool stop_requested;
  bool manual_disconnect;
  bool reconnect_needed;
  uint32_t jitter_seed;
#ifndef UNIT_TEST
  THREAD_T thread;
  bool thread_started;
  apx_client_socket_connection_t *pending_conn;
  uint32_t cancel_refcount;
#endif
} apx_client_reconnect_state_t;

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void apx_client_trigger_connected_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection);
static void apx_client_trigger_disconnected_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection);
static void apx_client_trigger_error_event_on_listeners(
  apx_client_t *self, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static void apx_client_trigger_port_write_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection,
  apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);
static void apx_client_trigger_reconnecting_event_on_listeners(apx_client_t *self, uint32_t attempt, uint32_t delay_ms);
static void apx_client_trigger_port_count_change_on_listeners(
  apx_client_t *self, apx_port_instance_t *port_instance, apx_port_count_t count);
static void apx_client_attach_local_nodes_to_connection(apx_client_t *self);
static apx_error_t validate_definition_protocol(apx_client_t *self);
static apx_client_reconnect_state_t *reconnect_state_new(void);
static void reconnect_state_delete(apx_client_reconnect_state_t *state);
static void reconnect_state_clear_target(apx_client_reconnect_state_t *state);
#ifndef UNIT_TEST
static apx_error_t reconnect_state_set_target(apx_client_reconnect_state_t *state,
  apx_client_transport_kind_t transport_kind, char const *address, uint16_t tcp_port, uint32_t vsock_cid,
  uint32_t vsock_port, apx_client_tls_config_t const *tls_config);
static apx_error_t client_dial_current_target(apx_client_t *self);
static apx_error_t client_start_reconnect_thread_if_needed(apx_client_t *self);
static void client_stop_reconnect_thread(apx_client_t *self);
static THREAD_PROTO(reconnect_thread_main, arg);
static uint32_t apply_backoff_jitter(apx_client_reconnect_state_t *state, uint32_t delay_ms, bool use_jitter);
static apx_error_t client_connect_with_target(apx_client_t *self, apx_client_transport_kind_t transport_kind,
  char const *address, uint16_t tcp_port, uint32_t vsock_cid, uint32_t vsock_port,
  apx_client_tls_config_t const *tls_config);
#endif
static char *read_text_file_alloc(char const *path);

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_client_create(apx_client_t *self)
{
  if (self != NULL)
  {
    self->event_listeners = adt_list_new(apx_client_event_listener_vdelete);
    if (self->event_listeners == NULL)
    {
      return APX_MEM_ERROR;
    }
    self->connection = (apx_client_connection_t *)NULL;
    self->vm = (apx_vm_t *)NULL;
    self->node_manager = apx_node_manager_new(APX_CLIENT_MODE);
    if (self->node_manager == NULL)
    {
      adt_list_delete(self->event_listeners);
      self->event_listeners = NULL;
      return APX_MEM_ERROR;
    }
    self->reconnect = reconnect_state_new();
    if (self->reconnect == NULL)
    {
      apx_node_manager_delete(self->node_manager);
      self->node_manager = NULL;
      adt_list_delete(self->event_listeners);
      self->event_listeners = NULL;
      return APX_MEM_ERROR;
    }
    self->is_connected = false;
    self->rmf_version_id = RMF_PROTOCOL_VERSION_ID_1_1;
    MUTEX_INIT(self->lock);
    MUTEX_INIT(self->event_listener_lock);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_client_destroy(apx_client_t *self)
{
  if (self != NULL)
  {
    apx_client_disconnect(self);
    MUTEX_LOCK(self->lock);
    apx_client_connection_t *conn = self->connection;
    self->connection = NULL;
    MUTEX_UNLOCK(self->lock);
    if (conn != NULL)
    {
      apx_connection_base_delete(&conn->base);
    }
    MUTEX_LOCK(self->event_listener_lock);
    adt_list_delete(self->event_listeners);
    self->event_listeners = NULL;
    MUTEX_UNLOCK(self->event_listener_lock);
    if (self->node_manager != NULL)
    {
      apx_node_manager_delete(self->node_manager);
      self->node_manager = NULL;
    }
    if (self->vm != NULL)
    {
      apx_vm_delete(self->vm);
      self->vm = NULL;
    }
    if (self->reconnect != NULL)
    {
      reconnect_state_delete(self->reconnect);
      self->reconnect = NULL;
    }
    MUTEX_DESTROY(self->lock);
    MUTEX_DESTROY(self->event_listener_lock);
  }
}

apx_client_t DLL_PUBLIC *apx_client_new(void)
{
  apx_client_t *self = (apx_client_t *)malloc(sizeof(apx_client_t));
  if (self != NULL)
  {
    apx_error_t result = apx_client_create(self);
    if (result != APX_NO_ERROR)
    {
      free(self);
      self = NULL;
    }
  }
  return self;
}

void DLL_PUBLIC apx_client_delete(apx_client_t *self)
{
  if (self != NULL)
  {
    apx_client_destroy(self);
    free(self);
  }
}

void DLL_PUBLIC apx_client_vdelete(void *arg) { apx_client_delete((apx_client_t *)arg); }

void apx_client_reconnect_config_init(apx_client_reconnect_config_t *config)
{
  if (config != NULL)
  {
    memset(config, 0, sizeof(*config));
    config->enabled = true;
    config->retry_initial_connect = true;
    config->initial_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS;
    config->max_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS;
    config->max_attempts = 0u;
    config->connect_timeout_ms = APX_CLIENT_RECONNECT_DEFAULT_CONNECT_TIMEOUT_MS;
    config->jitter = true;
  }
}

apx_error_t apx_client_set_reconnect_config(apx_client_t *self, apx_client_reconnect_config_t const *config)
{
  if ((self == NULL) || (self->reconnect == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_client_reconnect_config_t next;
  if (config == NULL)
  {
    memset(&next, 0, sizeof(next));
    next.enabled = false;
    next.initial_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS;
    next.max_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS;
    next.connect_timeout_ms = APX_CLIENT_RECONNECT_DEFAULT_CONNECT_TIMEOUT_MS;
    next.jitter = true;
  }
  else
  {
    next = *config;
    if (next.enabled)
    {
      if (next.initial_delay_ms == 0u)
      {
        next.initial_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS;
      }
      if (next.max_delay_ms == 0u)
      {
        next.max_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS;
      }
      if (next.max_delay_ms < next.initial_delay_ms)
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
    }
  }
  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  state->config = next;
  MUTEX_UNLOCK(state->mutex);
  return APX_NO_ERROR;
}

apx_error_t apx_client_get_reconnect_config(apx_client_t const *self, apx_client_reconnect_config_t *config)
{
  if ((self == NULL) || (self->reconnect == NULL) || (config == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  *config = state->config;
  MUTEX_UNLOCK(state->mutex);
  return APX_NO_ERROR;
}

bool apx_client_is_connected(apx_client_t const *self)
{
  if (self == NULL)
  {
    return false;
  }
  apx_client_t *mutable_self = (apx_client_t *)self;
  MUTEX_LOCK(mutable_self->lock);
  bool const connected = mutable_self->is_connected;
  MUTEX_UNLOCK(mutable_self->lock);
  return connected;
}

bool apx_client_wait_connected(apx_client_t *self, uint32_t timeout_ms)
{
  if ((self == NULL) || (self->reconnect == NULL))
  {
    return false;
  }
  if (apx_client_is_connected(self))
  {
    return true;
  }
  if (timeout_ms == 0u)
  {
    return false;
  }
  uint64_t const deadline_ns = apx_get_monotonic_time_ns() + ((uint64_t)timeout_ms * 1000000ULL);
  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  while (!apx_client_is_connected(self) && !state->stop_requested)
  {
    uint64_t const now_ns = apx_get_monotonic_time_ns();
    if (now_ns >= deadline_ns)
    {
      break;
    }
    uint64_t const rem_ms_64 = (deadline_ns - now_ns + 999999ULL) / 1000000ULL;
    uint32_t const wait_ms = (rem_ms_64 > 50ULL) ? 50u : (uint32_t)rem_ms_64;
    bool timed_out = false;
    COND_TIMEDWAIT_MS(state->state_cond, state->mutex, wait_ms, timed_out);
    (void)timed_out;
  }
  MUTEX_UNLOCK(state->mutex);
  return apx_client_is_connected(self);
}

#ifdef UNIT_TEST
apx_error_t apx_client_connect_testsocket(apx_client_t *self, struct testsocket_tag *socket_object)
{
  if (self != NULL)
  {
    apx_error_t const protocol_error = validate_definition_protocol(self);
    if (protocol_error != APX_NO_ERROR)
    {
      return protocol_error;
    }
    if (self->reconnect != NULL)
    {
      MUTEX_LOCK(self->reconnect->mutex);
      self->reconnect->stop_requested = false;
      self->reconnect->manual_disconnect = false;
      MUTEX_UNLOCK(self->reconnect->mutex);
    }
    apx_client_socket_connection_t *socketConnection =
      apx_client_socket_connection_new(socket_object, APX_CONNECTION_TYPE_DEFAULT);
    if (socketConnection)
    {
      apx_error_t result;
      apx_client_attach_connection(self, &socketConnection->base);
      result = APX_NO_ERROR;
      if (result == APX_NO_ERROR)
      {
        MUTEX_LOCK(self->lock);
        self->is_connected = true;
        MUTEX_UNLOCK(self->lock);
        if (self->reconnect != NULL)
        {
          MUTEX_LOCK(self->reconnect->mutex);
          COND_BROADCAST(self->reconnect->state_cond);
          MUTEX_UNLOCK(self->reconnect->mutex);
        }
        testsocket_on_connect(socket_object);
      }
      return result;
    }
  }
  return APX_INVALID_ARGUMENT_ERROR;
}
#else

apx_error_t apx_client_connect(apx_client_t *self, char const *endpoint)
{
  if ((self == NULL) || (endpoint == NULL) || (*endpoint == '\0'))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (strncmp(endpoint, "vsock://", 8u) == 0)
  {
# ifndef _WIN32
    uint32_t cid = 0u;
    uint32_t port = 0u;
    if (msocket_parse_vsock_endpoint(endpoint, &cid, &port) != MSOCKET_NO_ERROR)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    uint32_t const connect_port = (port != 0u) ? port : APX_CLIENT_DEFAULT_VSOCK_PORT;
    return apx_client_connect_vsock(self, cid, connect_port);
# else
    return APX_UNSUPPORTED_ERROR;
# endif
  }

  adt_str_t *address = NULL;
  uint16_t port = 0u;
  msocket_endpoint_type_t const endpoint_type = msocket_parse_endpoint(endpoint, &address, &port);
  if ((endpoint_type == MSOCKET_ENDPOINT_UNKNOWN) || (endpoint_type == MSOCKET_ENDPOINT_ERROR) || (address == NULL))
  {
    if (address != NULL)
    {
      adt_str_delete(address);
    }
    return APX_INVALID_ARGUMENT_ERROR;
  }

  apx_error_t rc = APX_UNSUPPORTED_ERROR;
  if ((endpoint_type == MSOCKET_ENDPOINT_IPV4) || (endpoint_type == MSOCKET_ENDPOINT_IPV6) ||
    (endpoint_type == MSOCKET_ENDPOINT_NAME))
  {
    uint16_t const connect_port = (port != 0u) ? port : (uint16_t)APX_CLIENT_DEFAULT_TCP_PORT;
    rc = apx_client_connect_tcp(self, adt_str_cstr(address), connect_port);
  }
# ifndef _WIN32
  else if (endpoint_type == MSOCKET_ENDPOINT_FILE)
  {
    rc = apx_client_connect_unix(self, adt_str_cstr(address));
  }
# endif

  adt_str_delete(address);
  return rc;
}

apx_error_t apx_client_connect_tls_endpoint(
  apx_client_t *self, char const *endpoint, apx_client_tls_config_t const *tls_config)
{
  if ((self == NULL) || (endpoint == NULL) || (*endpoint == '\0') || (tls_config == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (strncmp(endpoint, "vsock://", 8u) == 0)
  {
    return APX_UNSUPPORTED_ERROR;
  }

  adt_str_t *address = NULL;
  uint16_t port = 0u;
  msocket_endpoint_type_t const endpoint_type = msocket_parse_endpoint(endpoint, &address, &port);
  if ((endpoint_type == MSOCKET_ENDPOINT_UNKNOWN) || (endpoint_type == MSOCKET_ENDPOINT_ERROR) || (address == NULL))
  {
    if (address != NULL)
    {
      adt_str_delete(address);
    }
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((endpoint_type != MSOCKET_ENDPOINT_IPV4) && (endpoint_type != MSOCKET_ENDPOINT_IPV6) &&
    (endpoint_type != MSOCKET_ENDPOINT_NAME))
  {
    adt_str_delete(address);
    return APX_UNSUPPORTED_ERROR;
  }

  uint16_t const connect_port = (port != 0u) ? port : (uint16_t)APX_CLIENT_DEFAULT_TLS_PORT;
  apx_error_t const rc =
    client_connect_with_target(self, APX_CLIENT_TRANSPORT_TLS, adt_str_cstr(address), connect_port, 0u, 0u, tls_config);
  adt_str_delete(address);
  return rc;
}

/**
 * On connection error, the user can retrieve the actual error using errno on Linux and WSAGetLastError on Windows
 */
apx_error_t apx_client_connect_tcp(apx_client_t *self, const char *address, uint16_t port)
{
  if ((self == NULL) || (address == NULL) || (*address == '\0'))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return client_connect_with_target(self, APX_CLIENT_TRANSPORT_TCP, address, port, 0u, 0u, NULL);
}

apx_error_t apx_client_connect_tls(
  apx_client_t *self, const char *address, uint16_t port, const msocket_tls_config_t *tls_config)
{
# if defined(MSOCKET_ENABLE_TLS)
  if ((self == NULL) || (address == NULL) || (*address == '\0') || (tls_config == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_client_tls_config_t wrapped;
  wrapped.ca_cert_path = tls_config->ca_cert_path;
  wrapped.client_cert_path = tls_config->client_cert_path;
  wrapped.client_key_path = tls_config->client_key_path;
  wrapped.handshake_timeout_ms = tls_config->handshake_timeout_ms;
  return client_connect_with_target(self, APX_CLIENT_TRANSPORT_TLS, address, port, 0u, 0u, &wrapped);
# else
  (void)self;
  (void)address;
  (void)port;
  (void)tls_config;
  return APX_NOT_IMPLEMENTED_ERROR;
# endif
}

# ifndef _WIN32
apx_error_t apx_client_connect_unix(apx_client_t *self, const char *socket_path)
{
  if ((self == NULL) || (socket_path == NULL) || (*socket_path == '\0'))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return client_connect_with_target(self, APX_CLIENT_TRANSPORT_UNIX, socket_path, 0u, 0u, 0u, NULL);
}

apx_error_t apx_client_connect_vsock(apx_client_t *self, uint32_t cid, uint32_t port)
{
  if ((self == NULL) || (port == 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return client_connect_with_target(self, APX_CLIENT_TRANSPORT_VSOCK, NULL, 0u, cid, port, NULL);
}
# endif

#endif

void apx_client_disconnect(apx_client_t *self)
{
  if (self == NULL)
  {
    return;
  }
  if (self->reconnect != NULL)
  {
    apx_client_reconnect_state_t *state = self->reconnect;
    MUTEX_LOCK(state->mutex);
    state->stop_requested = true;
    state->manual_disconnect = true;
    state->reconnect_needed = false;
    COND_BROADCAST(state->cond);
    COND_BROADCAST(state->state_cond);
    MUTEX_UNLOCK(state->mutex);
#ifndef UNIT_TEST
    client_stop_reconnect_thread(self);
#endif
  }

  MUTEX_LOCK(self->lock);
  apx_client_connection_t *conn = self->connection;
  self->connection = NULL;
  self->is_connected = false;
  MUTEX_UNLOCK(self->lock);

  if (conn != NULL)
  {
    apx_connection_base_stop(&conn->base);
    apx_connection_base_close(&conn->base);
  }
  if (self->node_manager != NULL)
  {
    apx_node_manager_on_client_disconnected(self->node_manager);
  }
  if (conn != NULL)
  {
    apx_connection_base_delete(&conn->base);
  }
}


void *apx_client_register_event_listener(apx_client_t *self, struct apx_client_event_listener_tag *listener)
{
  if ((self != NULL) && (listener != NULL))
  {
    void *handle = (void *)apx_client_event_listener_clone(listener);
    if (handle != NULL)
    {
      MUTEX_LOCK(self->event_listener_lock);
      adt_list_insert(self->event_listeners, handle);
      MUTEX_UNLOCK(self->event_listener_lock);
    }
    return handle;
  }
  return NULL;
}


void apx_client_unregister_event_listener(apx_client_t *self, void *handle)
{
  if ((self != NULL) && (handle != NULL))
  {
    bool deleteSuccess = false;
    MUTEX_LOCK(self->event_listener_lock);
    deleteSuccess = adt_list_remove(self->event_listeners, handle);
    MUTEX_UNLOCK(self->event_listener_lock);
    if (deleteSuccess)
    {
      apx_client_event_listener_vdelete(handle);
    }
  }
}

int32_t apx_client_get_num_attached_nodes(apx_client_t *self)
{
  if (self != NULL)
  {
    int32_t retval;
    MUTEX_LOCK(self->lock);
    retval = (int32_t)apx_node_manager_length(self->node_manager);
    MUTEX_UNLOCK(self->lock);
    return retval;
  }
  return -1;
}

int32_t apx_client_get_num_event_listeners(apx_client_t *self)
{
  if (self != NULL)
  {
    int32_t retval;
    MUTEX_LOCK(self->event_listener_lock);
    retval = adt_list_length(self->event_listeners);
    MUTEX_UNLOCK(self->event_listener_lock);
    return retval;
  }
  return -1;
}

void apx_client_attach_connection(apx_client_t *self, apx_client_connection_t *connection)
{
  if ((self != NULL) && (connection != NULL))
  {
    MUTEX_LOCK(self->lock);
    apx_client_connection_t *old_connection = NULL;
    if ((self->connection != NULL) && (self->connection != connection))
    {
      old_connection = self->connection;
    }
    self->connection = connection;
    rmf_version_id_t const version_id = self->rmf_version_id;
    MUTEX_UNLOCK(self->lock);

    if (old_connection != NULL)
    {
      apx_connection_base_stop(&old_connection->base);
      apx_connection_base_close(&old_connection->base);
      apx_connection_base_delete(&old_connection->base);
    }
    if (version_id != 0)
    {
      apx_client_connection_set_rmf_proto_id(connection, version_id);
    }
    apx_client_connection_set_client(connection, self);
    apx_client_connection_attach_node_manager(connection, self->node_manager);
    apx_client_attach_local_nodes_to_connection(self);
  }
}

void apx_client_set_rmf_proto_id(apx_client_t *self, rmf_version_id_t version_id)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->rmf_version_id = version_id;
    if (self->connection != NULL)
    {
      apx_client_connection_set_rmf_proto_id(self->connection, version_id);
    }
    MUTEX_UNLOCK(self->lock);
  }
}

rmf_version_id_t apx_client_get_rmf_proto_id(apx_client_t const *self)
{
  if (self != NULL)
  {
    return self->rmf_version_id;
  }
  return RMF_PROTOCOL_VERSION_ID_1_0;
}

apx_error_t DLL_PUBLIC apx_client_set_definition_compression(apx_client_t *self, bool enabled, int level)
{
  if (self == NULL || (level != APX_COMPRESSION_DEFAULT_LEVEL && (level < 0 || level > 9)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  MUTEX_LOCK(self->lock);
  if (self->node_manager == NULL)
  {
    MUTEX_UNLOCK(self->lock);
    return APX_INVALID_STATE_ERROR;
  }
  if (enabled && self->rmf_version_id < RMF_PROTOCOL_VERSION_ID_1_1)
  {
    MUTEX_UNLOCK(self->lock);
    return APX_UNSUPPORTED_ERROR;
  }
  MUTEX_LOCK(self->node_manager->lock);
  self->node_manager->definition_compression_enabled = enabled;
  self->node_manager->definition_compression_level = level;
  MUTEX_UNLOCK(self->node_manager->lock);
  MUTEX_UNLOCK(self->lock);
  return APX_NO_ERROR;
}

apx_client_connection_t *apx_client_get_connection(apx_client_t *self)
{
  if (self != NULL)
  {
    return self->connection;
  }
  return NULL;
}

apx_error_t apx_client_build_node(apx_client_t *self, const char *definition_text)
{
  if (self != NULL && definition_text != NULL)
  {
    MUTEX_LOCK(self->lock);
    MUTEX_LOCK(self->node_manager->lock);
    bool const unsupported =
      self->node_manager->definition_compression_enabled && self->rmf_version_id < RMF_PROTOCOL_VERSION_ID_1_1;
    MUTEX_UNLOCK(self->node_manager->lock);
    MUTEX_UNLOCK(self->lock);
    if (unsupported)
    {
      return APX_UNSUPPORTED_ERROR;
    }
    return apx_node_manager_build_node(self->node_manager, definition_text);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_client_build_node_from_file(apx_client_t *self, char const *apx_file_path)
{
  if ((self == NULL) || (apx_file_path == NULL) || (*apx_file_path == '\0'))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  char *definition_text = read_text_file_alloc(apx_file_path);
  if (definition_text == NULL)
  {
    return APX_FILE_NOT_FOUND_ERROR;
  }
  apx_error_t rc = apx_client_build_node(self, definition_text);
  free(definition_text);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256];
  bool has_signature = false;
  adt_str_t *sig_path = cutil_path_append_extension(apx_file_path, ".sig");
  if (sig_path != NULL)
  {
    if (cutil_file_exists(adt_str_cstr(sig_path)))
    {
      size_t bytes_read = 0u;
      if ((cutil_read_binary_file(adt_str_cstr(sig_path), signature_data, sizeof(signature_data), &bytes_read) == 0) &&
        (bytes_read == sizeof(signature_data)))
      {
        has_signature = true;
      }
    }
    adt_str_delete(sig_path);
  }
  if (!has_signature)
  {
    sig_path = cutil_path_replace_extension(apx_file_path, ".sig");
    if (sig_path != NULL)
    {
      if (cutil_file_exists(adt_str_cstr(sig_path)))
      {
        size_t bytes_read = 0u;
        if ((cutil_read_binary_file(adt_str_cstr(sig_path), signature_data, sizeof(signature_data), &bytes_read) ==
              0) &&
          (bytes_read == sizeof(signature_data)))
        {
          has_signature = true;
        }
      }
      adt_str_delete(sig_path);
    }
  }

  if (has_signature)
  {
    apx_node_instance_t *node = apx_client_get_last_attached_node(self);
    if (node != NULL)
    {
      rc = apx_node_instance_set_signature(node, RMF_SIGNATURE_TYPE_ECDSA_P256, signature_data);
    }
  }
  return rc;
}

apx_error_t DLL_PUBLIC apx_client_attach_static_node(apx_client_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node)
{
  if (out_node != NULL)
  {
    *out_node = NULL;
  }
  if ((self == NULL) || (desc == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  MUTEX_LOCK(self->lock);
  bool const legacy_protocol = (self->rmf_version_id < RMF_PROTOCOL_VERSION_ID_1_1);
  MUTEX_UNLOCK(self->lock);
  if (legacy_protocol && (desc->compressed_definition_data != NULL))
  {
    return APX_UNSUPPORTED_ERROR;
  }
  apx_node_instance_t *node = NULL;
  apx_error_t rc = apx_node_manager_attach_static_node(self->node_manager, desc, handlers, &node);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  MUTEX_LOCK(self->lock);
  apx_client_connection_t *connection = self->connection;
  MUTEX_UNLOCK(self->lock);
  if (connection != NULL)
  {
    rc = apx_client_connection_attach_node_instance(connection, node);
    if (rc == APX_NO_ERROR)
    {
      apx_file_manager_t *fm = apx_connection_base_get_file_manager(&connection->base);
      if ((fm != NULL) && apx_file_manager_shared_is_connected(&fm->shared))
      {
        if (node->provide_port_data_file != NULL)
        {
          rc = apx_file_manager_publish_local_file(fm, apx_file_get_file_info(node->provide_port_data_file));
        }
        if ((rc == APX_NO_ERROR) && (node->definition_file != NULL))
        {
          rc = apx_file_manager_publish_local_file(fm, apx_file_get_file_info(node->definition_file));
        }
      }
    }
  }
  if (rc == APX_NO_ERROR && (out_node != NULL))
  {
    *out_node = node;
  }
  return rc;
}

int32_t apx_client_get_error_line(apx_client_t *self)
{
  if (self != NULL)
  {
    return apx_node_manager_get_error_line(self->node_manager);
  }
  return -1;
}

int32_t apx_client_get_error_column(apx_client_t const *self)
{
  if (self != NULL)
  {
    return apx_node_manager_get_error_column(self->node_manager);
  }
  return -1;
}

adt_str_t *apx_client_format_parse_error(apx_client_t const *self, char const *file_name)
{
  if (self != NULL)
  {
    return apx_node_manager_format_parse_error(self->node_manager, file_name);
  }
  return NULL;
}

int32_t apx_client_num_warnings(apx_client_t const *self)
{
  if (self != NULL)
  {
    return apx_node_manager_num_warnings(self->node_manager);
  }
  return -1;
}

apx_parser_warning_t const *apx_client_get_warning(apx_client_t const *self, int32_t index)
{
  if (self != NULL)
  {
    return apx_node_manager_get_warning(self->node_manager, index);
  }
  return NULL;
}

apx_node_instance_t *apx_client_get_last_attached_node(apx_client_t *self)
{
  if (self != NULL)
  {
    return apx_node_manager_get_last_attached(self->node_manager);
  }
  return NULL;
}

struct apx_file_manager_tag *apx_client_get_file_manager(apx_client_t *self)
{
  if ((self != NULL) && (self->connection != NULL))
  {
    return &self->connection->base.file_manager;
  }
  return NULL;
}

struct apx_node_manager_tag *apx_client_get_node_manager(apx_client_t *self)
{
  if (self != NULL)
  {
    return self->node_manager;
  }
  return NULL;
}

apx_error_t apx_client_get_last_error(apx_client_t const *self)
{
  if (self != NULL && self->connection != NULL)
  {
    return apx_client_connection_get_last_error(self->connection);
  }
  return APX_NO_ERROR;
}

const char *apx_client_get_last_error_node(apx_client_t const *self)
{
  if (self != NULL && self->connection != NULL)
  {
    return apx_client_connection_get_last_error_node(self->connection);
  }
  return NULL;
}

/*** Port Handle API ***/
apx_port_instance_t *apx_client_get_port_instance_by_name(
  apx_client_t *self, const char *node_name, const char *port_name)
{
  if ((self != NULL) && (port_name != NULL))
  {
    apx_node_instance_t *node_instance = NULL;
    if (node_name == NULL)
    {
      node_instance = apx_client_get_last_attached_node(self);
    }
    else
    {
      node_instance = apx_node_manager_find(self->node_manager, node_name);
    }
    if (node_instance != NULL)
    {
      return (void *)apx_node_instance_find_port_by_name(node_instance, port_name);
    }
  }
  return NULL;
}

apx_port_instance_t *apx_client_get_provide_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id)
{
  if ((self != NULL) && (port_id != APX_INVALID_PORT_ID))
  {
    apx_node_instance_t *node_instance = NULL;
    if (node_name == NULL)
    {
      node_instance = apx_client_get_last_attached_node(self);
    }
    else
    {
      node_instance = apx_node_manager_find(self->node_manager, node_name);
    }
    if (node_instance != NULL)
    {
      return (void *)apx_node_instance_get_provide_port(node_instance, port_id);
    }
  }
  return (void *)NULL;
}

apx_port_instance_t *apx_client_get_require_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id)
{
  if ((self != NULL) && (port_id != APX_INVALID_PORT_ID))
  {
    apx_node_instance_t *node_instance = NULL;
    if (node_name == NULL)
    {
      node_instance = apx_client_get_last_attached_node(self);
    }
    else
    {
      node_instance = apx_node_manager_find(self->node_manager, node_name);
    }
    if (node_instance != NULL)
    {
      return (void *)apx_node_instance_get_require_port(node_instance, port_id);
    }
  }
  return NULL;
}

apx_port_count_t apx_client_get_port_connection_count(
  apx_client_t const *self, apx_port_instance_t const *port_instance)
{
  (void)self;
  if (port_instance == NULL)
  {
    return 0u;
  }
  apx_node_instance_t *node = apx_port_instance_parent((apx_port_instance_t *)port_instance);
  if (node == NULL)
  {
    return 0u;
  }
  apx_node_data_t *node_data = apx_node_instance_get_node_data(node);
  if (node_data == NULL)
  {
    return 0u;
  }
  apx_port_id_t const port_id = apx_port_instance_port_id((apx_port_instance_t *)port_instance);
  if (apx_port_instance_port_type((apx_port_instance_t *)port_instance) == APX_PROVIDE_PORT)
  {
    return apx_node_data_get_provide_port_connection_count(node_data, port_id);
  }
  return apx_node_data_get_require_port_connection_count(node_data, port_id);
}

apx_error_t apx_client_write_port_data(apx_client_t *self, apx_port_instance_t *port_instance, const dtl_dv_t *dv)
{
  if ((self != NULL) && (port_instance != NULL) && (dv != NULL))
  {
    uint8_t stack_buffer[MAX_STACK_BUFFER_SIZE];
    apx_error_t result;
    uint8_t *write_buffer;
    bool is_heap_allocated_buffer = false;
    uint32_t const data_size = apx_port_instance_data_size(port_instance);
    uint32_t const offset = apx_port_instance_data_offset(port_instance);
    apx_program_t const *pack_program = apx_port_instance_pack_program(port_instance);

    if (apx_port_instance_port_type(port_instance) != APX_PROVIDE_PORT)
    {
      return APX_INVALID_PORT_HANDLE_ERROR;
    }
    if (pack_program == NULL)
    {
      return APX_INVALID_PROGRAM_ERROR;
    }
    if (data_size > MAX_STACK_BUFFER_SIZE)
    {
      write_buffer = (uint8_t *)malloc(data_size);
      if (write_buffer == NULL)
      {
        return APX_MEM_ERROR;
      }
      is_heap_allocated_buffer = true;
    }
    else
    {
      write_buffer = &stack_buffer[0];
    }
    assert(write_buffer != NULL);
    memset(write_buffer, 0, data_size);
    MUTEX_LOCK(self->lock);
    if (self->vm == NULL)
    {
      self->vm = apx_vm_new();
      if (self->vm == NULL)
      {
        MUTEX_UNLOCK(self->lock);
        if (is_heap_allocated_buffer)
          free(write_buffer);
        return APX_MEM_ERROR;
      }
    }
    assert(self->vm != NULL);
    result = apx_vm_select_program(self->vm, pack_program);
    if (result == APX_NO_ERROR)
    {
      result = apx_vm_set_write_buffer(self->vm, write_buffer, data_size);
    }
    if (result == APX_NO_ERROR)
    {
      result = apx_vm_pack_value(self->vm, dv);
    }
    MUTEX_UNLOCK(self->lock);
    if (result == APX_NO_ERROR)
    {
      result = apx_node_instance_write_provide_port_data(
        apx_port_instance_parent(port_instance), offset, write_buffer, data_size);
    }
    if (is_heap_allocated_buffer)
      free(write_buffer);
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_client_write_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool value)
{
  dtl_sv_t *sv = dtl_sv_make_bool(value);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t value)
{
  return apx_client_write_port_data_i32(self, port_instance, (int32_t)value);
}

apx_error_t apx_client_write_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t value)
{
  return apx_client_write_port_data_u32(self, port_instance, (uint32_t)value);
}

apx_error_t apx_client_write_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t value)
{
  return apx_client_write_port_data_i32(self, port_instance, (int32_t)value);
}

apx_error_t apx_client_write_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t value)
{
  return apx_client_write_port_data_u32(self, port_instance, (uint32_t)value);
}

apx_error_t apx_client_write_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t value)
{
  dtl_sv_t *sv = dtl_sv_make_i32(value);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t value)
{
  dtl_sv_t *sv = dtl_sv_make_u32(value);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t value)
{
  dtl_sv_t *sv = dtl_sv_make_i64(value);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t value)
{
  dtl_sv_t *sv = dtl_sv_make_u64(value);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_cstr(apx_client_t *self, apx_port_instance_t *port_instance, char const *str)
{
  if (str == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_sv_t *sv = dtl_sv_make_cstr(str);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_write_port_data_bytes(
  apx_client_t *self, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size)
{
  if ((data == NULL) && (size > 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  adt_bytearray_t ba;
  adt_bytearray_create(&ba);
  if (size > 0u)
  {
    if (adt_bytearray_append(&ba, data, size) != ADT_NO_ERROR)
    {
      adt_bytearray_destroy(&ba);
      return APX_MEM_ERROR;
    }
  }
  dtl_sv_t *sv = dtl_sv_make_bytearray(&ba);
  adt_bytearray_destroy(&ba);
  if (sv == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t const rc = apx_client_write_port_data(self, port_instance, (dtl_dv_t const *)sv);
  dtl_sv_delete(sv);
  return rc;
}

apx_error_t apx_client_read_port_data(apx_client_t *self, apx_port_instance_t *port_instance, dtl_dv_t **dv)
{
  if ((self != NULL) && (port_instance != NULL) && (dv != NULL))
  {
    uint8_t stack_buffer[MAX_STACK_BUFFER_SIZE];
    apx_error_t result;
    uint8_t *read_buffer;
    apx_node_data_t *node_data = NULL;
    bool is_heap_allocated_buffer = false;
    uint32_t const data_size = apx_port_instance_data_size(port_instance);
    uint32_t const offset = apx_port_instance_data_offset(port_instance);
    apx_program_t const *unpack_program = apx_port_instance_unpack_program(port_instance);

    if (apx_port_instance_port_type(port_instance) != APX_REQUIRE_PORT)
    {
      return APX_INVALID_PORT_HANDLE_ERROR;
    }
    if (unpack_program == NULL)
    {
      return APX_INVALID_PROGRAM_ERROR;
    }
    if (data_size > MAX_STACK_BUFFER_SIZE)
    {
      read_buffer = (uint8_t *)malloc(data_size);
      if (read_buffer == NULL)
      {
        return APX_MEM_ERROR;
      }
      is_heap_allocated_buffer = true;
    }
    else
    {
      read_buffer = &stack_buffer[0];
    }
    assert(read_buffer != NULL);
    node_data = apx_node_instance_get_node_data(apx_port_instance_parent(port_instance));
    if (node_data == NULL)
    {
      if (is_heap_allocated_buffer)
        free(read_buffer);
      return APX_NULL_PTR_ERROR;
    }
    result = apx_node_data_read_require_port_data(node_data, offset, read_buffer, data_size);
    if (result != APX_NO_ERROR)
    {
      if (is_heap_allocated_buffer)
        free(read_buffer);
      return result;
    }
    MUTEX_LOCK(self->lock);
    if (self->vm == NULL)
    {
      self->vm = apx_vm_new();
      if (self->vm == NULL)
      {
        MUTEX_UNLOCK(self->lock);
        if (is_heap_allocated_buffer)
          free(read_buffer);
        return APX_MEM_ERROR;
      }
    }
    assert(self->vm != NULL);
    result = apx_vm_select_program(self->vm, unpack_program);
    if (result == APX_NO_ERROR)
    {
      result = apx_vm_set_read_buffer(self->vm, read_buffer, data_size);
    }
    if (result == APX_NO_ERROR)
    {
      result = apx_vm_unpack_value(self->vm, dv);
    }
    MUTEX_UNLOCK(self->lock);
    if (is_heap_allocated_buffer)
      free(read_buffer);
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_client_read_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) != DTL_SV_BOOL))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  bool const parsed = dtl_sv_to_bool((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  *value = parsed;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) == DTL_SV_BOOL))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  int32_t const parsed = dtl_sv_to_i32((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  *value = parsed;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) == DTL_SV_BOOL))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  uint32_t const parsed = dtl_sv_to_u32((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  *value = parsed;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  int32_t tmp = 0;
  apx_error_t const rc = apx_client_read_port_data_i32(self, port_instance, &tmp);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if ((tmp < INT8_MIN) || (tmp > INT8_MAX))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *value = (int8_t)tmp;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint32_t tmp = 0u;
  apx_error_t const rc = apx_client_read_port_data_u32(self, port_instance, &tmp);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (tmp > UINT8_MAX)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *value = (uint8_t)tmp;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  int32_t tmp = 0;
  apx_error_t const rc = apx_client_read_port_data_i32(self, port_instance, &tmp);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if ((tmp < INT16_MIN) || (tmp > INT16_MAX))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *value = (int16_t)tmp;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint32_t tmp = 0u;
  apx_error_t const rc = apx_client_read_port_data_u32(self, port_instance, &tmp);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (tmp > UINT16_MAX)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *value = (uint16_t)tmp;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) == DTL_SV_BOOL))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  int64_t const parsed = dtl_sv_to_i64((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  *value = parsed;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t *value)
{
  if (value == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) == DTL_SV_BOOL))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  uint64_t const parsed = dtl_sv_to_u64((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  *value = parsed;
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_cstr(
  apx_client_t *self, apx_port_instance_t *port_instance, char *dest, apx_size_t dest_size)
{
  if ((dest == NULL) || (dest_size == 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) != DTL_SV_STR))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  bool ok = false;
  adt_str_t *str = dtl_sv_to_str((dtl_sv_t *)dv, &ok);
  dtl_dv_dec_ref(dv);
  if (!ok || (str == NULL))
  {
    if (str != NULL)
    {
      adt_str_delete(str);
    }
    return APX_VALUE_CONVERSION_ERROR;
  }
  int32_t const str_len = adt_str_size(str);
  if ((str_len < 0) || ((apx_size_t)str_len >= dest_size))
  {
    adt_str_delete(str);
    return APX_VALUE_LENGTH_ERROR;
  }
  if (str_len > 0)
  {
    memcpy(dest, adt_str_data(str), (size_t)str_len);
  }
  dest[str_len] = '\0';
  adt_str_delete(str);
  return APX_NO_ERROR;
}

apx_error_t apx_client_read_port_data_bytes(
  apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *dest, apx_size_t dest_capacity, apx_size_t *out_size)
{
  if ((out_size == NULL) || ((dest == NULL) && (dest_capacity > 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(self, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    return (rc != APX_NO_ERROR) ? rc : APX_READ_ERROR;
  }
  if ((dtl_dv_type(dv) != DTL_DV_SCALAR) || (dtl_sv_type((dtl_sv_t *)dv) != DTL_SV_BYTEARRAY))
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_TYPE_ERROR;
  }
  adt_bytearray_t const *ba = dtl_sv_get_bytearray((dtl_sv_t *)dv);
  if (ba == NULL)
  {
    dtl_dv_dec_ref(dv);
    return APX_READ_ERROR;
  }
  uint32_t const ba_len = adt_bytearray_length(ba);
  *out_size = ba_len;
  if (ba_len > dest_capacity)
  {
    dtl_dv_dec_ref(dv);
    return APX_VALUE_LENGTH_ERROR;
  }
  if (ba_len > 0u)
  {
    memcpy(dest, adt_bytearray_data(ba), ba_len);
  }
  dtl_dv_dec_ref(dv);
  return APX_NO_ERROR;
}

/////////////////////// BEGIN CLIENT INTERNAL API /////////////////////

void apx_client_internal_connect_notification(apx_client_t *self, apx_client_connection_t *connection)
{
  if ((self != NULL) && (connection != NULL))
  {
    MUTEX_LOCK(self->lock);
    bool const is_current = (self->connection == connection);
    if (is_current)
    {
      self->is_connected = true;
    }
    MUTEX_UNLOCK(self->lock);
    if (!is_current)
    {
      return;
    }
    if (self->reconnect != NULL)
    {
      MUTEX_LOCK(self->reconnect->mutex);
      COND_BROADCAST(self->reconnect->state_cond);
      MUTEX_UNLOCK(self->reconnect->mutex);
    }
    apx_client_trigger_connected_event_on_listeners(self, connection);
  }
}

void apx_client_internal_disconnect_notification(apx_client_t *self, apx_client_connection_t *connection)
{
  if ((self != NULL) && (connection != NULL))
  {
    MUTEX_LOCK(self->lock);
    bool const is_current = (self->connection == connection);
    if (is_current)
    {
      self->is_connected = false;
    }
    MUTEX_UNLOCK(self->lock);
    if (!is_current)
    {
      return;
    }
    apx_node_manager_on_client_disconnected(self->node_manager);
    apx_client_trigger_disconnected_event_on_listeners(self, connection);
    if (self->reconnect != NULL)
    {
      apx_client_reconnect_state_t *state = self->reconnect;
      MUTEX_LOCK(state->mutex);
      if (state->config.enabled && !state->stop_requested && !state->manual_disconnect)
      {
        state->reconnect_needed = true;
        COND_SIGNAL(state->cond);
      }
      MUTEX_UNLOCK(state->mutex);
    }
  }
}

void apx_client_internal_require_port_write_notification(apx_client_t *self, apx_client_connection_t *connection,
  apx_port_instance_t *port_instance, const uint8_t *data, apx_size_t size)
{
  if ((self != NULL) && (connection != NULL))
  {
    apx_client_trigger_port_write_event_on_listeners(self, connection, port_instance, data, size);
  }
}

void apx_client_internal_error_notification(
  apx_client_t *self, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  if (self != NULL)
  {
    apx_client_trigger_error_event_on_listeners(self, connection, error_code, name);
  }
}

void apx_client_internal_port_count_change_notification(
  apx_client_t *self, apx_client_connection_t *connection, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  (void)connection;
  if ((self != NULL) && (port_instance != NULL))
  {
    apx_client_trigger_port_count_change_on_listeners(self, port_instance, count);
  }
}

/////////////////////// END CLIENT INTERNAL API /////////////////////

/////////////////////// BEGIN UNIT TEST API /////////////////////
#ifdef UNIT_TEST

# define APX_CLIENT_RUN_CYCLES 10

void apx_client_run(apx_client_t *self)
{
  if (self != NULL && (self->connection != NULL))
  {
    int32_t i;
    for (i = 0; i < APX_CLIENT_RUN_CYCLES; i++)
    {
      apx_client_connection_run(self->connection);
    }
  }
}
#endif

/////////////////////// END UNIT TEST API /////////////////////


//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void apx_client_trigger_connected_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(connection != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->connected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->connected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_client_connection_event_func_t *callback = (apx_client_connection_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, connection);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_client_trigger_disconnected_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(connection != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->disconnected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->disconnected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_client_connection_event_func_t *callback = (apx_client_connection_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, connection);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_client_trigger_error_event_on_listeners(
  apx_client_t *self, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->error_notify != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->error_notify);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_client_error_event_func_t *callback = (apx_client_error_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, connection, error_code, name);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_client_trigger_port_write_event_on_listeners(apx_client_t *self, apx_client_connection_t *connection,
  apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  (void)connection;

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->require_port_write != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->require_port_write);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_port_data_write_func_t *callback = (apx_port_data_write_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, port_instance, data, size);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_client_trigger_reconnecting_event_on_listeners(apx_client_t *self, uint32_t attempt, uint32_t delay_ms)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;

  assert(self != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->reconnecting != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->reconnecting);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (int32_t i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_client_reconnecting_event_func_t *callback =
      (apx_client_reconnecting_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, attempt, delay_ms);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_client_trigger_port_count_change_on_listeners(
  apx_client_t *self, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  bool const is_provide = (apx_port_instance_port_type(port_instance) == APX_PROVIDE_PORT);

  assert(self != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(self->event_listeners);
  while (iter != NULL)
  {
    apx_client_event_listener_t *listener = (apx_client_event_listener_t *)iter->pItem;
    if (listener != NULL)
    {
      apx_port_count_change_func_t *cb =
        is_provide ? listener->provide_port_count_change : listener->require_port_count_change;
      if (cb != NULL)
      {
        adt_ary_push(&args, (void *)listener->arg);
        adt_ary_push(&callbacks, (void *)cb);
        length++;
      }
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (int32_t i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_port_count_change_func_t *callback = (apx_port_count_change_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, port_instance, count);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static apx_client_reconnect_state_t *reconnect_state_new(void)
{
  apx_client_reconnect_state_t *state =
    (apx_client_reconnect_state_t *)calloc(1u, sizeof(apx_client_reconnect_state_t));
  if (state == NULL)
  {
    return NULL;
  }
  MUTEX_INIT(state->mutex);
  COND_INIT(state->cond);
  COND_INIT(state->state_cond);
  COND_INIT(state->cancel_cond);
  state->config.enabled = false;
  state->config.retry_initial_connect = false;
  state->config.initial_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS;
  state->config.max_delay_ms = APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS;
  state->config.max_attempts = 0u;
  state->config.connect_timeout_ms = APX_CLIENT_RECONNECT_DEFAULT_CONNECT_TIMEOUT_MS;
  state->config.jitter = true;
  state->jitter_seed = (uint32_t)(apx_get_monotonic_time_ns() ^ 0x9E3779B9u);
  if (state->jitter_seed == 0u)
  {
    state->jitter_seed = 0x12345678u;
  }
  return state;
}

static void reconnect_state_clear_target(apx_client_reconnect_state_t *state)
{
  if (state != NULL)
  {
    free(state->address);
    state->address = NULL;
    free(state->tls_ca_cert_path);
    state->tls_ca_cert_path = NULL;
    free(state->tls_client_cert_path);
    state->tls_client_cert_path = NULL;
    free(state->tls_client_key_path);
    state->tls_client_key_path = NULL;
    state->transport_kind = APX_CLIENT_TRANSPORT_NONE;
    state->tcp_port = 0u;
    state->vsock_cid = 0u;
    state->vsock_port = 0u;
    state->has_tls_config = false;
    state->tls_handshake_timeout_ms = 0u;
  }
}

static void reconnect_state_delete(apx_client_reconnect_state_t *state)
{
  if (state != NULL)
  {
    reconnect_state_clear_target(state);
    COND_DESTROY(state->cancel_cond);
    COND_DESTROY(state->state_cond);
    COND_DESTROY(state->cond);
    MUTEX_DESTROY(state->mutex);
    free(state);
  }
}

#ifndef UNIT_TEST
static apx_error_t reconnect_state_set_target(apx_client_reconnect_state_t *state,
  apx_client_transport_kind_t transport_kind, char const *address, uint16_t tcp_port, uint32_t vsock_cid,
  uint32_t vsock_port, apx_client_tls_config_t const *tls_config)
{
  char *addr_copy = (address != NULL) ? STRDUP(address) : NULL;
  if ((address != NULL) && (addr_copy == NULL))
  {
    return APX_MEM_ERROR;
  }
  char *ca_copy =
    ((tls_config != NULL) && (tls_config->ca_cert_path != NULL)) ? STRDUP(tls_config->ca_cert_path) : NULL;
  char *cert_copy =
    ((tls_config != NULL) && (tls_config->client_cert_path != NULL)) ? STRDUP(tls_config->client_cert_path) : NULL;
  char *key_copy =
    ((tls_config != NULL) && (tls_config->client_key_path != NULL)) ? STRDUP(tls_config->client_key_path) : NULL;
  if (((tls_config != NULL) && (tls_config->ca_cert_path != NULL) && (ca_copy == NULL)) ||
    ((tls_config != NULL) && (tls_config->client_cert_path != NULL) && (cert_copy == NULL)) ||
    ((tls_config != NULL) && (tls_config->client_key_path != NULL) && (key_copy == NULL)))
  {
    free(addr_copy);
    free(ca_copy);
    free(cert_copy);
    free(key_copy);
    return APX_MEM_ERROR;
  }

  reconnect_state_clear_target(state);
  state->transport_kind = transport_kind;
  state->address = addr_copy;
  state->tcp_port = tcp_port;
  state->vsock_cid = vsock_cid;
  state->vsock_port = vsock_port;
  if (tls_config != NULL)
  {
    state->has_tls_config = true;
    state->tls_ca_cert_path = ca_copy;
    state->tls_client_cert_path = cert_copy;
    state->tls_client_key_path = key_copy;
    state->tls_handshake_timeout_ms = tls_config->handshake_timeout_ms;
  }
  return APX_NO_ERROR;
}

static uint32_t apply_backoff_jitter(apx_client_reconnect_state_t *state, uint32_t delay_ms, bool use_jitter)
{
  if (!use_jitter || (delay_ms < 5u))
  {
    return delay_ms;
  }
  // xorshift32 for deterministic, lightweight +/-20% jitter
  uint32_t x = state->jitter_seed;
  x ^= x << 13u;
  x ^= x >> 17u;
  x ^= x << 5u;
  state->jitter_seed = x;
  uint32_t const span = delay_ms / 5u; // 20%
  if (span == 0u)
  {
    return delay_ms;
  }
  uint32_t const offset = x % ((2u * span) + 1u);
  uint32_t const result = (delay_ms - span) + offset;
  return (result > 0u) ? result : 1u;
}

static apx_error_t client_dial_current_target(apx_client_t *self)
{
  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  if (state->stop_requested)
  {
    MUTEX_UNLOCK(state->mutex);
    return APX_CONNECTION_ERROR;
  }
  apx_client_transport_kind_t const kind = state->transport_kind;
  char *address = (state->address != NULL) ? STRDUP(state->address) : NULL;
  uint16_t const tcp_port = state->tcp_port;
  uint32_t const vsock_cid = state->vsock_cid;
  uint32_t const vsock_port = state->vsock_port;
  uint32_t const connect_timeout_ms = state->config.connect_timeout_ms;
  bool const has_tls = state->has_tls_config;
  char *tls_ca = (state->tls_ca_cert_path != NULL) ? STRDUP(state->tls_ca_cert_path) : NULL;
  char *tls_cert = (state->tls_client_cert_path != NULL) ? STRDUP(state->tls_client_cert_path) : NULL;
  char *tls_key = (state->tls_client_key_path != NULL) ? STRDUP(state->tls_client_key_path) : NULL;
  uint32_t const tls_timeout = state->tls_handshake_timeout_ms;
  MUTEX_UNLOCK(state->mutex);

  if (((kind == APX_CLIENT_TRANSPORT_TCP) || (kind == APX_CLIENT_TRANSPORT_TLS) ||
        (kind == APX_CLIENT_TRANSPORT_UNIX)) &&
    (address == NULL))
  {
    free(tls_ca);
    free(tls_cert);
    free(tls_key);
    return APX_MEM_ERROR;
  }

  apx_client_socket_connection_t *socket_conn = apx_client_socket_connection_new(NULL, APX_CONNECTION_TYPE_DEFAULT);
  if (socket_conn == NULL)
  {
    free(address);
    free(tls_ca);
    free(tls_cert);
    free(tls_key);
    return APX_MEM_ERROR;
  }
  apx_client_socket_connection_set_connect_timeout_ms(socket_conn, connect_timeout_ms);
  apx_client_attach_connection(self, &socket_conn->base);

  MUTEX_LOCK(state->mutex);
  if (state->stop_requested)
  {
    MUTEX_UNLOCK(state->mutex);
    MUTEX_LOCK(self->lock);
    if (self->connection == &socket_conn->base)
    {
      self->connection = NULL;
    }
    MUTEX_UNLOCK(self->lock);
    apx_connection_base_stop(&socket_conn->base.base);
    apx_connection_base_close(&socket_conn->base.base);
    apx_node_manager_on_client_disconnected(self->node_manager);
    apx_connection_base_delete(&socket_conn->base.base);
    free(address);
    free(tls_ca);
    free(tls_cert);
    free(tls_key);
    return APX_CONNECTION_ERROR;
  }
  state->pending_conn = socket_conn;
  MUTEX_UNLOCK(state->mutex);

  apx_error_t result = APX_UNSUPPORTED_ERROR;
  switch (kind)
  {
  case APX_CLIENT_TRANSPORT_TCP:
    result = apx_client_socket_connection_connect_tcp(socket_conn, address, tcp_port);
    break;
  case APX_CLIENT_TRANSPORT_TLS:
# if defined(MSOCKET_ENABLE_TLS)
    if (has_tls)
    {
      msocket_tls_config_t m_tls;
      msocket_tls_config_create(&m_tls);
      if (tls_ca != NULL)
      {
        (void)msocket_tls_config_set_ca_cert(&m_tls, tls_ca);
      }
      if ((tls_cert != NULL) && (tls_key != NULL))
      {
        (void)msocket_tls_config_set_client_cert(&m_tls, tls_cert, tls_key);
      }
      if (tls_timeout > 0u)
      {
        msocket_tls_config_set_handshake_timeout_ms(&m_tls, tls_timeout);
      }
      result = apx_client_socket_connection_connect_tls(socket_conn, address, tcp_port, &m_tls);
      msocket_tls_config_destroy(&m_tls);
    }
    else
    {
      result = APX_INVALID_ARGUMENT_ERROR;
    }
# else
    (void)has_tls;
    (void)tls_timeout;
    result = APX_NOT_IMPLEMENTED_ERROR;
# endif
    break;
# ifndef _WIN32
  case APX_CLIENT_TRANSPORT_UNIX:
    result = apx_client_socket_connection_connect_unix(socket_conn, address);
    break;
  case APX_CLIENT_TRANSPORT_VSOCK:
    result = apx_client_socket_connection_connect_vsock(socket_conn, vsock_cid, vsock_port);
    break;
# endif
  default:
    (void)vsock_cid;
    (void)vsock_port;
    result = APX_INVALID_ARGUMENT_ERROR;
    break;
  }

  MUTEX_LOCK(state->mutex);
  state->pending_conn = NULL;
  while (state->cancel_refcount > 0u)
  {
    COND_WAIT(state->cancel_cond, state->mutex);
  }
  bool const stopped = state->stop_requested;
  MUTEX_UNLOCK(state->mutex);

  free(address);
  free(tls_ca);
  free(tls_cert);
  free(tls_key);

  if ((result != APX_NO_ERROR) || stopped)
  {
    MUTEX_LOCK(self->lock);
    if (self->connection == &socket_conn->base)
    {
      self->connection = NULL;
      self->is_connected = false;
    }
    MUTEX_UNLOCK(self->lock);
    apx_connection_base_stop(&socket_conn->base.base);
    apx_connection_base_close(&socket_conn->base.base);
    apx_node_manager_on_client_disconnected(self->node_manager);
    apx_connection_base_delete(&socket_conn->base.base);
    return (result != APX_NO_ERROR) ? result : APX_CONNECTION_ERROR;
  }

  MUTEX_LOCK(self->lock);
  if (self->connection == &socket_conn->base)
  {
    self->is_connected = true;
  }
  MUTEX_UNLOCK(self->lock);
  MUTEX_LOCK(state->mutex);
  COND_BROADCAST(state->state_cond);
  MUTEX_UNLOCK(state->mutex);
  return APX_NO_ERROR;
}

static THREAD_PROTO(reconnect_thread_main, arg)
{
  apx_client_t *self = (apx_client_t *)arg;
  apx_client_reconnect_state_t *state = self->reconnect;

  for (;;)
  {
    MUTEX_LOCK(state->mutex);
    while (!state->stop_requested && !state->reconnect_needed)
    {
      COND_WAIT(state->cond, state->mutex);
    }
    if (state->stop_requested)
    {
      MUTEX_UNLOCK(state->mutex);
      break;
    }
    apx_client_reconnect_config_t const cfg = state->config;
    MUTEX_UNLOCK(state->mutex);

    // Tear down any dead previous connection cleanly off the msocket I/O thread
    MUTEX_LOCK(self->lock);
    apx_client_connection_t *dead_conn = self->connection;
    self->connection = NULL;
    self->is_connected = false;
    MUTEX_UNLOCK(self->lock);
    if (dead_conn != NULL)
    {
      apx_connection_base_stop(&dead_conn->base);
      apx_connection_base_close(&dead_conn->base);
      apx_node_manager_on_client_disconnected(self->node_manager);
      apx_connection_base_delete(&dead_conn->base);
    }

    uint32_t attempt = 1u;
    uint32_t delay_ms = (cfg.initial_delay_ms > 0u) ? cfg.initial_delay_ms : 1u;
    uint32_t const max_delay_ms = (cfg.max_delay_ms >= delay_ms) ? cfg.max_delay_ms : delay_ms;

    for (;;)
    {
      MUTEX_LOCK(state->mutex);
      bool const stopped = state->stop_requested;
      if (!stopped && (cfg.max_attempts > 0u) && (attempt > cfg.max_attempts))
      {
        state->reconnect_needed = false;
        MUTEX_UNLOCK(state->mutex);
        break;
      }
      uint32_t const sleep_ms = apply_backoff_jitter(state, delay_ms, cfg.jitter);
      MUTEX_UNLOCK(state->mutex);
      if (stopped)
      {
        break;
      }

      apx_client_trigger_reconnecting_event_on_listeners(self, attempt, sleep_ms);

      uint64_t const wake_ns = apx_get_monotonic_time_ns() + ((uint64_t)sleep_ms * 1000000ULL);
      MUTEX_LOCK(state->mutex);
      while (!state->stop_requested)
      {
        uint64_t const now_ns = apx_get_monotonic_time_ns();
        if (now_ns >= wake_ns)
        {
          break;
        }
        uint64_t const rem_ms_64 = (wake_ns - now_ns + 999999ULL) / 1000000ULL;
        uint32_t const slice_ms = (rem_ms_64 > 50ULL) ? 50u : (uint32_t)rem_ms_64;
        bool timed_out = false;
        COND_TIMEDWAIT_MS(state->cond, state->mutex, slice_ms, timed_out);
        (void)timed_out;
      }
      bool const aborted = state->stop_requested;
      MUTEX_UNLOCK(state->mutex);
      if (aborted)
      {
        break;
      }

      apx_error_t const dial_rc = client_dial_current_target(self);
      if (dial_rc == APX_NO_ERROR)
      {
        MUTEX_LOCK(state->mutex);
        if (apx_client_is_connected(self))
        {
          state->reconnect_needed = false;
        }
        MUTEX_UNLOCK(state->mutex);
        break;
      }

      if (delay_ms > (max_delay_ms / 2u))
      {
        delay_ms = max_delay_ms;
      }
      else
      {
        delay_ms *= 2u;
      }
      attempt++;
    }
  }
  THREAD_RETURN(0);
}

static apx_error_t client_start_reconnect_thread_if_needed(apx_client_t *self)
{
  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  if (!state->config.enabled || state->thread_started)
  {
    MUTEX_UNLOCK(state->mutex);
    return APX_NO_ERROR;
  }
# ifdef _WIN32
  unsigned int thread_id = 0u;
  THREAD_CREATE(state->thread, reconnect_thread_main, self, thread_id);
  if (state->thread == NULL)
  {
    MUTEX_UNLOCK(state->mutex);
    return APX_THREAD_CREATE_ERROR;
  }
# else
  int const rc = pthread_create(&state->thread, NULL, reconnect_thread_main, self);
  if (rc != 0)
  {
    MUTEX_UNLOCK(state->mutex);
    return APX_THREAD_CREATE_ERROR;
  }
# endif
  state->thread_started = true;
  MUTEX_UNLOCK(state->mutex);
  return APX_NO_ERROR;
}

static void client_stop_reconnect_thread(apx_client_t *self)
{
  apx_client_reconnect_state_t *state = self->reconnect;
  if (state == NULL)
  {
    return;
  }
  MUTEX_LOCK(state->mutex);
  apx_client_socket_connection_t *pending = state->pending_conn;
  if (pending != NULL)
  {
    state->cancel_refcount++;
  }
  MUTEX_UNLOCK(state->mutex);

  if (pending != NULL)
  {
    apx_connection_base_close(&pending->base.base);
    MUTEX_LOCK(state->mutex);
    state->cancel_refcount--;
    if (state->cancel_refcount == 0u)
    {
      COND_BROADCAST(state->cancel_cond);
    }
    MUTEX_UNLOCK(state->mutex);
  }

  MUTEX_LOCK(state->mutex);
  bool const join_needed = state->thread_started;
  THREAD_T worker;
  memset(&worker, 0, sizeof(worker));
  if (join_needed)
  {
    worker = state->thread;
    state->thread_started = false;
  }
  MUTEX_UNLOCK(state->mutex);

  if (join_needed)
  {
    THREAD_JOIN(worker);
    THREAD_DESTROY(worker);
  }
}

static apx_error_t client_connect_with_target(apx_client_t *self, apx_client_transport_kind_t transport_kind,
  char const *address, uint16_t tcp_port, uint32_t vsock_cid, uint32_t vsock_port,
  apx_client_tls_config_t const *tls_config)
{
  apx_error_t const protocol_error = validate_definition_protocol(self);
  if (protocol_error != APX_NO_ERROR)
  {
    return protocol_error;
  }

  // Stop any previous connection or reconnect thread cleanly before starting a new target
  apx_client_disconnect(self);

  apx_client_reconnect_state_t *state = self->reconnect;
  MUTEX_LOCK(state->mutex);
  apx_error_t const target_rc =
    reconnect_state_set_target(state, transport_kind, address, tcp_port, vsock_cid, vsock_port, tls_config);
  if (target_rc != APX_NO_ERROR)
  {
    MUTEX_UNLOCK(state->mutex);
    return target_rc;
  }
  state->stop_requested = false;
  state->manual_disconnect = false;
  state->reconnect_needed = false;
  bool const auto_reconnect = state->config.enabled;
  bool const retry_initial = state->config.retry_initial_connect;
  MUTEX_UNLOCK(state->mutex);

  apx_error_t const dial_rc = client_dial_current_target(self);
  if (dial_rc == APX_NO_ERROR)
  {
    if (auto_reconnect)
    {
      apx_error_t const thr_rc = client_start_reconnect_thread_if_needed(self);
      if (thr_rc != APX_NO_ERROR)
      {
        apx_client_disconnect(self);
        return thr_rc;
      }
    }
    return APX_NO_ERROR;
  }

  if (auto_reconnect && retry_initial)
  {
    MUTEX_LOCK(state->mutex);
    state->reconnect_needed = true;
    MUTEX_UNLOCK(state->mutex);
    apx_error_t const thr_rc = client_start_reconnect_thread_if_needed(self);
    if (thr_rc != APX_NO_ERROR)
    {
      return thr_rc;
    }
    MUTEX_LOCK(state->mutex);
    COND_SIGNAL(state->cond);
    MUTEX_UNLOCK(state->mutex);
    return APX_NO_ERROR;
  }
  return dial_rc;
}
#endif // UNIT_TEST

static char *read_text_file_alloc(char const *path)
{
  FILE *fp = fopen(path, "rb");
  if (fp == NULL)
  {
    return NULL;
  }
  if (fseek(fp, 0, SEEK_END) != 0)
  {
    fclose(fp);
    return NULL;
  }
  long const fsize = ftell(fp);
  if ((fsize < 0) || (fsize > (16L * 1024L * 1024L)))
  {
    fclose(fp);
    return NULL;
  }
  if (fseek(fp, 0, SEEK_SET) != 0)
  {
    fclose(fp);
    return NULL;
  }
  size_t const alloc_len = (size_t)fsize;
  char *buf = (char *)calloc(alloc_len + 1u, 1u);
  if (buf == NULL)
  {
    fclose(fp);
    return NULL;
  }
  size_t const nread = (alloc_len > 0u) ? fread(buf, 1u, alloc_len, fp) : 0u;
  fclose(fp);
  if (nread != alloc_len)
  {
    free(buf);
    return NULL;
  }
  return buf;
}


static apx_error_t validate_definition_protocol(apx_client_t *self)
{
  MUTEX_LOCK(self->lock);
  bool const legacy = self->rmf_version_id < RMF_PROTOCOL_VERSION_ID_1_1;
  MUTEX_UNLOCK(self->lock);
  if (!legacy)
  {
    return APX_NO_ERROR;
  }
  adt_ary_t nodes;
  adt_ary_create(&nodes, NULL);
  int32_t const count = apx_node_manager_values(self->node_manager, &nodes);
  apx_error_t result = count < 0 ? APX_MEM_ERROR : APX_NO_ERROR;
  for (int32_t i = 0; i < count; ++i)
  {
    apx_node_instance_t const *node = (apx_node_instance_t const *)adt_ary_value(&nodes, i);
    if (apx_node_instance_has_compressed_definition(node))
    {
      result = APX_UNSUPPORTED_ERROR;
      break;
    }
  }
  adt_ary_destroy(&nodes);
  return result;
}

static void apx_client_attach_local_nodes_to_connection(apx_client_t *self)
{
  if (self->connection != NULL)
  {
    adt_ary_t *nodeList = adt_ary_new(NULL);
    if (nodeList != NULL)
    {
      int32_t i;
      int32_t numNodes;
      numNodes = apx_node_manager_values(self->node_manager, nodeList);
      for (i = 0; i < numNodes; i++)
      {
        apx_node_instance_t *nodeInstance = (apx_node_instance_t *)adt_ary_value(nodeList, i);
        apx_client_connection_attach_node_instance(self->connection, nodeInstance);
      }
      adt_ary_delete(nodeList);
    }
  }
}
