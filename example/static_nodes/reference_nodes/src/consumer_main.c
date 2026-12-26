/*****************************************************************************
 * \file      consumer_main.c
 * \brief     Reference static APX consumer client (RefConsumer)
 *
 * Connects the pre-signed static RefConsumer node to apx-server, receives
 * 18 ports via partition-dispatched typed callbacks, polls the 2 non-callback
 * ports (OdometerKm and CanFrameIdBytes), logs structured values, and sends
 * ConsumerAck back to the provider.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_RefConsumer.h"
#include "ApxNode_RefConsumer_Cbk.h"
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

typedef struct ref_consumer_ctx_tag
{
  apx_client_t *client;
  MUTEX_T lock;
  uint32_t diag_events_received;
  bool disconnected;
  apx_error_t server_error;
} ref_consumer_ctx_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static ref_consumer_ctx_t m_ctx;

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

  apx_error_t rc = ApxNode_Attach_RefConsumer(m_ctx.client);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to attach RefConsumer: %s\n", apx_strerror(rc));
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

  rc = connect_to_server(m_ctx.client, connect_endpoint);
  if (rc != APX_NO_ERROR)
  {
    fprintf(stderr, "Error: Failed to connect to '%s': %s\n", connect_endpoint, apx_strerror(rc));
    ApxNode_Detach_RefConsumer();
    apx_client_delete(m_ctx.client);
    MUTEX_DESTROY(m_ctx.lock);
    return 1;
  }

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
    SLEEP(25);
  }

  apx_client_disconnect(m_ctx.client);
  ApxNode_Detach_RefConsumer();
  apx_client_delete(m_ctx.client);
  MUTEX_DESTROY(m_ctx.lock);
  return exit_code;
}

//////////////////////////////////////////////////////////////////////////////
// STATIC NODE CALLBACKS (ApxNode_RefConsumer_Cbk.h)
//////////////////////////////////////////////////////////////////////////////
void RefConsumer_AmbientTemp_Cbk(AmbientTemp_t val)
{
  if (!ApxNode_IsConnected_RefConsumer_AmbientTemp())
    return;
  printf("[RefConsumer] AmbientTemp = %d\n", (int)val);
}

void RefConsumer_GearMode_Cbk(GearMode_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_GEARMODE) == 0u)
    return;
  printf("[RefConsumer] GearMode = %u\n", (unsigned int)val);
}

void RefConsumer_SteeringAngle_Cbk(SteeringAngle_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_STEERINGANGLE) == 0u)
    return;
  printf("[RefConsumer] SteeringAngle = %d\n", (int)val);
}

void RefConsumer_EngineRpm_Cbk(EngineRpm_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_ENGINERPM) == 0u)
    return;
  printf("[RefConsumer] EngineRpm = %u\n", (unsigned int)val);
}

void RefConsumer_TorqueNm_Cbk(TorqueNm_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_TORQUENM) == 0u)
    return;
  printf("[RefConsumer] TorqueNm = %" PRId32 "\n", val);
}

void RefConsumer_EnergyDelta_Cbk(EnergyDelta_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_ENERGYDELTA) == 0u)
    return;
  printf("[RefConsumer] EnergyDelta = %" PRId64 "\n", val);
}

void RefConsumer_TimestampNs_Cbk(TimestampNs_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_TIMESTAMPNS) == 0u)
    return;
  printf("[RefConsumer] TimestampNs = %" PRIu64 "\n", val);
}

void RefConsumer_FaultActive_Cbk(FaultActive_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_FAULTACTIVE) == 0u)
    return;
  printf("[RefConsumer] FaultActive = %s\n", val ? "true" : "false");
}

void RefConsumer_ControlByte_Cbk(ControlByte_t val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_CONTROLBYTE) == 0u)
    return;
  printf("[RefConsumer] ControlByte = 0x%02X\n", (unsigned int)val);
}

void RefConsumer_PayloadBlob_Cbk(PayloadBlob_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_PAYLOADBLOB) == 0u)
    return;
  printf("[RefConsumer] PayloadBlob(len=%u) =", (unsigned int)val->length);
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    printf(" %02X", (unsigned int)val->data[i]);
  }
  printf("\n");
}

void RefConsumer_VinPrefix_Cbk(char const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_VINPREFIX) == 0u)
    return;
  printf("[RefConsumer] VinPrefix_len = %u, byte4 = 0x%02X\n", (unsigned int)strlen(val),
    (strlen(val) > 4u) ? (unsigned int)(uint8_t)val[4] : 0u);
}

void RefConsumer_StationName_Cbk(char const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_STATIONNAME) == 0u)
    return;
  printf("[RefConsumer] StationName = %s\n", val);
}

void RefConsumer_DriverTag_Cbk(char const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_DRIVERTAG) == 0u)
    return;
  printf("[RefConsumer] DriverTag_len = %u, byte0 = 0x%02X\n", (unsigned int)strlen(val),
    (strlen(val) > 0u) ? (unsigned int)(uint8_t)val[0] : 0u);
}

void RefConsumer_StatusText_Cbk(char const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_STATUSTEXT) == 0u)
    return;
  printf("[RefConsumer] StatusText = %s\n", val);
}

void RefConsumer_WheelSpeeds_Cbk(WheelSpeedElem_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_WHEELSPEEDS) == 0u)
    return;
  printf("[RefConsumer] WheelSpeeds = [%u, %u, %u, %u]\n", (unsigned int)val[0], (unsigned int)val[1],
    (unsigned int)val[2], (unsigned int)val[3]);
}

void RefConsumer_SampleHistory_Cbk(SampleHistory_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_SAMPLEHISTORY) == 0u)
    return;
  printf("[RefConsumer] SampleHistory(len=%u) =", (unsigned int)val->length);
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    printf(" %d", (int)val->elements[i]);
  }
  printf("\n");
}

void RefConsumer_DiagEvent_Cbk(DiagEvent_t const *val)
{
  if (!ApxNode_IsConnected_RefConsumer_DiagEvent())
  {
    return;
  }
  // Ignore the provider's initial {0, "", 0, false} value until a live non-zero Code arrives
  if ((val->Code == 0u) && !val->Active)
  {
    return;
  }

  // Poll the 2 non-callback require ports (OdometerKm at port 5, CanFrameIdBytes at port 10)
  OdometerKm_t odo = 0u;
  uint8_t can_id[CAN_FRAME_ID_BYTES_LEN] = {0u};
  if (ApxNode_Read_RefConsumer_OdometerKm(&odo) == APX_NO_ERROR)
  {
    printf("[RefConsumer] OdometerKm(polled) = %" PRIu32 "\n", odo);
  }
  if (ApxNode_Read_RefConsumer_CanFrameIdBytes(&can_id[0]) == APX_NO_ERROR)
  {
    printf("[RefConsumer] CanFrameIdBytes(polled) = %02X %02X %02X %02X\n", (unsigned int)can_id[0],
      (unsigned int)can_id[1], (unsigned int)can_id[2], (unsigned int)can_id[3]);
  }

  printf("[RefConsumer] DiagEvent = {Code=%u, Label=%s, Severity=%u, Active=%s}\n", (unsigned int)val->Code, val->Label,
    (unsigned int)val->Severity, val->Active ? "true" : "false");

  MUTEX_LOCK(m_ctx.lock);
  m_ctx.diag_events_received += 1u;
  uint32_t const ack = 23u * m_ctx.diag_events_received;
  MUTEX_UNLOCK(m_ctx.lock);

  (void)ApxNode_Write_RefConsumer_ConsumerAck(ack);
}

void RefConsumer_VehiclePosition_Cbk(VehiclePosition_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_VEHICLEPOSITION) == 0u)
    return;
  printf("[RefConsumer] VehiclePosition = {Coord={X=%d, Y=%d}, Heading=%u}\n", (int)val->Coord.X, (int)val->Coord.Y,
    (unsigned int)val->Heading);
}

void RefConsumer_SensorFrame_Cbk(SensorFrame_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_SENSORFRAME) == 0u)
    return;
  printf("[RefConsumer] SensorFrame = {Header=%02X%02X%02X%02X, Readings=[%d,%d,%d], Payload(len=%u)=",
    (unsigned int)val->Header[0], (unsigned int)val->Header[1], (unsigned int)val->Header[2],
    (unsigned int)val->Header[3], (int)val->Readings[0], (int)val->Readings[1], (int)val->Readings[2],
    (unsigned int)val->Payload.length);
  for (uint8_t i = 0u; i < val->Payload.length; ++i)
  {
    printf("%02X", (unsigned int)val->Payload.data[i]);
  }
  printf(", Seq=%u}\n", (unsigned int)val->Seq);
}

void RefConsumer_Waypoints_Cbk(Coord2D_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_WAYPOINTS) == 0u)
    return;
  printf("[RefConsumer] Waypoints = [(%d,%d), (%d,%d), (%d,%d), (%d,%d)]\n", (int)val[0].X, (int)val[0].Y,
    (int)val[1].X, (int)val[1].Y, (int)val[2].X, (int)val[2].Y, (int)val[3].X, (int)val[3].Y);
}

void RefConsumer_DiagLog_Cbk(DiagLog_t const *val)
{
  if (ApxNode_GetRequirePortConnectionCount_RefConsumer(APX_REFCONSUMER_REQUIRE_PORT_DIAGLOG) == 0u)
    return;
  printf("[RefConsumer] DiagLog(len=%u) =", (unsigned int)val->length);
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    printf(" {%u,%s,%u,%s}", (unsigned int)val->elements[i].Code, val->elements[i].Label,
      (unsigned int)val->elements[i].Severity, val->elements[i].Active ? "true" : "false");
  }
  printf("\n");
}

void RefConsumer_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if (port_id == APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT)
  {
    printf("[RefConsumer] DiagEvent providers = %u\n", (unsigned int)count);
  }
}

void RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[RefConsumer] ConsumerAck consumers = %u\n", (unsigned int)count);
}

void RefConsumer_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[RefConsumer] Read error on port %u: %s\n", (unsigned int)port_id, apx_strerror(error));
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
  printf("[RefConsumer] Connected to APX server\n");
}

static void on_client_disconnected(void *arg, apx_client_connection_t *connection)
{
  ref_consumer_ctx_t *ctx = (ref_consumer_ctx_t *)arg;
  (void)connection;
  printf("[RefConsumer] Disconnected from APX server\n");
  if (ctx != NULL)
  {
    MUTEX_LOCK(ctx->lock);
    ctx->disconnected = true;
    MUTEX_UNLOCK(ctx->lock);
  }
}

static void on_client_error(void *arg, apx_client_connection_t *connection, apx_error_t error_code, char const *name)
{
  ref_consumer_ctx_t *ctx = (ref_consumer_ctx_t *)arg;
  (void)connection;
  fprintf(stderr, "[RefConsumer] Server error (%s): %s (%d)\n", (name != NULL) ? name : "", apx_strerror(error_code),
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
  printf("Usage: %s [-c | --connect <endpoint>] [-h | --help]\n", program_name);
}
