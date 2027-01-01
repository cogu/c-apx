/*****************************************************************************
 * \file      es_ref_provider_main.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap APX-ES host runner for unmodified ApxNode_RefProvider.c
 *
 * Pre-compressed DEFLATE + pre-signed ECDSA P-256 static provider node running
 * on libapx_es.a with configurable NumHeader16/32 framing and optional TX MTU.
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#define _POSIX_C_SOURCE 200809L
#include "ApxNode_RefProvider.h"
#include "ApxNode_RefProvider_Cbk.h"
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
static bool m_values_published = false;

static apx_es_client_t m_client;
static apx_es_node_t m_rp_node;
static apx_es_posix_lock_t m_posix_lock;
static apx_es_host_transport_t m_transport;

static uint8_t m_cmd_queue_buf[64u * sizeof(apx_es_cmd_t)];
static uint8_t m_tx_buf[4096];
static uint8_t m_rx_buf[4096];
static uint8_t m_stream_rx_buf[8192];
static uint8_t m_stream_frame_buf[4096];

static uint8_t m_rp_out_buf[222];
static uint8_t m_rp_in_buf[4];
static apx_port_count_t m_rp_cout_buf[23];
static apx_port_count_t m_rp_cin_buf[1];

//////////////////////////////////////////////////////////////////////////////
// SIGNAL & CALLBACK HANDLERS
//////////////////////////////////////////////////////////////////////////////
static void on_signal(int signum)
{
  (void)signum;
  m_stop_requested = 1;
}

static void write_reference_values(void)
{
  uint8_t const can_id[4] = {0xDEu, 0xADu, 0xBEu, 0xEFu};
  PayloadBlob_t blob;
  WheelSpeedElem_t const wheels[4] = {1200u, 1205u, 1198u, 1202u};
  SampleHistory_t hist;
  DiagEvent_t diag;
  VehiclePosition_t pos;
  SensorFrame_t frame;
  Coord2D_t const wps[4] = {{10, 20}, {-30, 40}, {500, -500}, {0, 0}};
  DiagLog_t log;

  (void)ApxNode_Write_RefProvider_AmbientTemp(24);
  (void)ApxNode_Write_RefProvider_GearMode(GEARMODE_DRIVE);
  (void)ApxNode_Write_RefProvider_SteeringAngle(-125);
  (void)ApxNode_Write_RefProvider_EngineRpm(3250u);
  (void)ApxNode_Write_RefProvider_TorqueNm(18500);
  (void)ApxNode_Write_RefProvider_OdometerKm(42195u);
  (void)ApxNode_Write_RefProvider_EnergyDelta(-123456789LL);
  (void)ApxNode_Write_RefProvider_TimestampNs(1700000000000000000ULL);
  (void)ApxNode_Write_RefProvider_FaultActive(true);
  (void)ApxNode_Write_RefProvider_ControlByte(0xA5u);
  (void)ApxNode_Write_RefProvider_CanFrameIdBytes(can_id);

  memset(&blob, 0, sizeof(blob));
  blob.length = 4u;
  blob.data[0] = 0x11u;
  blob.data[1] = 0x22u;
  blob.data[2] = 0x33u;
  blob.data[3] = 0x44u;
  (void)ApxNode_Write_RefProvider_PayloadBlob(&blob);

  (void)ApxNode_Write_RefProvider_VinPrefix("YV1CZ91H");
  (void)ApxNode_Write_RefProvider_StationName("Goteborg-ES");
  (void)ApxNode_Write_RefProvider_DriverTag("DRV01");
  (void)ApxNode_Write_RefProvider_StatusText("APX-ES OK");
  (void)ApxNode_Write_RefProvider_WheelSpeeds(wheels);

  memset(&hist, 0, sizeof(hist));
  hist.length = 3u;
  hist.elements[0] = -100;
  hist.elements[1] = 0;
  hist.elements[2] = 250;
  (void)ApxNode_Write_RefProvider_SampleHistory(&hist);

  memset(&diag, 0, sizeof(diag));
  diag.Code = 404u;
  strcpy(diag.Label, "E_OK");
  diag.Severity = 2u;
  diag.Active = true;
  (void)ApxNode_Write_RefProvider_DiagEvent(&diag);

  pos.Coord.X = 123;
  pos.Coord.Y = -456;
  pos.Heading = 2700u;
  (void)ApxNode_Write_RefProvider_VehiclePosition(&pos);

  memset(&frame, 0, sizeof(frame));
  frame.Header[0] = 1u;
  frame.Header[1] = 2u;
  frame.Header[2] = 3u;
  frame.Header[3] = 4u;
  frame.Readings[0] = -10;
  frame.Readings[1] = 20;
  frame.Readings[2] = -30;
  frame.Payload = blob;
  frame.Seq = 7u;
  (void)ApxNode_Write_RefProvider_SensorFrame(&frame);

  (void)ApxNode_Write_RefProvider_Waypoints(wps);

  memset(&log, 0, sizeof(log));
  log.length = 2u;
  log.elements[0] = diag;
  log.elements[1].Code = 9001u;
  strcpy(log.elements[1].Label, "WARN");
  log.elements[1].Severity = 3u;
  log.elements[1].Active = false;
  (void)ApxNode_Write_RefProvider_DiagLog(&log);

  printf("[apx-es-RefProvider] Published values\n");
  fflush(stdout);
}

static void on_client_connected(void *arg, uint32_t connection_id)
{
  (void)arg;
  printf("[apx-es-RefProvider] Connected (id=%u)\n", (unsigned)connection_id);
  fflush(stdout);
}

static void on_client_disconnected(void *arg)
{
  (void)arg;
  m_disconnected_event = true;
  printf("[apx-es-RefProvider] Disconnected\n");
  fflush(stdout);
}

static void on_client_error(void *arg, apx_error_t err)
{
  (void)arg;
  fprintf(stderr, "[apx-es-RefProvider] Error %d\n", (int)err);
  fflush(stderr);
}

static void on_client_nack(void *arg, uint32_t code, char const *name)
{
  (void)arg;
  printf("[apx-es-RefProvider] NACK code=%u name=%s\n", (unsigned)code, (name != NULL) ? name : "");
  fflush(stdout);
}

void RefProvider_ConsumerAck_Cbk(ConsumerAck_t val)
{
  printf("[apx-es-RefProvider] ConsumerAck = 0x%08X\n", (unsigned)val);
  fflush(stdout);
}

void RefProvider_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if ((port_id == APX_REFPROVIDER_PROVIDE_PORT_AMBIENTTEMP) && (count > 0u) && !m_values_published)
  {
    m_values_published = true;
    write_reference_values();
  }
}

void RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[apx-es-RefProvider] ConsumerAck providers = %u\n", (unsigned)count);
  fflush(stdout);
}

void RefProvider_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[apx-es-RefProvider] ReadError port=%u err=%d\n", (unsigned)port_id, (int)error);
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
  bufs.provide_data = m_rp_out_buf;
  bufs.provide_data_cap = (uint32_t)sizeof(m_rp_out_buf);
  bufs.require_data = m_rp_in_buf;
  bufs.require_data_cap = (uint32_t)sizeof(m_rp_in_buf);
  bufs.provide_counts = m_rp_cout_buf;
  bufs.provide_counts_cap = 23u;
  bufs.require_counts = m_rp_cin_buf;
  bufs.require_counts_cap = 1u;

  err = apx_es_client_bind_node_storage(&m_client, &m_rp_node, &bufs);
  if (err == APX_NO_ERROR)
  {
    err = ApxNode_Attach_RefProvider((struct apx_client_tag *)&m_client);
  }
  if (err == APX_NO_ERROR)
  {
    err = apx_es_host_transport_connect(&m_transport, endpoint);
  }
  if (err != APX_NO_ERROR)
  {
    fprintf(stderr, "Init/connect failed: %d\n", (int)err);
    apx_es_host_transport_destroy(&m_transport);
    ApxNode_Detach_RefProvider();
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  while (!m_stop_requested && !m_disconnected_event)
  {
    (void)apx_es_host_transport_poll(&m_transport, &m_client, 20u);
  }

  apx_es_host_transport_destroy(&m_transport);
  ApxNode_Detach_RefProvider();
  apx_es_posix_lock_destroy(&m_posix_lock);
  return 0;
}
