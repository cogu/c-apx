/*****************************************************************************
 * \file      main.c
 * \brief     Dynamic byte-array static APX client example (DynBytes)
 *
 * Connects ApxNode_DynBytes to apx-server and echoes incoming dynamic byte
 * arrays from SmallRqst (B[128*]), UdsRqst (B[4095*]), and LargeRqst
 * (B[68000*]) back onto SmallRsp, UdsRsp, and LargeRsp.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_DynBytes.h"
#include "ApxNode_DynBytes_Cbk.h"
#include "apx/client.h"
#include "apx/event_listener.h"
#include "apx/util.h"
#include "msocket.h"
#include "osmacro.h"
#include <inttypes.h>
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

typedef struct dyn_bytes_ctx_tag
{
  apx_client_t *client;
  MUTEX_T lock;
  bool disconnected;
  apx_error_t server_error;
} dyn_bytes_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static dyn_bytes_ctx_t m_ctx;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum);
static void on_client_connected(void *arg, apx_client_connection_t *connection);
static void on_client_disconnected(void *arg, apx_client_connection_t *connection);
static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static apx_error_t connect_to_server(apx_client_t *client, char const *endpoint);
static apx_error_t publish_demo_responses(void);
static void print_usage(char const *program_name);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *connect_endpoint = DEFAULT_CONNECT_ENDPOINT;
  bool demo_mode = false;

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
    else if (strcmp(argv[i], "--demo") == 0)
    {
      demo_mode = true;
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

  apx_error_t rc = ApxNode_Attach_DynBytes(m_ctx.client);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to attach DynBytes: %s\n", apx_strerror(rc));
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  rc = connect_to_server(m_ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    ApxNode_Detach_DynBytes();
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  int exit_code = 0;
  bool demo_published = false;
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
    if (demo_mode && !demo_published && ApxNode_IsConnected_DynBytes())
    {
      rc = publish_demo_responses();
      if (rc != APX_NO_ERROR)
      {
        fprintf(stderr, "[DynBytes] Failed to publish demo responses: %s\n", apx_strerror(rc));
        exit_code = 1;
        break;
      }
      demo_published = true;
      printf("[DynBytes] Published demo responses\n");
      SLEEP(150);
      break;
    }
    SLEEP(20);
  }

  apx_client_disconnect(m_ctx.client);
  ApxNode_Detach_DynBytes();
  apx_client_delete(m_ctx.client);
  MUTEX_DESTROY(m_ctx.lock);
  return exit_code;
}

//////////////////////////////////////////////////////////////////////////////
// STATIC NODE CALLBACKS (ApxNode_DynBytes_Cbk.h)
//////////////////////////////////////////////////////////////////////////////
void DynBytes_SmallRqst_Cbk(uint8_t const *data, uint8_t length)
{
  if (ApxNode_GetRequirePortConnectionCount_DynBytes(APX_DYNBYTES_REQUIRE_PORT_SMALLRQST) == 0u)
  {
    return;
  }
  if (length > 0u)
  {
    printf("[DynBytes] SmallRqst(len=%u, first=0x%02X, last=0x%02X)\n", (unsigned int)length, (unsigned int)data[0],
      (unsigned int)data[length - 1u]);
  }
  else
  {
    printf("[DynBytes] SmallRqst(len=0)\n");
  }
  (void)ApxNode_Write_DynBytes_SmallRsp(data, length);
}

void DynBytes_UdsRqst_Cbk(uint8_t const *data, uint16_t length)
{
  if (ApxNode_GetRequirePortConnectionCount_DynBytes(APX_DYNBYTES_REQUIRE_PORT_UDSRQST) == 0u)
  {
    return;
  }
  if (length > 0u)
  {
    printf("[DynBytes] UdsRqst(len=%u, first=0x%02X, last=0x%02X)\n", (unsigned int)length, (unsigned int)data[0],
      (unsigned int)data[length - 1u]);
  }
  else
  {
    printf("[DynBytes] UdsRqst(len=0)\n");
  }
  (void)ApxNode_Write_DynBytes_UdsRsp(data, length);
}

void DynBytes_LargeRqst_Cbk(uint8_t const *data, uint32_t length)
{
  if (ApxNode_GetRequirePortConnectionCount_DynBytes(APX_DYNBYTES_REQUIRE_PORT_LARGERQST) == 0u)
  {
    return;
  }
  if (length > 0u)
  {
    printf("[DynBytes] LargeRqst(len=%" PRIu32 ", first=0x%02X, last=0x%02X)\n", length, (unsigned int)data[0],
      (unsigned int)data[length - 1u]);
  }
  else
  {
    printf("[DynBytes] LargeRqst(len=0)\n");
  }
  (void)ApxNode_Write_DynBytes_LargeRsp(data, length);
}

void DynBytes_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  printf("[DynBytes] Provide port %u consumers = %u\n", (unsigned int)port_id, (unsigned int)count);
}

void DynBytes_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  printf("[DynBytes] Require port %u providers = %u\n", (unsigned int)port_id, (unsigned int)count);
}

void DynBytes_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[DynBytes] Read error on port %u: %s\n", (unsigned int)port_id, apx_strerror(error));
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
  printf("[DynBytes] Connected to APX server\n");
}

static void on_client_disconnected(void *arg, apx_client_connection_t *connection)
{
  dyn_bytes_ctx_t *ctx = (dyn_bytes_ctx_t *)arg;
  (void)connection;
  printf("[DynBytes] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  dyn_bytes_ctx_t *ctx = (dyn_bytes_ctx_t *)arg;
  (void)connection;
  fprintf(stderr, "[DynBytes] Server error (%s): %s (%d)\n", (name != NULL) ? name : "", apx_strerror(error_code),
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

static apx_error_t publish_demo_responses(void)
{
  uint8_t const small_data[4] = {0x11u, 0x22u, 0x33u, 0x44u};
  uint8_t *uds_data = (uint8_t *)malloc(300u);
  uint8_t *large_data = (uint8_t *)malloc(66000u);
  if ((uds_data == NULL) || (large_data == NULL))
  {
    free(uds_data);
    free(large_data);
    return APX_MEM_ERROR;
  }
  memset(uds_data, 0xABu, 300u);
  uds_data[0] = 0x62u;
  uds_data[299] = 0xF1u;
  memset(large_data, 0x5Au, 66000u);
  large_data[0] = 0xDEu;
  large_data[65999] = 0xADu;

  apx_error_t rc = ApxNode_Write_DynBytes_SmallRsp(&small_data[0], 4u);
  if (rc == APX_NO_ERROR)
  {
    rc = ApxNode_Write_DynBytes_UdsRsp(uds_data, 300u);
  }
  if (rc == APX_NO_ERROR)
  {
    rc = ApxNode_Write_DynBytes_LargeRsp(large_data, 66000u);
  }
  free(large_data);
  free(uds_data);
  return rc;
}

static void print_usage(char const *program_name)
{
  printf("Usage: %s [-c | --connect <endpoint>] [--demo] [-h | --help]\n", program_name);
}
