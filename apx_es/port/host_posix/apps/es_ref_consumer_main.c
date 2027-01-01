/*****************************************************************************
 * \file      es_ref_consumer_main.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap APX-ES host runner for unmodified ApxNode_RefConsumer.c
 *
 * Pre-signed ECDSA P-256 static consumer node running on libapx_es.a with
 * O(log N) ROM partition dispatch (21 callback ports + 2 polled ports).
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#define _POSIX_C_SOURCE 200809L
#include "ApxNode_RefConsumer.h"
#include "ApxNode_RefConsumer_Cbk.h"
#include "apx_es/client.h"
#include "apx_es_host_platform.h"
#include "apx_es_host_transport.h"
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static bool m_disconnected_event = false;
static bool m_ack_sent = false;

static apx_es_client_t m_client;
static apx_es_node_t m_rc_node;
static apx_es_posix_lock_t m_posix_lock;
static apx_es_host_transport_t m_transport;

static uint8_t m_cmd_queue_buf[64u * sizeof(apx_es_cmd_t)];
static uint8_t m_tx_buf[4096];
static uint8_t m_rx_buf[4096];
static uint8_t m_stream_rx_buf[8192];
static uint8_t m_stream_frame_buf[4096];

static uint8_t m_rc_out_buf[4];
static uint8_t m_rc_in_buf[222];
static apx_port_count_t m_rc_cout_buf[1];
static apx_port_count_t m_rc_cin_buf[23];

//////////////////////////////////////////////////////////////////////////////
// SIGNAL & CALLBACK HANDLERS
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum)
{
  (void)signum;
  m_stop_requested = 1;
}

static void on_client_connected(void *arg, uint32_t connection_id)
{
  (void)arg;
  printf("[apx-es-RefConsumer] Connected (id=%u)\n", (unsigned)connection_id);
  fflush(stdout);
}

static void on_client_disconnected(void *arg)
{
  (void)arg;
  m_disconnected_event = true;
  printf("[apx-es-RefConsumer] Disconnected\n");
  fflush(stdout);
}

static void on_client_error(void *arg, apx_error_t err)
{
  (void)arg;
  fprintf(stderr, "[apx-es-RefConsumer] Error %d\n", (int)err);
  fflush(stderr);
}

static void on_client_nack(void *arg, uint32_t code, char const *name)
{
  (void)arg;
  printf("[apx-es-RefConsumer] NACK code=%u name=%s\n", (unsigned)code, (name != NULL) ? name : "");
  fflush(stdout);
}

void RefConsumer_AmbientTemp_Cbk(AmbientTemp_t val)
{
  printf("[apx-es-RefConsumer] AmbientTemp = %d\n", (int)val);
  fflush(stdout);
}

void RefConsumer_GearMode_Cbk(GearMode_t val)
{
  printf("[apx-es-RefConsumer] GearMode = %u\n", (unsigned)val);
  fflush(stdout);
}

void RefConsumer_SteeringAngle_Cbk(SteeringAngle_t val) { (void)val; }
void RefConsumer_EngineRpm_Cbk(EngineRpm_t val) { (void)val; }
void RefConsumer_TorqueNm_Cbk(TorqueNm_t val) { (void)val; }
void RefConsumer_EnergyDelta_Cbk(EnergyDelta_t val) { (void)val; }
void RefConsumer_TimestampNs_Cbk(TimestampNs_t val) { (void)val; }
void RefConsumer_FaultActive_Cbk(FaultActive_t val) { (void)val; }
void RefConsumer_ControlByte_Cbk(ControlByte_t val) { (void)val; }
void RefConsumer_PayloadBlob_Cbk(PayloadBlob_t const *val) { (void)val; }
void RefConsumer_VinPrefix_Cbk(char const *val) { (void)val; }
void RefConsumer_StationName_Cbk(char const *val) { (void)val; }
void RefConsumer_DriverTag_Cbk(char const *val) { (void)val; }

void RefConsumer_StatusText_Cbk(char const *val)
{
  printf("[apx-es-RefConsumer] StatusText = %s\n", val);
  fflush(stdout);
}

void RefConsumer_WheelSpeeds_Cbk(WheelSpeedElem_t const *val) { (void)val; }
void RefConsumer_SampleHistory_Cbk(SampleHistory_t const *val) { (void)val; }
void RefConsumer_DiagEvent_Cbk(DiagEvent_t const *val) { (void)val; }
void RefConsumer_VehiclePosition_Cbk(VehiclePosition_t const *val) { (void)val; }
void RefConsumer_SensorFrame_Cbk(SensorFrame_t const *val) { (void)val; }
void RefConsumer_Waypoints_Cbk(Coord2D_t const *val) { (void)val; }

void RefConsumer_DiagLog_Cbk(DiagLog_t const *val)
{
  OdometerKm_t odo = 0u;
  uint8_t can_id[4] = {0u, 0u, 0u, 0u};

  printf("[apx-es-RefConsumer] DiagLog len=%u code0=%u label1=%s\n", (unsigned)val->length,
    (val->length > 0u) ? (unsigned)val->elements[0].Code : 0u, (val->length > 1u) ? val->elements[1].Label : "");

  if ((ApxNode_Read_RefConsumer_OdometerKm(&odo) == APX_NO_ERROR) &&
    (ApxNode_Read_RefConsumer_CanFrameIdBytes(can_id) == APX_NO_ERROR))
  {
    printf("[apx-es-RefConsumer] Polled OdometerKm=%u CanId=%02X%02X%02X%02X\n", (unsigned)odo, (unsigned)can_id[0],
      (unsigned)can_id[1], (unsigned)can_id[2], (unsigned)can_id[3]);
  }
  if ((val->length == 2u) && !m_ack_sent)
  {
    m_ack_sent = true;
    (void)ApxNode_Write_RefConsumer_ConsumerAck(0xCAFE1234u);
    printf("[apx-es-RefConsumer] Sent ConsumerAck=0xCAFE1234\n");
  }
  fflush(stdout);
}

void RefConsumer_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if (port_id == APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP)
  {
    printf("[apx-es-RefConsumer] AmbientTemp providers = %u\n", (unsigned)count);
    fflush(stdout);
  }
}

void RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[apx-es-RefConsumer] ConsumerAck consumers = %u\n", (unsigned)count);
  fflush(stdout);
}

void RefConsumer_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[apx-es-RefConsumer] ReadError port=%u err=%d\n", (unsigned)port_id, (int)error);
  fflush(stderr);
}

//////////////////////////////////////////////////////////////////////////////
// MAIN
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *endpoint = "/tmp/apx.socket";
  apx_es_framing_mode_t framing = APX_ES_FRAMING_NUMHEADER16;
  uint32_t mtu_cap = 0u;
  apx_es_client_config_t cfg;
  apx_es_node_buffers_t bufs;
  apx_error_t err;
  int i;

  for (i = 1; i < argc; ++i)
  {
    if (((strcmp(argv[i], "-c") == 0) || (strcmp(argv[i], "--connect") == 0)) && ((i + 1) < argc))
    {
      endpoint = argv[++i];
    }
    else if ((strcmp(argv[i], "--framing") == 0) && ((i + 1) < argc))
    {
      ++i;
      framing = (strcmp(argv[i], "nh32") == 0) ? APX_ES_FRAMING_NUMHEADER32 : APX_ES_FRAMING_NUMHEADER16;
    }
    else if ((strcmp(argv[i], "--mtu") == 0) && ((i + 1) < argc))
    {
      mtu_cap = (uint32_t)strtoul(argv[++i], NULL, 10);
    }
    else
    {
      fprintf(stderr, "Usage: %s -c <endpoint> [--framing nh16|nh32] [--mtu N]\n", argv[0]);
      return 1;
    }
  }

  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);

  if (apx_es_posix_lock_init(&m_posix_lock) != 0)
  {
    return 1;
  }
  err = apx_es_host_transport_create(&m_transport, mtu_cap);
  if (err != APX_NO_ERROR)
  {
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = m_cmd_queue_buf;
  cfg.cmd_queue_capacity = 64u;
  cfg.tx_buf = m_tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(m_tx_buf);
  cfg.rx_buf = m_rx_buf;
  cfg.rx_buf_size = (uint32_t)sizeof(m_rx_buf);
  cfg.stream_rx_buf = m_stream_rx_buf;
  cfg.stream_rx_buf_size = (uint32_t)sizeof(m_stream_rx_buf);
  cfg.stream_frame_buf = m_stream_frame_buf;
  cfg.stream_frame_buf_size = (uint32_t)sizeof(m_stream_frame_buf);
  cfg.transport = apx_es_host_transport_interface(&m_transport);
  cfg.lock = apx_es_posix_lock_interface(&m_posix_lock);
  cfg.on_connected = on_client_connected;
  cfg.on_disconnected = on_client_disconnected;
  cfg.on_error = on_client_error;
  cfg.on_nack = on_client_nack;
  cfg.framing_mode = framing;
  cfg.protocol_version = RMF_PROTOCOL_VERSION_ID_1_1;

  err = apx_es_client_create(&m_client, &cfg);
  if (err != APX_NO_ERROR)
  {
    apx_es_host_transport_destroy(&m_transport);
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  memset(&bufs, 0, sizeof(bufs));
  bufs.provide_data = m_rc_out_buf;
  bufs.provide_data_cap = (uint32_t)sizeof(m_rc_out_buf);
  bufs.require_data = m_rc_in_buf;
  bufs.require_data_cap = (uint32_t)sizeof(m_rc_in_buf);
  bufs.provide_counts = m_rc_cout_buf;
  bufs.provide_counts_cap = 1u;
  bufs.require_counts = m_rc_cin_buf;
  bufs.require_counts_cap = 23u;

  err = apx_es_client_bind_node_storage(&m_client, &m_rc_node, &bufs);
  if (err == APX_NO_ERROR)
  {
    err = ApxNode_Attach_RefConsumer((struct apx_client_tag *)&m_client);
  }
  if (err == APX_NO_ERROR)
  {
    err = apx_es_host_transport_connect(&m_transport, endpoint);
  }
  if (err != APX_NO_ERROR)
  {
    fprintf(stderr, "Init/connect failed: %d\n", (int)err);
    apx_es_host_transport_destroy(&m_transport);
    ApxNode_Detach_RefConsumer();
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  while (!m_stop_requested && !m_disconnected_event)
  {
    (void)apx_es_host_transport_poll(&m_transport, &m_client, 20u);
  }

  apx_es_host_transport_destroy(&m_transport);
  ApxNode_Detach_RefConsumer();
  apx_es_posix_lock_destroy(&m_posix_lock);
  return 0;
}
