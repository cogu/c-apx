/*****************************************************************************
 * \file      es_simple_client_main.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap APX-ES host runner for unmodified ApxNode_SimpleClient.c
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#define _POSIX_C_SOURCE 200809L
#include "ApxNode_SimpleClient.h"
#include "ApxNode_SimpleClient_Cbk.h"
#include "apx_es/client.h"
#include "apx_es_host_platform.h"
#include "apx_es_host_transport.h"
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES (static buffers - zero heap in APX-ES runtime!)
//////////////////////////////////////////////////////////////////////////////
static volatile sig_atomic_t m_stop_requested = 0;
static bool m_is_moving = false;
static bool m_disconnected_event = false;

static apx_es_client_t m_client;
static apx_es_node_t m_sc_node;
static apx_es_posix_lock_t m_posix_lock;
static apx_es_host_transport_t m_transport;

static uint8_t m_cmd_queue_buf[32u * sizeof(apx_es_cmd_t)];
static uint8_t m_tx_buf[4096];
static uint8_t m_rx_buf[4096];
static uint8_t m_stream_rx_buf[4096];
static uint8_t m_stream_frame_buf[4096];

static uint8_t m_sc_out_buf[1];
static uint8_t m_sc_in_buf[2];
static apx_port_count_t m_sc_cout_buf[1];
static apx_port_count_t m_sc_cin_buf[1];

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
  m_disconnected_event = false;
  printf("[apx-es-SimpleClient] Connected (id=%u)\n", (unsigned)connection_id);
  fflush(stdout);
}

static void on_client_disconnected(void *arg)
{
  (void)arg;
  m_disconnected_event = true;
  printf("[apx-es-SimpleClient] Disconnected\n");
  fflush(stdout);
}

static void on_client_error(void *arg, apx_error_t err)
{
  (void)arg;
  fprintf(stderr, "[apx-es-SimpleClient] Error %d\n", (int)err);
  fflush(stderr);
}

static void on_client_nack(void *arg, uint32_t code, char const *name)
{
  (void)arg;
  printf("[apx-es-SimpleClient] NACK code=%u name=%s\n", (unsigned)code, (name != NULL) ? name : "");
  fflush(stdout);
}

void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val)
{
  bool moving;
  if (!ApxNode_IsConnected_SimpleClient_VehicleSpeed())
  {
    return;
  }
  printf("[apx-es-SimpleClient] VehicleSpeed = %u\n", (unsigned)val);
  moving = (val > 0u);
  if (moving != m_is_moving)
  {
    m_is_moving = moving;
    (void)ApxNode_Write_SimpleClient_IsVehicleMoving(moving);
    printf("[apx-es-SimpleClient] IsVehicleMoving -> %s\n", moving ? "true" : "false");
  }
  fflush(stdout);
}

void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[apx-es-SimpleClient] IsVehicleMoving consumers = %u\n", (unsigned)count);
  fflush(stdout);
}

void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count)
{
  printf("[apx-es-SimpleClient] VehicleSpeed providers = %u\n", (unsigned)count);
  fflush(stdout);
}

void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  fprintf(stderr, "[apx-es-SimpleClient] ReadError port=%u err=%d\n", (unsigned)port_id, (int)error);
  fflush(stderr);
}

static void sleep_ms(uint32_t ms)
{
  struct timespec ts;
  ts.tv_sec = (time_t)(ms / 1000u);
  ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
  (void)nanosleep(&ts, NULL);
}

//////////////////////////////////////////////////////////////////////////////
// MAIN
//////////////////////////////////////////////////////////////////////////////
int main(int argc, char **argv)
{
  char const *endpoint = "/tmp/apx.socket";
  apx_es_framing_mode_t framing = APX_ES_FRAMING_NUMHEADER16;
  uint32_t mtu_cap = 0u;
  bool reconnect = false;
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
      if (strcmp(argv[i], "nh32") == 0)
      {
        framing = APX_ES_FRAMING_NUMHEADER32;
      }
      else if (strcmp(argv[i], "nh16") == 0)
      {
        framing = APX_ES_FRAMING_NUMHEADER16;
      }
      else
      {
        fprintf(stderr, "Unknown framing '%s'\n", argv[i]);
        return 1;
      }
    }
    else if ((strcmp(argv[i], "--mtu") == 0) && ((i + 1) < argc))
    {
      mtu_cap = (uint32_t)strtoul(argv[++i], NULL, 10);
    }
    else if (strcmp(argv[i], "--reconnect") == 0)
    {
      reconnect = true;
    }
    else
    {
      fprintf(stderr, "Usage: %s -c <endpoint> [--framing nh16|nh32] [--mtu N] [--reconnect]\n", argv[0]);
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
  cfg.cmd_queue_capacity = 32u;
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
    fprintf(stderr, "apx_es_client_create failed: %d\n", (int)err);
    apx_es_host_transport_destroy(&m_transport);
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  memset(&bufs, 0, sizeof(bufs));
  bufs.provide_data = m_sc_out_buf;
  bufs.provide_data_cap = (uint32_t)sizeof(m_sc_out_buf);
  bufs.require_data = m_sc_in_buf;
  bufs.require_data_cap = (uint32_t)sizeof(m_sc_in_buf);
  bufs.provide_counts = m_sc_cout_buf;
  bufs.provide_counts_cap = 1u;
  bufs.require_counts = m_sc_cin_buf;
  bufs.require_counts_cap = 1u;

  err = apx_es_client_bind_node_storage(&m_client, &m_sc_node, &bufs);
  if (err == APX_NO_ERROR)
  {
    err = ApxNode_Attach_SimpleClient((struct apx_client_tag *)&m_client);
  }
  if (err != APX_NO_ERROR)
  {
    fprintf(stderr, "ApxNode_Attach_SimpleClient failed: %d\n", (int)err);
    apx_es_host_transport_destroy(&m_transport);
    apx_es_posix_lock_destroy(&m_posix_lock);
    return 1;
  }

  while (!m_stop_requested)
  {
    err = apx_es_host_transport_connect(&m_transport, endpoint);
    if (err != APX_NO_ERROR)
    {
      if (!reconnect)
      {
        fprintf(stderr, "Failed to connect to %s\n", endpoint);
        break;
      }
      sleep_ms(50u);
      continue;
    }

    m_disconnected_event = false;
    while (!m_stop_requested && !m_disconnected_event)
    {
      (void)apx_es_host_transport_poll(&m_transport, &m_client, 20u);
    }

    apx_es_host_transport_close(&m_transport);
    if (!reconnect)
    {
      break;
    }
    if (!m_stop_requested)
    {
      sleep_ms(50u);
    }
  }

  apx_es_host_transport_destroy(&m_transport);
  ApxNode_Detach_SimpleClient();
  apx_es_posix_lock_destroy(&m_posix_lock);
  return 0;
}
