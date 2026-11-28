/*****************************************************************************
 * \file      main.c
 * \brief     Minimal APX client example in C (SimpleClient)
 *
 * Demonstrates a minimal APX client with two ports:
 *   - R"VehicleSpeed"S:=0     (require-port, uint16)
 *   - P"IsVehicleMoving"b:=0  (provide-port, bool)
 *
 * Whenever VehicleSpeed changes, the client checks whether speed > 0 and
 * updates IsVehicleMoving only when the boolean value actually changes
 * (on-change transmission).
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/client.h"
#include "apx/event_listener.h"
#include "dtl_sv.h"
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

static const char *m_node_definition = "APX/1.3\n"
                                       "N\"SimpleClient\"\n"
                                       "P\"IsVehicleMoving\"b:=0\n"
                                       "R\"VehicleSpeed\"S:=0\n";

typedef struct simple_client_ctx_tag
{
  apx_client_t *client;
  apx_port_instance_t *vehicle_speed_port;
  apx_port_instance_t *is_vehicle_moving_port;
  MUTEX_T lock;
  bool is_vehicle_moving;
  bool disconnected;
} simple_client_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum);
static void on_client_connected(void *arg, apx_client_connection_t *connection);
static void on_client_disconnected(void *arg, apx_client_connection_t *connection);
static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static void on_require_port_write(void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);
static apx_error_t connect_to_server(apx_client_t *client, const char *endpoint);
static void print_usage(const char *program_name);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  const char *connect_endpoint = DEFAULT_CONNECT_ENDPOINT;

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
    else
    {
      fprintf(stderr, "Error: Unknown argument '%s'\n", argv[i]);
      print_usage(argv[0]);
      return 1;
    }
  }

  setvbuf(stdout, NULL, _IOLBF, 0);

#ifdef _WIN32
  WSADATA wsa_data;
  if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0)
  {
    fprintf(stderr, "Error: WSAStartup failed\n");
    return 1;
  }
#endif

  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);

  simple_client_ctx_t ctx;
  memset(&ctx, 0, sizeof(ctx));
  MUTEX_INIT(ctx.lock);

  // 1. Create the APX client instance
  ctx.client = apx_client_new();
  if (ctx.client == NULL)
  {
    fprintf(stderr, "Error: Failed to allocate APX client\n");
    MUTEX_DESTROY(ctx.lock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 1;
  }

  // 2. Register callbacks for connection events and incoming require-port updates
  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &ctx;
  listener.connected = on_client_connected;
  listener.disconnected = on_client_disconnected;
  listener.require_port_write = on_require_port_write;
  listener.error_notify = on_client_error;
  apx_client_register_event_listener(ctx.client, &listener);

  // 3. Build the APX node from the inline APX IDL definition
  apx_error_t rc = apx_client_build_node(ctx.client, m_node_definition);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to build APX node: %s (line %d)\n", apx_strerror(rc),
      (int)apx_client_get_error_line(ctx.client));
    apx_client_delete(ctx.client);
    MUTEX_DESTROY(ctx.lock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 1;
  }

  // 4. Look up port handles before connecting so callbacks can use them immediately
  ctx.vehicle_speed_port = apx_client_get_port_instance_by_name(ctx.client, "SimpleClient", "VehicleSpeed");
  ctx.is_vehicle_moving_port = apx_client_get_port_instance_by_name(ctx.client, "SimpleClient", "IsVehicleMoving");
  if ((ctx.vehicle_speed_port == NULL) || (ctx.is_vehicle_moving_port == NULL))
  {
    fprintf(stderr, "Error: Failed to resolve port handles\n");
    apx_client_delete(ctx.client);
    MUTEX_DESTROY(ctx.lock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 1;
  }

  // 5. Connect to apx-server (UNIX domain socket path or IPv4 host[:port])
  printf("Connecting to APX server at %s...\n", connect_endpoint);
  rc = connect_to_server(ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    apx_client_delete(ctx.client);
    MUTEX_DESTROY(ctx.lock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 1;
  }

  // 6. Wait until interrupted (Ctrl+C / SIGTERM) or disconnected by the server
  while (!m_stop_requested)
  {
    MUTEX_LOCK(ctx.lock);
    bool const is_disconnected = ctx.disconnected;
    MUTEX_UNLOCK(ctx.lock);
    if (is_disconnected)
    {
      break;
    }
    SLEEP(50);
  }

  // 7. Disconnect and release all resources cleanly
  apx_client_disconnect(ctx.client);
  apx_client_delete(ctx.client);
  MUTEX_DESTROY(ctx.lock);
#ifdef _WIN32
  WSACleanup();
#endif
  return 0;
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
  simple_client_ctx_t *ctx = (simple_client_ctx_t *)arg;
  (void)connection;
  printf("[SimpleClient] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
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

static void on_require_port_write(void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size)
{
  simple_client_ctx_t *ctx = (simple_client_ctx_t *)arg;
  (void)data;
  (void)size;

  if ((ctx == NULL) || (port_instance != ctx->vehicle_speed_port))
  {
    return;
  }

  // Read and unpack the updated VehicleSpeed value using the APX VM
  dtl_dv_t *dv = NULL;
  apx_error_t rc = apx_client_read_port_data(ctx->client, port_instance, &dv);
  if ((rc != APX_NO_ERROR) || (dv == NULL))
  {
    fprintf(stderr, "[SimpleClient] Failed to read VehicleSpeed: %s\n", apx_strerror(rc));
    return;
  }

  bool ok = false;
  uint32_t const speed = (dtl_dv_type(dv) == DTL_DV_SCALAR) ? dtl_sv_to_u32((dtl_sv_t *)dv, &ok) : 0u;
  dtl_dv_dec_ref(dv);
  if (!ok)
  {
    fprintf(stderr, "[SimpleClient] Unexpected VehicleSpeed value type\n");
    return;
  }

  printf("[SimpleClient] VehicleSpeed = %u\n", (unsigned int)speed);

  // Only publish IsVehicleMoving when its boolean state actually changes
  bool const moving = (speed > 0u);
  bool should_publish = false;

  MUTEX_LOCK(ctx->lock);
  if (moving != ctx->is_vehicle_moving)
  {
    ctx->is_vehicle_moving = moving;
    should_publish = true;
  }
  MUTEX_UNLOCK(ctx->lock);

  if (should_publish)
  {
    dtl_sv_t *moving_val = dtl_sv_make_bool(moving);
    if (moving_val != NULL)
    {
      rc = apx_client_write_port_data(ctx->client, ctx->is_vehicle_moving_port, (dtl_dv_t *)moving_val);
      dtl_sv_delete(moving_val);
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
}

static apx_error_t connect_to_server(apx_client_t *client, const char *endpoint)
{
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

  apx_error_t rc = APX_NOT_IMPLEMENTED_ERROR;
  if (endpoint_type == MSOCKET_ENDPOINT_IPV4)
  {
    uint16_t const connect_port = (port != 0u) ? port : DEFAULT_TCP_PORT;
    rc = apx_client_connect_tcp(client, adt_str_cstr(address), connect_port);
  }
  else if (endpoint_type == MSOCKET_ENDPOINT_NAME)
  {
    const char *host = (strcmp(adt_str_cstr(address), "localhost") == 0) ? "127.0.0.1" : adt_str_cstr(address);
    uint16_t const connect_port = (port != 0u) ? port : DEFAULT_TCP_PORT;
    rc = apx_client_connect_tcp(client, host, connect_port);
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

static void print_usage(const char *program_name)
{
  printf("Usage: %s [-c | --connect <endpoint>] [-h | --help]\n"
         "\n"
         "Minimal APX C client example:\n"
         "  R\"VehicleSpeed\"S:=0     (input, uint16)\n"
         "  P\"IsVehicleMoving\"b:=0  (output, bool, updated on-change)\n"
         "\n"
         "Default endpoint: %s\n",
    program_name, DEFAULT_CONNECT_ENDPOINT);
}
