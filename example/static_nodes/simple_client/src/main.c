/*****************************************************************************
 * \file      main.c
 * \brief     Minimal static APX client example in C (SimpleClient)
 *
 * Static counterpart to example/simple_client/src/main.c.
 * Attaches ApxNode_SimpleClient without invoking the APX IDL parser,
 * bytecode compiler, or APX Virtual Machine at runtime.
 *
 * Demonstrates:
 *   - R"VehicleSpeed"S:=0        (require-port, uint16, typed callback)
 *   - P"IsVehicleMoving"b:=false (provide-port, bool, updated on-change)
 *   - .cin / .cout port connection-count awareness (ignoring unprovided
 *     initial bounce-back when no provider is connected yet)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_SimpleClient.h"
#include "ApxNode_SimpleClient_Cbk.h"
#include "apx/apx.h"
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
#ifdef _WIN32
# define DEFAULT_CONNECT_ENDPOINT "127.0.0.1:5000"
#else
# define DEFAULT_CONNECT_ENDPOINT "/tmp/apx.socket"
#endif

typedef struct static_simple_client_ctx_tag
{
  apx_client_t *client;
  MUTEX_T lock;
  bool is_vehicle_moving;
  bool disconnected;
} static_simple_client_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static static_simple_client_ctx_t m_ctx;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum);
static void on_client_connected(void *arg, apx_client_connection_t *connection);
static void on_client_disconnected(void *arg, apx_client_connection_t *connection);
static void on_client_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms);
static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static void print_usage(char const *program_name);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *connect_endpoint = DEFAULT_CONNECT_ENDPOINT;
  bool reconnect_enabled = false;
  uint32_t reconnect_initial_ms = 0u;
  uint32_t reconnect_max_ms = 0u;

  for (int i = 1; i < argc; i++)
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
        print_usage(argv[0]);
        return 1;
      }
      connect_endpoint = argv[++i];
    }
    else if (strcmp(argv[i], "--reconnect") == 0)
    {
      reconnect_enabled = true;
    }
    else if (strcmp(argv[i], "--reconnect-initial-ms") == 0)
    {
      if ((i + 1) >= argc)
      {
        fprintf(stderr, "Error: %s requires a millisecond value\n", argv[i]);
        return 1;
      }
      reconnect_enabled = true;
      reconnect_initial_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
    }
    else if (strcmp(argv[i], "--reconnect-max-ms") == 0)
    {
      if ((i + 1) >= argc)
      {
        fprintf(stderr, "Error: %s requires a millisecond value\n", argv[i]);
        return 1;
      }
      reconnect_enabled = true;
      reconnect_max_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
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
#ifdef _WIN32
  if (m_ctx.lock == NULL)
  {
    fprintf(stderr, "Error: Failed to create mutex\n");
    return 1;
  }
#endif

  // 1. Create the APX client instance
  m_ctx.client = apx_client_new();
  if (m_ctx.client == NULL)
  {
    fprintf(stderr, "Error: Failed to allocate APX client\n");
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  if (reconnect_enabled)
  {
    apx_client_reconnect_config_t reconnect_cfg;
    apx_client_reconnect_config_init(&reconnect_cfg);
    reconnect_cfg.enabled = true;
    reconnect_cfg.retry_initial_connect = true;
    if (reconnect_initial_ms > 0u)
    {
      reconnect_cfg.initial_delay_ms = reconnect_initial_ms;
    }
    if (reconnect_max_ms > 0u)
    {
      reconnect_cfg.max_delay_ms = reconnect_max_ms;
    }
    if (reconnect_cfg.max_delay_ms < reconnect_cfg.initial_delay_ms)
    {
      reconnect_cfg.max_delay_ms = reconnect_cfg.initial_delay_ms;
    }
    apx_error_t const cfg_rc = apx_client_set_reconnect_config(m_ctx.client, &reconnect_cfg);
    if (cfg_rc != APX_NO_ERROR)
    {
      fprintf(stderr, "Error: Invalid reconnect configuration: %s\n", apx_strerror(cfg_rc));
      apx_client_delete(m_ctx.client);
      MUTEX_DESTROY(m_ctx.lock);
      return 1;
    }
  }

  // 2. Register connection lifecycle callbacks
  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &m_ctx;
  listener.connected = on_client_connected;
  listener.disconnected = on_client_disconnected;
  listener.reconnecting = on_client_reconnecting;
  listener.error_notify = on_client_error;
  apx_client_register_event_listener(m_ctx.client, &listener);

  // 3. Attach the static SimpleClient node (no runtime parser, compiler, or VM)
  apx_error_t rc = ApxNode_Attach_SimpleClient(m_ctx.client);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to attach static SimpleClient node: %s\n", apx_strerror(rc));
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  // 4. Connect to apx-server (UNIX path, host[:port], IPv4, [IPv6]:port, or vsock://)
  printf("Connecting to APX server at %s...\n", connect_endpoint);
  rc = apx_client_connect(m_ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    ApxNode_Detach_SimpleClient();
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  // 5. Wait until interrupted (Ctrl+C / SIGTERM) or disconnected by the server
  while (!m_stop_requested)
  {
    if (!reconnect_enabled)
    {
      MUTEX_LOCK(m_ctx.lock);
      bool const is_disconnected = m_ctx.disconnected;
      MUTEX_UNLOCK(m_ctx.lock);
      if (is_disconnected)
      {
        break;
      }
    }
    SLEEP(50);
  }

  // 6. Disconnect and release all resources cleanly
  apx_client_disconnect(m_ctx.client);
  ApxNode_Detach_SimpleClient();
  apx_client_delete(m_ctx.client);
  MUTEX_DESTROY(m_ctx.lock);
  return 0;
}

//////////////////////////////////////////////////////////////////////////////
// STATIC NODE CALLBACKS (ApxNode_SimpleClient_Cbk.h)
//////////////////////////////////////////////////////////////////////////////
void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val)
{
  // Ignore unprovided initial bounce-back when no provider is connected yet (.cin == 0)
  if (!ApxNode_IsConnected_SimpleClient_VehicleSpeed())
  {
    return;
  }

  printf("[SimpleClient] VehicleSpeed = %u\n", (unsigned int)val);

  bool const moving = (val > 0u);
  bool should_publish = false;

  MUTEX_LOCK(m_ctx.lock);
  if (moving != m_ctx.is_vehicle_moving)
  {
    m_ctx.is_vehicle_moving = moving;
    should_publish = true;
  }
  MUTEX_UNLOCK(m_ctx.lock);

  if (should_publish)
  {
    apx_error_t const rc = ApxNode_Write_SimpleClient_IsVehicleMoving(moving);
    if (rc == APX_NO_ERROR)
    {
      printf("[SimpleClient] IsVehicleMoving -> %s\n", moving ? "true" : "false");
    }
    else
    {
      fprintf(stderr, "[SimpleClient] Failed to write IsVehicleMoving: %s\n", apx_strerror(rc));
    }
  }
}

void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[SimpleClient] IsVehicleMoving consumers = %u\n", (unsigned int)count);
}

void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[SimpleClient] VehicleSpeed providers = %u\n", (unsigned int)count);
}

void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[SimpleClient] Read validation error on port %u: %s\n", (unsigned int)port_id, apx_strerror(error));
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
  printf("[SimpleClient] Connected to APX server\n");
}

static void on_client_disconnected(void *arg, apx_client_connection_t *connection)
{
  static_simple_client_ctx_t *ctx = (static_simple_client_ctx_t *)arg;
  (void)connection;
  printf("[SimpleClient] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static void on_client_reconnecting(void *arg, uint32_t attempt, uint32_t delay_ms)
{
  (void)arg;
  printf("[SimpleClient] Reconnecting (attempt=%u, delay=%u ms)\n", (unsigned int)attempt, (unsigned int)delay_ms);
}

static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  (void)arg;
  (void)connection;
  if (name != NULL)
  {
    fprintf(stderr, "[SimpleClient] Error on '%s': %s (%d)\n", name, apx_strerror(error_code), (int)error_code);
  }
  else
  {
    fprintf(stderr, "[SimpleClient] Error: %s (%d)\n", apx_strerror(error_code), (int)error_code);
  }
}

static void print_usage(char const *program_name)
{
  printf("Usage: %s [-c | --connect <endpoint>] [--reconnect] [--reconnect-initial-ms <ms>]\n"
         "       [--reconnect-max-ms <ms>] [-h | --help]\n"
         "\n"
         "Minimal static APX C client example:\n"
         "  R\"VehicleSpeed\"S:=0        (input, uint16)\n"
         "  P\"IsVehicleMoving\"b:=false (output, bool, updated on-change)\n"
         "\n"
         "Default endpoint: %s\n",
    program_name, DEFAULT_CONNECT_ENDPOINT);
}
