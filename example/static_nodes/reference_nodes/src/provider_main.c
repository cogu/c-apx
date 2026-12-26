/*****************************************************************************
 * \file      provider_main.c
 * \brief     Reference static APX provider client (RefProvider)
 *
 * Connects the pre-compressed, pre-signed static RefProvider node to
 * apx-server, waits until at least one consumer subscribes to DiagEvent
 * (observed via .cout connection counts), publishes a test vector exercising
 * all 20 v0.5.0 APX IDL v1.3 ports, and optionally waits for ConsumerAck.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_RefProvider.h"
#include "ApxNode_RefProvider_Cbk.h"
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

typedef struct ref_provider_ctx_tag
{
  apx_client_t *client;
  MUTEX_T lock;
  uint32_t last_ack;
  bool has_ack;
  bool disconnected;
  apx_error_t server_error;
} ref_provider_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static ref_provider_ctx_t m_ctx;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum);
static void on_client_connected(void *arg, apx_client_connection_t *connection);
static void on_client_disconnected(void *arg, apx_client_connection_t *connection);
static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name);
static apx_error_t connect_to_server(apx_client_t *client, char const *endpoint);
static apx_error_t publish_test_vector(void);
static void print_usage(char const *program_name);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *connect_endpoint = DEFAULT_CONNECT_ENDPOINT;
  bool wait_ack = false;
  uint32_t expected_ack = 23u;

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
    else if (strcmp(argv[i], "--wait-ack") == 0)
    {
      wait_ack = true;
    }
    else if (strcmp(argv[i], "--expect-ack") == 0)
    {
      if ((i + 1) >= argc)
      {
        fprintf(stderr, "Error: %s requires an integer argument\n", argv[i]);
        return 1;
      }
      wait_ack = true;
      expected_ack = (uint32_t)strtoul(argv[++i], NULL, 10);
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

  apx_error_t rc = ApxNode_Attach_RefProvider(m_ctx.client);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to attach RefProvider: %s\n", apx_strerror(rc));
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  rc = connect_to_server(m_ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    ApxNode_Detach_RefProvider();
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  bool published = false;
  int exit_code = 0;

  while (!m_stop_requested)
  {
    MUTEX_LOCK(m_ctx.lock);
    bool const disconnected = m_ctx.disconnected;
    apx_error_t const server_error = m_ctx.server_error;
    bool const has_ack = m_ctx.has_ack;
    uint32_t const last_ack = m_ctx.last_ack;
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

    if (!published && ApxNode_IsConnected_RefProvider() && ApxNode_IsConnected_RefProvider_DiagEvent())
    {
      rc = publish_test_vector();
      if (rc != APX_NO_ERROR)
      {
        fprintf(stderr, "[RefProvider] Failed to publish test vector: %s\n", apx_strerror(rc));
        exit_code = 1;
        break;
      }
      published = true;
      printf("[RefProvider] Published 23 signals\n");
    }

    if (wait_ack && published && has_ack && (last_ack >= expected_ack))
    {
      break;
    }

    SLEEP(20);
  }

  apx_client_disconnect(m_ctx.client);
  ApxNode_Detach_RefProvider();
  apx_client_delete(m_ctx.client);
  MUTEX_DESTROY(m_ctx.lock);
  return exit_code;
}

//////////////////////////////////////////////////////////////////////////////
// STATIC NODE CALLBACKS (ApxNode_RefProvider_Cbk.h)
//////////////////////////////////////////////////////////////////////////////
void RefProvider_ConsumerAck_Cbk(ConsumerAck_t val)
{
  if (!ApxNode_IsConnected_RefProvider_ConsumerAck())
  {
    return;
  }
  printf("[RefProvider] ConsumerAck = %u\n", (unsigned int)val);
  MUTEX_LOCK(m_ctx.lock);
  m_ctx.last_ack = val;
  m_ctx.has_ack = true;
  MUTEX_UNLOCK(m_ctx.lock);
}

void RefProvider_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if (port_id == APX_REFPROVIDER_PROVIDE_PORT_DIAGEVENT)
  {
    printf("[RefProvider] DiagEvent consumers = %u\n", (unsigned int)count);
  }
}

void RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[RefProvider] ConsumerAck providers = %u\n", (unsigned int)count);
}

void RefProvider_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[RefProvider] Read error on port %u: %s\n", (unsigned int)port_id, apx_strerror(error));
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t publish_test_vector(void)
{
  uint8_t const can_id[CAN_FRAME_ID_BYTES_LEN] = {0x12u, 0x34u, 0x56u, 0x78u};
  PayloadBlob_t blob;
  memset(&blob, 0, sizeof(blob));
  blob.length = 5u;
  blob.data[0] = 0xDEu;
  blob.data[1] = 0xADu;
  blob.data[2] = 0xBEu;
  blob.data[3] = 0xEFu;
  blob.data[4] = 0x42u;

  WheelSpeedElem_t const wheels[WHEEL_SPEEDS_LEN] = {1200u, 1205u, 1198u, 1202u};

  SampleHistory_t history;
  memset(&history, 0, sizeof(history));
  history.length = 3u;
  history.elements[0] = -250;
  history.elements[1] = 0;
  history.elements[2] = 475;

  DiagEvent_t diag;
  memset(&diag, 0, sizeof(diag));
  diag.Code = 4201u;
  memcpy(&diag.Label[0], "OK-\xC3\xA5", 6u); // UTF-8 "OK-å" (5 bytes < max 8, exercising slot padding)
  diag.Severity = 2u;
  diag.Active = true;

  VehiclePosition_t position;
  memset(&position, 0, sizeof(position));
  position.Coord.X = -420;
  position.Coord.Y = 315;
  position.Heading = 2745u;

  SensorFrame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.Header[0] = 0xAAu;
  frame.Header[1] = 0xBBu;
  frame.Header[2] = 0xCCu;
  frame.Header[3] = 0xDDu;
  frame.Readings[0] = -125;
  frame.Readings[1] = 0;
  frame.Readings[2] = 375;
  frame.Payload.length = 3u;
  frame.Payload.data[0] = 0x01u;
  frame.Payload.data[1] = 0x02u;
  frame.Payload.data[2] = 0x03u;
  frame.Seq = 77u;

  Coord2D_t const waypoints[WAYPOINT_LIST_LEN] = {
    {-100, 100},
    {0, -50},
    {250, 500},
    {1000, -1000},
  };

  DiagLog_t diag_log;
  memset(&diag_log, 0, sizeof(diag_log));
  diag_log.length = 2u;
  diag_log.elements[0].Code = 1001u;
  memcpy(&diag_log.elements[0].Label[0], "OK", 3u);
  diag_log.elements[0].Severity = 1u;
  diag_log.elements[0].Active = false;
  diag_log.elements[1].Code = 2002u;
  memcpy(&diag_log.elements[1].Label[0], "ERR-\xC3\xB6", 7u); // UTF-8 "ERR-ö" (6 bytes < 8)
  diag_log.elements[1].Severity = 3u;
  diag_log.elements[1].Active = true;

  apx_error_t rc = ApxNode_Write_RefProvider_AmbientTemp(-15);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_GearMode(GEARMODE_DRIVE);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_SteeringAngle(-275);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_EngineRpm(3450u);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_TorqueNm(-12345);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_OdometerKm(98765u);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_EnergyDelta(-1234567890LL);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_TimestampNs(1700000000123456789ULL);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_FaultActive(true);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_ControlByte(0xA5u);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_CanFrameIdBytes(&can_id[0]);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_PayloadBlob(&blob);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_VinPrefix("SE-M\xF6ln"); // Latin-1 "SE-Möln"
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_StationName("G\xC3\xB6teborg"); // UTF-8 "Göteborg"
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_DriverTag("\xC5re-1"); // Latin-1 "Åre-1"
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_StatusText("Malm\xC3\xB6 OK"); // UTF-8 "Malmö OK"
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_WheelSpeeds(&wheels[0]);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_SampleHistory(&history);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_VehiclePosition(&position);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_SensorFrame(&frame);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_Waypoints(&waypoints[0]);
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_DiagLog(&diag_log);
  // Write DiagEvent last so consumers know all preceding ports have been updated
  if (rc == APX_NO_ERROR)
    rc = ApxNode_Write_RefProvider_DiagEvent(&diag);

  return rc;
}

static void on_signal(int signum)
{
  (void)signum;
  m_stop_requested = 1;
}

static void on_client_connected(void *arg, apx_client_connection_t *connection)
{
  (void)arg;
  (void)connection;
  printf("[RefProvider] Connected to APX server\n");
}

static void on_client_disconnected(void *arg, apx_client_connection_t *connection)
{
  ref_provider_ctx_t *ctx = (ref_provider_ctx_t *)arg;
  (void)connection;
  printf("[RefProvider] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  ref_provider_ctx_t *ctx = (ref_provider_ctx_t *)arg;
  (void)connection;
  fprintf(stderr, "[RefProvider] Server error (%s): %s (%d)\n", (name != NULL) ? name : "", apx_strerror(error_code),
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
  printf("Usage: %s [-c | --connect <endpoint>] [--wait-ack | --expect-ack <N>] [-h | --help]\n", program_name);
}
