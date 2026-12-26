/*****************************************************************************
 * \file      display_main.c
 * \brief     Require-only, purely polled static APX display client (TempDisplay)
 *
 * Connects TempDisplay (num_provide_ports == 0, num_require_ports == 1,
 * handlers == NULL) to apx-server and periodically polls .cin and
 * ApxNode_Read_TempDisplay_Temperature() without registering any callbacks.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_TempDisplay.h"
#include "apx/client.h"
#include "apx/event_listener.h"
#include "apx/util.h"
#include "msocket.h"
#include "osmacro.h"
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define DEFAULT_TCP_PORT 5000u

#ifdef _WIN32
# define DEFAULT_CONNECT_ENDPOINT "127.0.0.1:5000"
#else
# define DEFAULT_CONNECT_ENDPOINT "/tmp/apx.socket"
#endif

typedef struct temp_display_ctx_tag
{
  apx_client_t *client;
  MUTEX_T lock;
  bool disconnected;
  apx_error_t server_error;
} temp_display_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static temp_display_ctx_t m_ctx;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum);
static void on_client_connected(void *arg, apx_client_connection_t *connection);
static void on_client_disconnected(void *arg, apx_client_connection_t *connection);
static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static apx_error_t connect_to_server(apx_client_t *client, char const *endpoint);
static void print_usage(char const *program_name);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *connect_endpoint = DEFAULT_CONNECT_ENDPOINT;
  bool has_expect = false;
  TempDisplay_Temperature_t expect_value = 0;

  for (int i = 1; i < argc; ++i)
  {
    if ((strcmp(argv[i], "-h") == 0) || (strcmp(argv[i], "--help") == 0))
    {
      print_usage(argv[0]);
      return 0;
    }
    else if ((strcmp(argv[i], "-c") == 0) || (strcmp(argv[i], "--connect") == 0))
    {
      if ((i + 1) >= argc)
      {
        fprintf(stderr, "Error: %s requires an endpoint argument\n", argv[i]);
        return 1;
      }
      connect_endpoint = argv[++i];
    }
    else if (strcmp(argv[i], "--expect") == 0)
    {
      if ((i + 1) >= argc)
      {
        fprintf(stderr, "Error: %s requires an integer argument\n", argv[i]);
        return 1;
      }
      has_expect = true;
      expect_value = (TempDisplay_Temperature_t)strtol(argv[++i], NULL, 10);
    }
    else
    {
      fprintf(stderr, "Error: Unknown argument '%s'\n", argv[i]);
      print_usage(argv[0]);
      return 1;
    }
  }

  setvbuf(stdout, NULL, _IOLBF, 0);
  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);

  memset(&m_ctx, 0, sizeof(m_ctx));
  MUTEX_INIT(m_ctx.lock);

  m_ctx.client = apx_client_new();
  if (m_ctx.client == NULL)
  {
    fprintf(stderr, "Error: Failed to allocate APX client\n");
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &m_ctx;
  listener.connected = on_client_connected;
  listener.disconnected = on_client_disconnected;
  listener.error_notify = on_client_error;
  apx_client_register_event_listener(m_ctx.client, &listener);

  apx_error_t rc = ApxNode_Attach_TempDisplay(m_ctx.client);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to attach TempDisplay: %s\n", apx_strerror(rc));
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  rc = connect_to_server(m_ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    ApxNode_Detach_TempDisplay();
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  bool has_last = false;
  TempDisplay_Temperature_t last_val = 0;
  int exit_code = 0;

  while (!m_stop_requested)
  {
    MUTEX_LOCK(m_ctx.lock);
    bool const disconnected = m_ctx.disconnected;
    apx_error_t const server_error = m_ctx.server_error;
    MUTEX_UNLOCK(m_ctx.lock);

    if (server_error != APX_NO_ERROR)
    {
      exit_code = 2;
      break;
    }
    if (disconnected)
    {
      break;
    }

    if (ApxNode_IsConnected_TempDisplay() && ApxNode_IsConnected_TempDisplay_Temperature())
    {
      TempDisplay_Temperature_t current = 0;
      rc = ApxNode_Read_TempDisplay_Temperature(&current);
      if (rc == APX_NO_ERROR)
      {
        if (!has_last || (current != last_val))
        {
          has_last = true;
          last_val = current;
          printf("[TempDisplay] Temperature = %d\n", (int)current);
        }
        if (has_expect && (current == expect_value))
        {
          break;
        }
      }
    }

    SLEEP(20);
  }

  apx_client_disconnect(m_ctx.client);
  ApxNode_Detach_TempDisplay();
  apx_client_delete(m_ctx.client);
  MUTEX_DESTROY(m_ctx.lock);
  return exit_code;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum)
{
  (void)signum;
  m_stop_requested = 1;
}

static void on_client_connected(void *arg, apx_client_connection_t *connection)
{
  (void)arg;
  (void)connection;
  printf("[TempDisplay] Connected to APX server\n");
}

static void on_client_disconnected(void *arg, apx_client_connection_t *connection)
{
  temp_display_ctx_t *ctx = (temp_display_ctx_t *)arg;
  (void)connection;
  printf("[TempDisplay] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  temp_display_ctx_t *ctx = (temp_display_ctx_t *)arg;
  (void)connection;
  fprintf(stderr, "[TempDisplay] Server error (%s): %s (%d)\n", (name != NULL) ? name : "", apx_strerror(error_code),
    (int)error_code);
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->server_error = error_code;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static apx_error_t connect_to_server(apx_client_t *client, char const *endpoint)
{
  adt_str_t *address = NULL;
  uint16_t port = 0u;
  msocket_endpoint_type_t const endpoint_type = msocket_parse_endpoint(endpoint, &address, &port);
  if ((endpoint_type == MSOCKET_ENDPOINT_UNKNOWN) || (endpoint_type == MSOCKET_ENDPOINT_ERROR) || (address == NULL))
  {
    if (address != NULL)
      adt_str_delete(address);
    return APX_INVALID_ARGUMENT_ERROR;
  }

  apx_error_t rc = APX_NOT_IMPLEMENTED_ERROR;
  if (endpoint_type == MSOCKET_ENDPOINT_IPV4)
  {
    rc = apx_client_connect_tcp(client, adt_str_cstr(address), (port != 0u) ? port : DEFAULT_TCP_PORT);
  }
  else if (endpoint_type == MSOCKET_ENDPOINT_NAME)
  {
    char const *host = (strcmp(adt_str_cstr(address), "localhost") == 0) ? "127.0.0.1" : adt_str_cstr(address);
    rc = apx_client_connect_tcp(client, host, (port != 0u) ? port : DEFAULT_TCP_PORT);
  }
#ifndef _WIN32
  else if (endpoint_type == MSOCKET_ENDPOINT_FILE)
  {
    rc = apx_client_connect_unix(client, adt_str_cstr(address));
  }
#endif

  adt_str_delete(address);
  return rc;
}

static void print_usage(char const *program_name)
{
  printf("Usage: %s [-c | --connect <endpoint>] [--expect <int16>] [-h | --help]\n", program_name);
}
