/*****************************************************************************
 * \file      apx_node_main.c
 * \author    Conny Gustafsson
 * \date      2020-04-12
 * \brief     apx_node console application
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <malloc.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
# include <signal.h>
# include <unistd.h>
#endif
#include "adt_str.h"
#include "apx/compress.h"
#include "apx/error.h"
#include "apx_connection.h"
#include "argparse.h"
#include "msocket.h"
#include <assert.h>
#if defined(MSOCKET_ENABLE_TLS)
# include "msocket_tls.h"
#endif
#include "apx_version.h"
#include "filestream.h"
#include "fileutil.h"
#include "json_server.h"
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APP_NAME "apx-node"
#define EXAMPLE_CA_CERT_PATH "example/secure/config/certs/ca_cert.pem"
#define EXAMPLE_CLIENT_CERT_PATH "example/secure/config/certs/client_cert.pem"
#define EXAMPLE_CLIENT_KEY_PATH "example/secure/config/certs/client_key.pem"
#define PYTEST_CA_CERT_PATH "tests/certs/ca_cert.pem"
#define PYTEST_CLIENT_CERT_PATH "tests/certs/client_cert.pem"
#define PYTEST_CLIENT_KEY_PATH "tests/certs/client_key.pem"

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static argparse_result_t argparse_cbk(const char *short_name, const char *long_name, const char *value);
static int check_definition_files(void);
static adt_str_t *read_definition_file(adt_str_t *path);
static void print_version(void);
static void print_usage(const char *arg0);
static void application_shutdown(void);
static void application_cleanup(void);
#ifndef _WIN32
static void signal_handler_setup(void);
static void signal_handler(int signum);
#else
static int init_wsa(void);
#endif
static apx_error_t init_json_message_server(void);
static apx_error_t connect_to_apx_server(void);
static apx_error_t start_json_message_server(void);
static void print_parser_error(
  apx_connection_t *connection, char const *file_path, int32_t error_line, apx_error_t error_code);
static void print_parser_warning(apx_parser_warning_t const *warning);
static void print_parser_warnings_and_errors(
  apx_connection_t *connection, char const *file_path, int32_t error_line, apx_error_t error_code);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

/*** Argument variables ***/
static const uint16_t bind_port_default = 5100;
static const uint16_t connect_port_default = 5000;
static const uint16_t connect_port_tls_default = 5020;
#ifdef _WIN32
static const char *m_bind_address_default = "127.0.0.1";
static const char *m_connect_address_default = "127.0.0.1";
#else
static const char *m_bind_address_default = "/tmp/apx_node.socket";
static const char *m_connect_address_default = "/tmp/apx.socket";
#endif
static bool m_no_bind = false;
static bool m_no_signature = false;
static bool m_compressed = false;
static bool m_check = false;
static bool m_ndjson = false;
static bool m_reconnect = false;
static bool m_reconnect_initial_ms_set = false;
static bool m_reconnect_max_ms_set = false;
static uint32_t m_reconnect_initial_ms = APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS;
static uint32_t m_reconnect_max_ms = APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS;
static bool m_display_help = false;
static bool m_display_version = false;
static bool m_use_tls = false;
static bool m_use_vsock = false;
static uint32_t m_vsock_cid = MSOCKET_VMADDR_CID_ANY;
static uint32_t m_vsock_port = 0u;
static bool m_connect_port_set = false;
static uint16_t m_bind_port;
static uint16_t m_connect_port;
static adt_str_t *m_bind_address = NULL;
static adt_str_t *m_connect_address = NULL;
static adt_str_t *m_ca_cert = NULL;
static adt_str_t *m_client_cert = NULL;
static adt_str_t *m_client_key = NULL;
static adt_ary_t m_definition_files;
static msocket_endpoint_type_t m_bind_resource_type = MSOCKET_ENDPOINT_UNKNOWN;
static msocket_endpoint_type_t m_connect_resource_type = MSOCKET_ENDPOINT_UNKNOWN;

/*** Other local variables***/
static apx_connection_t *m_apx_connection = NULL;
static int m_runFlag = 1;
static bool m_messageServerRunning = false;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  m_bind_port = bind_port_default;
  m_connect_port = connect_port_default;
  adt_ary_create(&m_definition_files, adt_str_vdelete);
  int retval = 0;
  argparse_result_t result = argparse_exec(argc, (const char **)argv, argparse_cbk);
  if (result == ARGPARSE_SUCCESS)
  {
    if (m_bind_resource_type == MSOCKET_ENDPOINT_UNKNOWN)
    {
      uint16_t dummy_port;
      m_bind_resource_type = msocket_parse_endpoint(m_bind_address_default, &m_bind_address, &dummy_port);
      (void)dummy_port;
      assert((m_bind_resource_type != MSOCKET_ENDPOINT_UNKNOWN) && (m_bind_resource_type != MSOCKET_ENDPOINT_ERROR));
    }
    if (m_connect_resource_type == MSOCKET_ENDPOINT_UNKNOWN)
    {
      uint16_t dummy_port;
      const char *default_connect_addr = (m_use_tls) ? "127.0.0.1" : m_connect_address_default;
      m_connect_resource_type = msocket_parse_endpoint(default_connect_addr, &m_connect_address, &dummy_port);
      (void)dummy_port;
      assert(
        (m_connect_resource_type != MSOCKET_ENDPOINT_UNKNOWN) && (m_connect_resource_type != MSOCKET_ENDPOINT_ERROR));
    }
    if (m_use_tls && !m_connect_port_set)
    {
      m_connect_port = connect_port_tls_default;
    }
    if (m_use_vsock && m_use_tls)
    {
      fprintf(stderr, "Error: TLS over VSOCK is not supported\n");
      retval = 1;
      goto SHUTDOWN;
    }
    if ((m_reconnect_initial_ms_set || m_reconnect_max_ms_set) && !m_reconnect)
    {
      fprintf(stderr, "Error: --reconnect-initial-ms and --reconnect-max-ms require --reconnect\n");
      retval = 1;
      goto SHUTDOWN;
    }
    if (m_display_version)
    {
      print_version();
    }
    if (m_display_help)
    {
      print_usage(argv[0]);
    }
    if (adt_ary_length(&m_definition_files) == 0)
    {
      if (!m_display_version && !m_display_help)
      {
        fprintf(stderr, "Error: No definition file given\n");
        if (!m_ndjson)
        {
          print_usage(argv[0]);
        }
        retval = 1;
      }
    }
    else if (m_check)
    {
      retval = check_definition_files();
      goto SHUTDOWN;
    }
    else
    {
      if (!m_ndjson)
      {
        printf("Initializing APX connection...");
      }
      m_apx_connection = apx_connection_new();
      if (m_apx_connection != NULL)
      {
        apx_connection_set_ndjson_mode(m_apx_connection, m_ndjson);
        if (!m_ndjson)
        {
          printf("OK\n");
        }
      }
      else
      {
        if (m_ndjson)
        {
          fprintf(stderr, "Error: Failed to initialize APX connection\n");
        }
        else
        {
          printf("Failed\n");
        }
        retval = 1;
        goto SHUTDOWN;
      }
      if (m_reconnect)
      {
        apx_client_reconnect_config_t reconnect_cfg;
        apx_client_reconnect_config_init(&reconnect_cfg);
        reconnect_cfg.enabled = true;
        reconnect_cfg.retry_initial_connect = true;
        if (m_reconnect_initial_ms_set)
        {
          reconnect_cfg.initial_delay_ms = m_reconnect_initial_ms;
        }
        if (m_reconnect_max_ms_set)
        {
          reconnect_cfg.max_delay_ms = m_reconnect_max_ms;
        }
        if (m_reconnect_initial_ms_set && !m_reconnect_max_ms_set &&
          (reconnect_cfg.initial_delay_ms > reconnect_cfg.max_delay_ms))
        {
          reconnect_cfg.max_delay_ms = reconnect_cfg.initial_delay_ms;
        }
        apx_error_t const reconnect_error = apx_connection_set_reconnect_config(m_apx_connection, &reconnect_cfg);
        if (reconnect_error != APX_NO_ERROR)
        {
          fprintf(stderr, "Error: Invalid reconnect configuration: %s\n", apx_strerror(reconnect_error));
          retval = 1;
          goto SHUTDOWN;
        }
      }
      if (m_compressed)
      {
        apx_error_t const compression_error =
          apx_client_set_definition_compression(m_apx_connection->client, true, APX_COMPRESSION_DEFAULT_LEVEL);
        if (compression_error != APX_NO_ERROR)
        {
          fprintf(stderr, "Error: Cannot enable definition compression: %s\n", apx_strerror(compression_error));
          retval = 1;
          goto SHUTDOWN;
        }
      }
      int32_t const num_files = adt_ary_length(&m_definition_files);
      for (int32_t i = 0; i < num_files; i++)
      {
        adt_str_t *def_path = (adt_str_t *)adt_ary_value(&m_definition_files, i);
        adt_str_t *definition_str = read_definition_file(def_path);
        if (definition_str == NULL)
        {
          fprintf(stderr, "Error: Could not read file '%s'\n", adt_str_cstr(def_path));
          retval = 1;
          goto SHUTDOWN;
        }
        uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256];
        bool has_signature = false;
        if (!m_no_signature)
        {
          adt_str_t *sig_path = cutil_path_append_extension(adt_str_cstr(def_path), ".sig");
          if (sig_path != NULL)
          {
            if (cutil_file_exists(adt_str_cstr(sig_path)))
            {
              size_t bytes_read = 0;
              if (cutil_read_binary_file(adt_str_cstr(sig_path), signature_data, sizeof(signature_data), &bytes_read) ==
                  0 &&
                bytes_read == sizeof(signature_data))
              {
                has_signature = true;
                if (!m_ndjson)
                {
                  printf("Found signature: %s\n", adt_str_cstr(sig_path));
                }
              }
            }
            adt_str_delete(sig_path);
          }
          if (!has_signature)
          {
            sig_path = cutil_path_replace_extension(adt_str_cstr(def_path), ".sig");
            if (sig_path != NULL)
            {
              if (cutil_file_exists(adt_str_cstr(sig_path)))
              {
                size_t bytes_read = 0;
                if (cutil_read_binary_file(
                      adt_str_cstr(sig_path), signature_data, sizeof(signature_data), &bytes_read) == 0 &&
                  bytes_read == sizeof(signature_data))
                {
                  has_signature = true;
                  if (!m_ndjson)
                  {
                    printf("Found signature: %s\n", adt_str_cstr(sig_path));
                  }
                }
              }
              adt_str_delete(sig_path);
            }
          }
        }

        if (!m_ndjson)
        {
          printf("Parsing %s (%d bytes)...", adt_str_cstr(def_path), adt_str_size(definition_str));
        }
        apx_error_t rc;
        if (has_signature)
        {
          rc = apx_connection_attach_node_signed(
            m_apx_connection, definition_str, RMF_SIGNATURE_TYPE_ECDSA_P256, signature_data);
        }
        else
        {
          rc = apx_connection_attach_node(m_apx_connection, definition_str);
        }
        adt_str_delete(definition_str);
        if (rc != APX_NO_ERROR)
        {
          int32_t errorLine = apx_connection_get_last_error_line(m_apx_connection);
          if (!m_ndjson)
          {
            printf("Failed\n");
          }
          print_parser_warnings_and_errors(m_apx_connection, adt_str_cstr(def_path), errorLine, rc);
          retval = 1;
          goto SHUTDOWN;
        }
        if (!m_ndjson)
        {
          printf("OK\n");
        }
        print_parser_warnings_and_errors(m_apx_connection, adt_str_cstr(def_path), 0, APX_NO_ERROR);
        apx_node_instance_t *node_instance = apx_connection_get_last_attached_node(m_apx_connection);
        if ((node_instance != NULL) && !m_ndjson)
        {
          apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(node_instance);
          apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(node_instance);
          printf("\t%s: Provide-Ports: %d, Require-Ports: %d\n", apx_node_instance_get_name(node_instance),
            (int)num_provide_ports, (int)num_require_ports);
        }
      }
      if (!m_ndjson)
      {
        if (m_use_vsock)
        {
          printf("Connecting to APX server at vsock://%u:%u...", (unsigned int)m_vsock_cid, (unsigned int)m_vsock_port);
        }
        else
        {
          printf("Connecting to APX server at %s...", adt_str_cstr(m_connect_address));
        }
        fflush(stdout);
      }
      apx_error_t rc = connect_to_apx_server();
      if (rc == APX_NO_ERROR)
      {
#ifndef _WIN32
        sigset_t mask, oldmask;
#endif
        if (!m_ndjson)
        {
          printf("OK\n");
        }
        if (!m_no_bind)
        {
          if (!m_ndjson)
          {
            printf("Initializing JSON message server...");
          }
          rc = init_json_message_server();
          if (rc == APX_NO_ERROR)
          {
            if (!m_ndjson)
            {
              printf("OK\n");
            }
          }
          else
          {
            if (m_ndjson)
            {
              fprintf(stderr, "Error: Failed to initialize JSON message server (%d)\n", (int)rc);
            }
            else
            {
              printf("Failed (%d)\n", (int)rc);
            }
            retval = 1;
            goto SHUTDOWN;
          }
          if (!m_ndjson)
          {
            printf("Starting JSON message server at \"%s\"...", adt_str_cstr(m_bind_address));
          }
          rc = start_json_message_server();
          if (rc == APX_NO_ERROR)
          {
            if (!m_ndjson)
            {
              printf("OK\n");
              fflush(stdout);
            }
            m_messageServerRunning = true;
          }
          else
          {
            if (m_ndjson)
            {
              fprintf(stderr, "Error: Failed to start JSON message server (%d)\n", (int)rc);
            }
            else
            {
              printf("Failed (%d)\n", (int)rc);
            }
            retval = 1;
            goto SHUTDOWN;
          }
        }
#ifdef _WIN32
        while (m_runFlag)
        {
          SLEEP(1);
        }
#else
        signal_handler_setup();
        sigemptyset(&mask);
        sigaddset(&mask, SIGINT);
        sigaddset(&mask, SIGTERM);
        sigprocmask(SIG_BLOCK, &mask, &oldmask);
        while (m_runFlag)
        {
          sigsuspend(&oldmask);
        }
        sigprocmask(SIG_UNBLOCK, &mask, NULL);
#endif
      }
      else
      {
        if (m_ndjson)
        {
          fprintf(stderr, "Error: Failed to connect to APX server (%d)\n", (int)rc);
        }
        else
        {
          printf("Failed (%d)\n", (int)rc);
        }
        retval = 1;
      }
    }
  }
  else
  {
    fprintf(stderr, "Error parsing argument (%d)\n", (int)result);
    if (!m_ndjson)
    {
      print_usage(argv[0]);
    }
    retval = 1;
  }
SHUTDOWN:
  application_shutdown();
  application_cleanup();
  return retval;
}

#ifdef MEM_LEAK_CHECK
void vfree(void *arg) { free(arg); }
#endif
//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
/**
 * Parses an endpoint argument while preserving default ports when omitted.
 */
static argparse_result_t parse_endpoint_arg(
  const char *value, msocket_endpoint_type_t *endpoint_type, adt_str_t **address, uint16_t *port, bool *port_set)
{
  adt_str_t *parsed_address = NULL;
  uint16_t parsed_port = 0u;
  msocket_endpoint_type_t const parsed_type = msocket_parse_endpoint(value, &parsed_address, &parsed_port);
  if ((parsed_type == MSOCKET_ENDPOINT_UNKNOWN) || (parsed_type == MSOCKET_ENDPOINT_ERROR))
  {
    if (parsed_address != NULL)
    {
      adt_str_delete(parsed_address);
    }
    return ARGPARSE_VALUE_ERROR;
  }
  if (*address != NULL)
  {
    adt_str_delete(*address);
  }
  *address = parsed_address;
  *endpoint_type = parsed_type;
  if (parsed_port != 0u)
  {
    *port = parsed_port;
    if (port_set != NULL)
    {
      *port_set = true;
    }
  }
  return ARGPARSE_SUCCESS;
}

static argparse_result_t parse_positive_u32_arg(const char *value, uint32_t *out)
{
  if ((value == NULL) || (value[0] == '\0') || (value[0] == '-') || (out == NULL))
  {
    return ARGPARSE_VALUE_ERROR;
  }
  char *end = NULL;
  unsigned long parsed = strtoul(value, &end, 10);
  if ((end == value) || (*end != '\0') || (parsed == 0UL) || (parsed > UINT32_MAX))
  {
    return ARGPARSE_VALUE_ERROR;
  }
  *out = (uint32_t)parsed;
  return ARGPARSE_SUCCESS;
}

static argparse_result_t argparse_cbk(const char *short_name, const char *long_name, const char *value)
{
  if (long_name != NULL &&
    ((strcmp(long_name, "compressed") == 0) || (strcmp(long_name, "check") == 0) ||
      (strcmp(long_name, "ndjson") == 0) || (strcmp(long_name, "reconnect") == 0) ||
      (strcmp(long_name, "no-bind") == 0) || (strcmp(long_name, "no-signature") == 0) ||
      (strcmp(long_name, "tls") == 0)) &&
    value != NULL)
  {
    return ARGPARSE_VALUE_ERROR;
  }
  if (value == NULL)
  {
    if (short_name != NULL)
    {
      if ((strcmp(short_name, "b") == 0) || (strcmp(short_name, "c") == 0))
      {
        return ARGPARSE_NEED_VALUE;
      }
      else if ((strcmp(short_name, "h") == 0))
      {
        m_display_help = true;
        return ARGPARSE_SUCCESS;
      }
      else
      {
        return ARGPARSE_NAME_ERROR;
      }
    }
    else if ((long_name != NULL))
    {
      if ((strcmp(long_name, "bind") == 0) || (strcmp(long_name, "connect") == 0) ||
        (strcmp(long_name, "ca-cert") == 0) || (strcmp(long_name, "client-cert") == 0) ||
        (strcmp(long_name, "client-key") == 0) || (strcmp(long_name, "vsock") == 0) ||
        (strcmp(long_name, "reconnect-initial-ms") == 0) || (strcmp(long_name, "reconnect-max-ms") == 0))
      {
        return ARGPARSE_NEED_VALUE;
      }
      else if ((strcmp(long_name, "help") == 0))
      {
        m_display_help = true;
        return ARGPARSE_SUCCESS;
      }
      else if ((strcmp(long_name, "version") == 0))
      {
        m_display_version = true;
        return ARGPARSE_SUCCESS;
      }
      else if ((strcmp(long_name, "no-bind") == 0))
      {
        m_no_bind = true;
      }
      else if ((strcmp(long_name, "no-signature") == 0))
      {
        m_no_signature = true;
      }
      else if (strcmp(long_name, "compressed") == 0)
      {
        m_compressed = true;
      }
      else if (strcmp(long_name, "check") == 0)
      {
        m_check = true;
      }
      else if (strcmp(long_name, "ndjson") == 0)
      {
        m_ndjson = true;
      }
      else if (strcmp(long_name, "reconnect") == 0)
      {
        m_reconnect = true;
      }
      else if ((strcmp(long_name, "tls") == 0))
      {
        m_use_tls = true;
      }
      else
      {
        return ARGPARSE_NAME_ERROR;
      }
    }
  }
  else
  {
    if (short_name != NULL)
    {
      if (strcmp(short_name, "b") == 0)
      {
        return parse_endpoint_arg(value, &m_bind_resource_type, &m_bind_address, &m_bind_port, NULL);
      }
      else if (strcmp(short_name, "c") == 0)
      {
        return parse_endpoint_arg(
          value, &m_connect_resource_type, &m_connect_address, &m_connect_port, &m_connect_port_set);
      }
      else
      {
        return ARGPARSE_NAME_ERROR;
      }
    }
    else if (long_name != NULL)
    {
      char *end;
      if (strcmp(long_name, "ca-cert") == 0)
      {
        if (m_ca_cert != NULL)
          adt_str_delete(m_ca_cert);
        m_ca_cert = adt_str_new_cstr(value);
      }
      else if (strcmp(long_name, "client-cert") == 0)
      {
        if (m_client_cert != NULL)
          adt_str_delete(m_client_cert);
        m_client_cert = adt_str_new_cstr(value);
      }
      else if (strcmp(long_name, "client-key") == 0)
      {
        if (m_client_key != NULL)
          adt_str_delete(m_client_key);
        m_client_key = adt_str_new_cstr(value);
      }
      else if (strcmp(long_name, "bind") == 0)
      {
        return parse_endpoint_arg(value, &m_bind_resource_type, &m_bind_address, &m_bind_port, NULL);
      }
      else if (strcmp(long_name, "connect") == 0)
      {
        return parse_endpoint_arg(
          value, &m_connect_resource_type, &m_connect_address, &m_connect_port, &m_connect_port_set);
      }
      else if (strcmp(long_name, "reconnect-initial-ms") == 0)
      {
        argparse_result_t const rc = parse_positive_u32_arg(value, &m_reconnect_initial_ms);
        if (rc == ARGPARSE_SUCCESS)
        {
          m_reconnect_initial_ms_set = true;
        }
        return rc;
      }
      else if (strcmp(long_name, "reconnect-max-ms") == 0)
      {
        argparse_result_t const rc = parse_positive_u32_arg(value, &m_reconnect_max_ms);
        if (rc == ARGPARSE_SUCCESS)
        {
          m_reconnect_max_ms_set = true;
        }
        return rc;
      }
      else if (strcmp(long_name, "vsock") == 0)
      {
        char const *colon = strchr(value, ':');
        if (colon == NULL)
        {
          return ARGPARSE_VALUE_ERROR;
        }
        char *port_end = NULL;
        unsigned long port_val = strtoul(colon + 1, &port_end, 0);
        if ((port_end == colon + 1) || (*port_end != '\0') || (port_val == 0) || (port_val > UINT32_MAX))
        {
          return ARGPARSE_VALUE_ERROR;
        }
        m_vsock_port = (uint32_t)port_val;

        size_t cid_len = (size_t)(colon - value);
        if (cid_len == 0)
        {
          return ARGPARSE_VALUE_ERROR;
        }
        char cid_str[32];
        if (cid_len >= sizeof(cid_str))
        {
          return ARGPARSE_VALUE_ERROR;
        }
        memcpy(cid_str, value, cid_len);
        cid_str[cid_len] = '\0';

        if (strcmp(cid_str, "any") == 0)
        {
          m_vsock_cid = MSOCKET_VMADDR_CID_ANY;
        }
        else if (strcmp(cid_str, "host") == 0)
        {
          m_vsock_cid = MSOCKET_VMADDR_CID_HOST;
        }
        else if (strcmp(cid_str, "local") == 0)
        {
          m_vsock_cid = MSOCKET_VMADDR_CID_LOCAL;
        }
        else if (strcmp(cid_str, "hypervisor") == 0)
        {
          m_vsock_cid = MSOCKET_VMADDR_CID_HYPERVISOR;
        }
        else
        {
          unsigned long cid_val = strtoul(cid_str, &end, 0);
          if ((end == cid_str) || (*end != '\0') || (cid_val > UINT32_MAX))
          {
            return ARGPARSE_VALUE_ERROR;
          }
          m_vsock_cid = (uint32_t)cid_val;
        }
        m_use_vsock = true;
      }
      else
      {
        return ARGPARSE_NAME_ERROR;
      }
    }
    else
    {
      adt_str_t *path = adt_str_new_cstr(value);
      if (path == NULL)
      {
        return ARGPARSE_MEM_ERROR;
      }
      if (adt_ary_push(&m_definition_files, path) != ADT_NO_ERROR)
      {
        adt_str_delete(path);
        return ARGPARSE_MEM_ERROR;
      }
    }
  }
  return ARGPARSE_SUCCESS;
}

/**
 * Validates each definition file independently in its own APX runtime instance.
 */
static int check_definition_files(void)
{
  int retval = 0;
  int32_t const num_files = adt_ary_length(&m_definition_files);
  for (int32_t i = 0; i < num_files; i++)
  {
    adt_str_t *def_path = (adt_str_t *)adt_ary_value(&m_definition_files, i);
    adt_str_t *definition_str = read_definition_file(def_path);
    if (definition_str == NULL)
    {
      fprintf(stderr, "Error: Could not read file '%s'\n", adt_str_cstr(def_path));
      retval = 1;
      continue;
    }
    apx_connection_t *check_conn = apx_connection_new();
    if (check_conn == NULL)
    {
      adt_str_delete(definition_str);
      fprintf(stderr, "Error: Failed to initialize APX runtime\n");
      return 1;
    }
    printf("Parsing %s (%d bytes)...", adt_str_cstr(def_path), adt_str_size(definition_str));
    apx_error_t const rc = apx_connection_attach_node(check_conn, definition_str);
    adt_str_delete(definition_str);
    if (rc != APX_NO_ERROR)
    {
      int32_t const error_line = apx_connection_get_last_error_line(check_conn);
      printf("Failed\n");
      print_parser_warnings_and_errors(check_conn, adt_str_cstr(def_path), error_line, rc);
      retval = 1;
    }
    else
    {
      printf("OK\n");
      print_parser_warnings_and_errors(check_conn, adt_str_cstr(def_path), 0, APX_NO_ERROR);
      apx_node_instance_t *node_instance = apx_connection_get_last_attached_node(check_conn);
      if (node_instance != NULL)
      {
        apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(node_instance);
        apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(node_instance);
        printf("\t%s: Provide-Ports: %d, Require-Ports: %d\n", apx_node_instance_get_name(node_instance),
          (int)num_provide_ports, (int)num_require_ports);
      }
    }
    apx_connection_delete(check_conn);
  }
  return retval;
}

/**
 * Reads contents of text file into a string
 */
static adt_str_t *read_definition_file(adt_str_t *path)
{
  adt_bytearray_t *definition_bytes = ifstream_util_readTextFile(adt_str_cstr(path));
  if (definition_bytes == NULL)
  {
    fprintf(stderr, "Failed to read text file: %s\n", adt_str_cstr(path));
  }
  else
  {
    adt_str_t *str = adt_str_new_bytearray(definition_bytes);
    adt_bytearray_delete(definition_bytes);
    if (str == NULL)
    {
      fprintf(stderr, "Failed to create string from bytearray\n");
    }
    return str;
  }
  return NULL;
}

static void print_version(void) { printf("%s %s\n", APP_NAME, SW_VERSION_LITERAL); }

static void print_usage(const char *arg0)
{
  printf("%s [-b --bind bind_path] [--no-bind] "
         "[-c --connect connect_path] "
         "[--ndjson] [--reconnect] [--reconnect-initial-ms <ms>] [--reconnect-max-ms <ms>] "
         "[--no-signature] [--compressed] [--check] "
         "[--tls] [--ca-cert ca_path] [--client-cert cert_path] [--client-key key_path] "
         "[--vsock <cid>:<port>] "
         "[--version] [-h --help] "
         "definition_file [definition_file ...]\n",
    arg0);
}

static void application_shutdown(void)
{
  if (m_messageServerRunning)
  {
    if (!m_ndjson)
    {
      printf("Shutting down JSON message server...");
    }
    json_server_shutdown();
    if (!m_ndjson)
    {
      printf("OK\n");
    }
  }
  if (m_apx_connection != NULL)
  {
    if (!m_check && !m_ndjson)
    {
      printf("Closing APX connection...");
    }
    apx_connection_disconnect(m_apx_connection);
    apx_connection_delete(m_apx_connection);
    if (!m_check && !m_ndjson)
    {
      printf("OK\n");
    }
  }
}

static void application_cleanup(void)
{
  adt_ary_destroy(&m_definition_files);
  if (m_bind_address)
    adt_str_delete(m_bind_address);
  if (m_connect_address)
    adt_str_delete(m_connect_address);
  if (m_ca_cert)
    adt_str_delete(m_ca_cert);
  if (m_client_cert)
    adt_str_delete(m_client_cert);
  if (m_client_key)
    adt_str_delete(m_client_key);
}

#ifndef _WIN32
static void signal_handler_setup(void)
{
  if (signal(SIGINT, signal_handler) == SIG_IGN)
  {
    signal(SIGINT, SIG_IGN);
  }
  if (signal(SIGTERM, signal_handler) == SIG_IGN)
  {
    signal(SIGTERM, SIG_IGN);
  }
  signal(SIGPIPE, SIG_IGN);
}

static void signal_handler(int signum)
{
  (void)signum;
  m_runFlag = 0;
}
#endif

static apx_error_t connect_to_apx_server(void)
{
  if (m_use_vsock)
  {
    if (m_use_tls)
    {
      fprintf(stderr, "Error: TLS over VSOCK is not supported\n");
      return APX_INVALID_ARGUMENT_ERROR;
    }
#ifdef _WIN32
    fprintf(stderr, "Error: VSOCK not supported on Windows\n");
    return APX_NOT_IMPLEMENTED_ERROR;
#else
    return apx_connection_connect_vsock(m_apx_connection, m_vsock_cid, m_vsock_port);
#endif
  }
  const char *connect_address = adt_str_cstr(m_connect_address);
#if defined(MSOCKET_ENABLE_TLS)
  if (m_use_tls)
  {
    const char *host_addr = connect_address;
    if (m_connect_resource_type == MSOCKET_ENDPOINT_NAME)
    {
      if (strlen(connect_address) == 0u)
      {
        host_addr = "127.0.0.1";
      }
    }
    else if ((m_connect_resource_type != MSOCKET_ENDPOINT_IPV4) && (m_connect_resource_type != MSOCKET_ENDPOINT_IPV6))
    {
      fprintf(stderr, "Error: TLS connection requires a TCP host or IP address\n");
      return APX_INVALID_ARGUMENT_ERROR;
    }

    msocket_tls_config_t tls_config;
    msocket_tls_config_create(&tls_config);
    if (m_ca_cert != NULL)
    {
      msocket_tls_config_set_ca_cert(&tls_config, adt_str_cstr(m_ca_cert));
    }
    else
    {
      if (cutil_file_exists(EXAMPLE_CA_CERT_PATH))
      {
        msocket_tls_config_set_ca_cert(&tls_config, EXAMPLE_CA_CERT_PATH);
      }
      else if (cutil_file_exists(PYTEST_CA_CERT_PATH))
      {
        msocket_tls_config_set_ca_cert(&tls_config, PYTEST_CA_CERT_PATH);
      }
      else
      {
        fprintf(stderr, "Error: No CA certificate found\n");
      }
    }

    if (m_client_cert != NULL && m_client_key != NULL)
    {
      msocket_tls_config_set_client_cert(&tls_config, adt_str_cstr(m_client_cert), adt_str_cstr(m_client_key));
    }
    else if (m_client_cert == NULL && m_client_key == NULL)
    {
      if (cutil_file_exists(EXAMPLE_CLIENT_CERT_PATH) && cutil_file_exists(EXAMPLE_CLIENT_KEY_PATH))
      {
        msocket_tls_config_set_client_cert(&tls_config, EXAMPLE_CLIENT_CERT_PATH, EXAMPLE_CLIENT_KEY_PATH);
      }
      else if (cutil_file_exists(PYTEST_CLIENT_CERT_PATH) && cutil_file_exists(PYTEST_CLIENT_KEY_PATH))
      {
        msocket_tls_config_set_client_cert(&tls_config, PYTEST_CLIENT_CERT_PATH, PYTEST_CLIENT_KEY_PATH);
      }
      else
      {
        fprintf(stderr, "Error: No client certificate found\n");
      }
    }
    apx_error_t rc = apx_connection_connect_tls(m_apx_connection, host_addr, m_connect_port, &tls_config);
    msocket_tls_config_destroy(&tls_config);
    return rc;
  }
#else
  if (m_use_tls)
  {
    fprintf(stderr, "Error: TLS support is not enabled in this build\n");
    return APX_NOT_IMPLEMENTED_ERROR;
  }
#endif

  switch (m_connect_resource_type)
  {
  case MSOCKET_ENDPOINT_UNKNOWN:
    return APX_INVALID_ARGUMENT_ERROR;
  case MSOCKET_ENDPOINT_IPV4: // fall-through
  case MSOCKET_ENDPOINT_IPV6:
    return apx_connection_connect_tcp(m_apx_connection, connect_address, m_connect_port);
  case MSOCKET_ENDPOINT_FILE:
#ifdef _WIN32
    fprintf(stderr, "UNIX domain sockets not supported in Windows\n");
    return APX_NOT_IMPLEMENTED_ERROR;
#else
    return apx_connection_connect_unix(m_apx_connection, connect_address);
#endif
  case MSOCKET_ENDPOINT_NAME:
    if (strlen(connect_address) == 0u)
    {
      return apx_connection_connect_tcp(m_apx_connection, "127.0.0.1", m_connect_port);
    }
    return apx_connection_connect_tcp(m_apx_connection, connect_address, m_connect_port);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t init_json_message_server(void)
{
  uint8_t address_family = 255u;
  const char *bind_address = adt_str_cstr(m_bind_address);
  switch (m_bind_resource_type)
  {
  case MSOCKET_ENDPOINT_IPV4:
    address_family = MSOCKET_ADDR_INET;
    break;
  case MSOCKET_ENDPOINT_IPV6:
    address_family = MSOCKET_ADDR_INET6;
    break;
  case MSOCKET_ENDPOINT_FILE:
#ifdef _WIN32
    printf("UNIX domain sockets not supported in Windows\n");
    return APX_NOT_IMPLEMENTED_ERROR;
#else
    address_family = MSOCKET_ADDR_UNIX;
    break;
#endif
  case MSOCKET_ENDPOINT_NAME:
    if ((strlen(bind_address) == 0) || (strcmp(bind_address, "localhost") == 0))
    {
      address_family = MSOCKET_ADDR_INET;
    }
    break;
  default:
    break;
  }
  if (address_family != 255u)
  {
    return json_server_init(m_apx_connection, address_family);
  }
  return APX_CONNECTION_ERROR;
}

static apx_error_t start_json_message_server(void)
{
  const char *bind_address = adt_str_cstr(m_bind_address);
  switch (m_bind_resource_type)
  {
  case MSOCKET_ENDPOINT_UNKNOWN:
    return APX_INVALID_ARGUMENT_ERROR;
  case MSOCKET_ENDPOINT_IPV4: // fall-through
  case MSOCKET_ENDPOINT_IPV6:
    return json_server_start_tcp(bind_address, m_bind_port);
  case MSOCKET_ENDPOINT_FILE:
#ifdef _WIN32
    printf("UNIX domain sockets not supported in Windows\n");
    return APX_NOT_IMPLEMENTED_ERROR;
#else
    return json_server_start_unix(bind_address);
#endif
  case MSOCKET_ENDPOINT_NAME:
    if ((strlen(bind_address) == 0) || (strcmp(bind_address, "localhost") == 0))
    {
      return json_server_start_tcp("127.0.0.1", m_bind_port);
    }
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static void print_parser_error(
  apx_connection_t *connection, char const *file_path, int32_t error_line, apx_error_t error_code)
{
  if (error_line > 0)
  {
    fprintf(stderr, "Error on line %d: %s (code %d)\n", (int)error_line, apx_strerror(error_code), (int)error_code);
  }
  else
  {
    fprintf(stderr, "Error: %s (code %d)\n", apx_strerror(error_code), (int)error_code);
  }
  adt_str_t *diagnostic = apx_connection_format_parse_error(connection, file_path);
  if (diagnostic != NULL)
  {
    char const *diag_cstr = adt_str_cstr(diagnostic);
    if ((diag_cstr != NULL) && (diag_cstr[0] != '\0'))
    {
      fprintf(stderr, "%s", diag_cstr);
    }
    adt_str_delete(diagnostic);
  }
}

static void print_parser_warning(apx_parser_warning_t const *warning)
{
  if (warning != NULL)
  {
    int32_t line = apx_parser_warning_get_line(warning);
    const char *msg = apx_parser_warning_get_message(warning);
    if (line > 0)
    {
      fprintf(stderr, "Warning on line %d: %s\n", (int)line, (msg != NULL) ? msg : "");
    }
    else
    {
      fprintf(stderr, "Warning: %s\n", (msg != NULL) ? msg : "");
    }
  }
}

static void print_parser_warnings_and_errors(
  apx_connection_t *connection, char const *file_path, int32_t error_line, apx_error_t error_code)
{
  bool error_pending = (error_code != APX_NO_ERROR);
  if (error_pending && (error_line <= 0))
  {
    print_parser_error(connection, file_path, error_line, error_code);
    error_pending = false;
  }
  int32_t num_warnings = apx_connection_num_warnings(connection);
  for (int32_t i = 0; i < num_warnings; i++)
  {
    apx_parser_warning_t const *warning = apx_connection_get_warning(connection, i);
    if (warning != NULL)
    {
      int32_t line = apx_parser_warning_get_line(warning);
      if (error_pending && (line >= error_line))
      {
        print_parser_error(connection, file_path, error_line, error_code);
        error_pending = false;
      }
      print_parser_warning(warning);
    }
  }
  if (error_pending)
  {
    print_parser_error(connection, file_path, error_line, error_code);
  }
}
