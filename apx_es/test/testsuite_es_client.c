/*****************************************************************************
 * \file      testsuite_es_client.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Unit tests for dual-mode zero-heap apx_es_client_t
 *
 * Tests NumHeader16 (default), NumHeader32, and MESSAGE framing modes,
 * multi-node attachment, 32-byte MTU fragmentation of pre-compressed &
 * pre-signed RefProvider, NACK rejection, and disconnect/reconnect recovery.
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_RefProvider.h"
#include "ApxNode_SimpleClient.h"
#include "ApxNode_TempDisplay.h"
#include "ApxNode_TempSensor.h"
#include "CuTest.h"
#include "apx/numheader.h"
#include "apx_es/client.h"
#include "apx_es/rmf_codec.h"
#include "mock_transport.h"
#include "pack.h"
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// EXTERNAL SHARED CALLBACK HELPERS (from testsuite_es_node.c)
//////////////////////////////////////////////////////////////////////////////
void es_test_reset_callbacks(void);
uint32_t es_test_get_sc_speed_cbk_count(void);
VehicleSpeed_t es_test_get_sc_last_speed(void);
uint32_t es_test_get_sc_provide_count_cbk(void);
apx_port_count_t es_test_get_sc_last_provide_count(void);
uint32_t es_test_get_sc_require_count_cbk(void);
apx_port_count_t es_test_get_sc_last_require_count(void);
uint32_t es_test_get_lock_cbk_violations(void);
apx_es_lock_t es_test_make_lock(void);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE HELPERS
//////////////////////////////////////////////////////////////////////////////
typedef struct client_cb_tracker_tag
{
  uint32_t connected_count;
  uint32_t last_connection_id;
  uint32_t disconnected_count;
  uint32_t error_count;
  apx_error_t last_error;
  uint32_t nack_count;
  uint32_t last_nack_code;
  char last_nack_name[64];
} client_cb_tracker_t;

static void on_test_connected(void *arg, uint32_t connection_id)
{
  client_cb_tracker_t *tr = (client_cb_tracker_t *)arg;
  tr->connected_count++;
  tr->last_connection_id = connection_id;
}

static void on_test_disconnected(void *arg)
{
  client_cb_tracker_t *tr = (client_cb_tracker_t *)arg;
  tr->disconnected_count++;
}

static void on_test_error(void *arg, apx_error_t err)
{
  client_cb_tracker_t *tr = (client_cb_tracker_t *)arg;
  tr->error_count++;
  tr->last_error = err;
}

static void on_test_nack(void *arg, uint32_t error_code, char const *name)
{
  client_cb_tracker_t *tr = (client_cb_tracker_t *)arg;
  tr->nack_count++;
  tr->last_nack_code = error_code;
  if (name != NULL)
  {
    size_t len = strlen(name);
    if (len >= sizeof(tr->last_nack_name))
    {
      len = sizeof(tr->last_nack_name) - 1u;
    }
    memcpy(tr->last_nack_name, name, len);
    tr->last_nack_name[len] = '\0';
  }
}

/* Feeds one RMFP message (address header + payload) wrapped in NumHeader16 in chunked bytes */
static apx_error_t feed_nh16_message_chunked(
  apx_es_client_t *client, uint8_t const *msg, uint32_t msg_len, uint32_t chunk_size)
{
  uint8_t wire[512];
  size_t hdr_len = numheader_encode16(wire, sizeof(wire), (uint16_t)msg_len);
  uint32_t total;
  uint32_t off = 0u;
  if ((hdr_len == 0u) || ((hdr_len + (size_t)msg_len) > sizeof(wire)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }
  memcpy(wire + hdr_len, msg, msg_len);
  total = (uint32_t)hdr_len + msg_len;
  while (off < total)
  {
    uint32_t n = total - off;
    apx_error_t err;
    if ((chunk_size > 0u) && (n > chunk_size))
    {
      n = chunk_size;
    }
    err = apx_es_client_on_rx_bytes(client, wire + off, n);
    if (err != APX_NO_ERROR)
    {
      return err;
    }
    off += n;
  }
  return APX_NO_ERROR;
}

/* Pops the next NumHeader16-framed RMFP message from mock_transport, reassembling more_bit chunks */
static bool pop_nh16_reassembled(mock_transport_t *mt, uint32_t *out_addr, uint8_t *out_payload, uint32_t out_cap,
  uint32_t *out_len, uint32_t *out_chunk_count)
{
  uint32_t total = 0u;
  uint32_t chunks = 0u;
  bool first = true;
  uint32_t base_addr = 0u;

  while (mt->read_cursor < mt->frame_count)
  {
    mock_frame_t const *fr = &mt->frames[mt->read_cursor++];
    uint16_t payload_len = 0u;
    uint8_t const *body = numheader_decode16(fr->data, fr->data + fr->len, &payload_len);
    uint32_t addr = 0u;
    bool more = false;
    uint32_t hdr_len;
    uint32_t data_len;

    if ((body == NULL) || ((size_t)(body - fr->data) + (size_t)payload_len != (size_t)fr->len))
    {
      return false;
    }
    hdr_len = apx_es_rmf_address_decode(body, body + payload_len, &addr, &more);
    if (hdr_len == 0u)
    {
      return false;
    }
    data_len = (uint32_t)payload_len - hdr_len;
    if (first)
    {
      base_addr = addr;
      first = false;
    }
    if ((total + data_len) > out_cap)
    {
      return false;
    }
    if (data_len > 0u)
    {
      memcpy(out_payload + total, body + hdr_len, data_len);
      total += data_len;
    }
    chunks++;
    if (!more)
    {
      if (out_addr != NULL)
      {
        *out_addr = base_addr;
      }
      if (out_len != NULL)
      {
        *out_len = total;
      }
      if (out_chunk_count != NULL)
      {
        *out_chunk_count = chunks;
      }
      return true;
    }
  }
  return false;
}

static uint32_t build_accept_header_msg(uint8_t *out, uint32_t cap, uint32_t conn_id)
{
  uint8_t cmd[16];
  uint32_t cmd_len = apx_es_rmf_encode_header_accepted(cmd, sizeof(cmd), conn_id);
  uint32_t hdr_len = apx_es_rmf_address_encode(out, cap, RMF_CMD_AREA_START_ADDRESS, false);
  memcpy(out + hdr_len, cmd, cmd_len);
  return hdr_len + cmd_len;
}

static uint32_t build_open_file_msg(uint8_t *out, uint32_t cap, uint32_t addr)
{
  uint8_t cmd[16];
  uint32_t cmd_len = apx_es_rmf_encode_open_file(cmd, sizeof(cmd), addr);
  uint32_t hdr_len = apx_es_rmf_address_encode(out, cap, RMF_CMD_AREA_START_ADDRESS, false);
  memcpy(out + hdr_len, cmd, cmd_len);
  return hdr_len + cmd_len;
}

static uint32_t build_publish_file_msg(uint8_t *out, uint32_t cap, char const *name, uint32_t addr, uint32_t size)
{
  apx_es_rmf_file_info_t info;
  uint8_t cmd[160];
  uint32_t cmd_len;
  uint32_t hdr_len;
  size_t name_len = strlen(name);
  apx_es_rmf_file_info_init(&info);
  info.address = addr;
  info.size = size;
  info.rmf_file_type = RMF_FILE_TYPE_FIXED;
  info.digest_type = RMF_DIGEST_TYPE_NONE;
  if (name_len > APX_ES_MAX_FILE_NAME_LEN)
  {
    name_len = APX_ES_MAX_FILE_NAME_LEN;
  }
  memcpy(info.name, name, name_len);
  info.name[name_len] = '\0';
  cmd_len = apx_es_rmf_encode_publish_file(cmd, sizeof(cmd), &info);
  hdr_len = apx_es_rmf_address_encode(out, cap, RMF_CMD_AREA_START_ADDRESS, false);
  memcpy(out + hdr_len, cmd, cmd_len);
  return hdr_len + cmd_len;
}

static uint32_t build_data_write_msg(uint8_t *out, uint32_t cap, uint32_t addr, uint8_t const *data, uint32_t len)
{
  uint32_t hdr_len = apx_es_rmf_address_encode(out, cap, addr, false);
  memcpy(out + hdr_len, data, len);
  return hdr_len + len;
}

//////////////////////////////////////////////////////////////////////////////
// TEST CASES
//////////////////////////////////////////////////////////////////////////////

static void test_client_numheader16_default_handshake_and_simple_client(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  client_cb_tracker_t tr;
  apx_es_node_t sc_node;
  apx_es_node_buffers_t sc_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[256];
  uint8_t rx_buf[256];
  uint8_t stream_rx[256];
  uint8_t stream_frame[256];
  uint8_t out_buf[1];
  uint8_t in_buf[2];
  apx_port_count_t cout_buf[1];
  apx_port_count_t cin_buf[1];
  uint8_t msg[256];
  uint32_t msg_len;
  uint16_t greeting_len = 0u;
  uint8_t const *greeting_body;
  uint32_t addr = 0u;
  uint8_t payload[256];
  uint32_t payload_len = 0u;
  uint32_t chunks = 0u;
  uint32_t out_addr = RMF_INVALID_ADDRESS;
  uint32_t apx_addr = RMF_INVALID_ADDRESS;
  uint8_t wire_speed[2];

  es_test_reset_callbacks();
  memset(&tr, 0, sizeof(tr));
  mock_transport_init(&mt, 256u);

  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.rx_buf = rx_buf;
  cfg.rx_buf_size = (uint32_t)sizeof(rx_buf);
  cfg.stream_rx_buf = stream_rx;
  cfg.stream_rx_buf_size = (uint32_t)sizeof(stream_rx);
  cfg.stream_frame_buf = stream_frame;
  cfg.stream_frame_buf_size = (uint32_t)sizeof(stream_frame);
  cfg.transport = mock_transport_interface(&mt);
  cfg.lock = es_test_make_lock();
  cfg.cb_arg = &tr;
  cfg.on_connected = on_test_connected;
  cfg.on_disconnected = on_test_disconnected;
  cfg.on_error = on_test_error;
  cfg.on_nack = on_test_nack;
  /* framing_mode defaults to APX_ES_FRAMING_NUMHEADER16 (0) */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));
  CuAssertIntEquals(tc, APX_ES_FRAMING_NUMHEADER16, client.framing_mode);

  /* Attaching without bind_node_storage must fail deterministically */
  CuAssertIntEquals(tc, APX_INVALID_STATE_ERROR, ApxNode_Attach_SimpleClient((struct apx_client_tag *)&client));

  memset(&sc_bufs, 0, sizeof(sc_bufs));
  sc_bufs.provide_data = out_buf;
  sc_bufs.provide_data_cap = 1u;
  sc_bufs.require_data = in_buf;
  sc_bufs.require_data_cap = 2u;
  sc_bufs.provide_counts = cout_buf;
  sc_bufs.provide_counts_cap = 1u;
  sc_bufs.require_counts = cin_buf;
  sc_bufs.require_counts_cap = 1u;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &sc_node, &sc_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_SimpleClient((struct apx_client_tag *)&client));

  /* Open transport -> client sends NumHeader16-framed RMFP/1.1 Message-Size: 16 greeting */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  CuAssertIntEquals(tc, APX_ES_CLIENT_STATE_WAIT_GREETING_ACK, apx_es_client_get_state(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);

  greeting_body = numheader_decode16(mt.frames[0].data, mt.frames[0].data + mt.frames[0].len, &greeting_len);
  CuAssertPtrNotNull(tc, greeting_body);
  CuAssertIntEquals(tc, (int)strlen("RMFP/1.1\nMessage-Size: 16\n\n"), (int)greeting_len);
  CuAssertTrue(tc, memcmp(greeting_body, "RMFP/1.1\nMessage-Size: 16\n\n", greeting_len) == 0);
  mt.read_cursor = 1u;

  /* Server replies with ACCEPT_HEADER (conn_id = 42), fed in 3-byte chunks */
  msg_len = build_accept_header_msg(msg, sizeof(msg), 42u);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 3u));
  CuAssertTrue(tc, apx_es_client_is_connected(&client));
  CuAssertIntEquals(tc, 42, (int)apx_es_client_get_connection_id(&client));
  CuAssertIntEquals(tc, 1, (int)tr.connected_count);
  CuAssertIntEquals(tc, 42, (int)tr.last_connection_id);
  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient());

  /* Pump TX: expect PUBLISH_FILE for SimpleClient.out and SimpleClient.apx */
  CuAssertTrue(tc, apx_es_client_run(&client) >= 2u);
  while (pop_nh16_reassembled(&mt, &addr, payload, sizeof(payload), &payload_len, &chunks))
  {
    if (addr == RMF_CMD_AREA_START_ADDRESS)
    {
      uint32_t cmd_type = 0u;
      CuAssertTrue(tc, apx_es_rmf_decode_cmd_type(payload, payload + payload_len, &cmd_type) > 0u);
      if (cmd_type == RMF_CMD_PUBLISH_FILE_MSG)
      {
        apx_es_rmf_file_info_t info;
        apx_error_t dec_err = APX_NO_ERROR;
        CuAssertTrue(tc, apx_es_rmf_decode_publish_file(payload, payload + payload_len, &info, &dec_err) > 0u);
        CuAssertIntEquals(tc, APX_NO_ERROR, dec_err);
        if (strcmp(info.name, "SimpleClient.out") == 0)
        {
          out_addr = info.address;
        }
        else if (strcmp(info.name, "SimpleClient.apx") == 0)
        {
          apx_addr = info.address;
        }
      }
    }
  }
  CuAssertTrue(tc, out_addr != RMF_INVALID_ADDRESS);
  CuAssertTrue(tc, apx_addr != RMF_INVALID_ADDRESS);

  /* Server opens SimpleClient.out and publishes SimpleClient.in / .cout / .cin */
  msg_len = build_open_file_msg(msg, sizeof(msg), out_addr);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 2u));
  msg_len = build_publish_file_msg(msg, sizeof(msg), "SimpleClient.in", 0x00001000u, 2u);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 5u));
  msg_len =
    build_publish_file_msg(msg, sizeof(msg), "SimpleClient.cout", 0x00002000u, (uint32_t)sizeof(apx_port_count_t));
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 5u));
  msg_len =
    build_publish_file_msg(msg, sizeof(msg), "SimpleClient.cin", 0x00002400u, (uint32_t)sizeof(apx_port_count_t));
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 5u));
  CuAssertTrue(tc, apx_es_client_run(&client) >= 4u);
  mt.read_cursor = mt.frame_count;

  /* Server writes VehicleSpeed = 888 in 1-byte chunks -> callback fires cleanly */
  cutil_pack_u16_le(wire_speed, 888u);
  msg_len = build_data_write_msg(msg, sizeof(msg), 0x00001000u, wire_speed, 2u);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 1u));
  CuAssertIntEquals(tc, 1, (int)es_test_get_sc_speed_cbk_count());
  CuAssertIntEquals(tc, 888, (int)es_test_get_sc_last_speed());

  /* Server sets .cin = 1 and .cout = 1 (2-byte LE per port) */
  {
    uint8_t one_wire[sizeof(apx_port_count_t)];
    cutil_pack_u16_le(one_wire, 1u);
    msg_len = build_data_write_msg(msg, sizeof(msg), 0x00002000u, one_wire, (uint32_t)sizeof(one_wire));
    CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 1u));
    msg_len = build_data_write_msg(msg, sizeof(msg), 0x00002400u, one_wire, (uint32_t)sizeof(one_wire));
    CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 1u));
  }
  CuAssertIntEquals(tc, 1, (int)ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving());
  CuAssertIntEquals(tc, 1, (int)ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed());

  /* Application writes IsVehicleMoving = true -> transmitted over NumHeader16 */
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_SimpleClient_IsVehicleMoving(true));
  CuAssertIntEquals(tc, 1, (int)apx_es_client_run(&client));
  CuAssertTrue(tc, pop_nh16_reassembled(&mt, &addr, payload, sizeof(payload), &payload_len, &chunks));
  CuAssertIntEquals(tc, (int)out_addr, (int)addr);
  CuAssertIntEquals(tc, 1, (int)payload_len);
  CuAssertIntEquals(tc, 1, (int)payload[0]);

  /* Close transport -> .cin/.cout drop to 0, on_disconnected fires, 0 lock violations */
  apx_es_client_on_close(&client);
  CuAssertTrue(tc, !apx_es_client_is_connected(&client));
  CuAssertIntEquals(tc, 1, (int)tr.disconnected_count);
  CuAssertIntEquals(tc, 0, (int)ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving());
  CuAssertIntEquals(tc, 0, (int)ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed());
  CuAssertIntEquals(tc, 0, (int)es_test_get_sc_last_provide_count());
  CuAssertIntEquals(tc, 0, (int)es_test_get_sc_last_require_count());
  CuAssertIntEquals(tc, 0, (int)tr.error_count);
  CuAssertIntEquals(tc, 0, (int)es_test_get_lock_cbk_violations());

  ApxNode_Detach_SimpleClient();
}

static void test_client_numheader16_32b_mtu_signed_compressed_ref_provider(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t rp_node;
  apx_es_node_buffers_t rp_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[64];
  uint8_t stream_rx[256];
  uint8_t stream_frame[256];
  uint8_t out_buf[222];
  uint8_t in_buf[4];
  uint8_t msg[64];
  uint32_t msg_len;
  uint32_t addr = 0u;
  uint8_t payload[1024];
  uint32_t payload_len = 0u;
  uint32_t chunks = 0u;
  bool found_signed_compressed = false;
  uint32_t apx_addr = RMF_INVALID_ADDRESS;
  uint32_t apx_size = 0u;
  uint32_t total_frames = 0u;

  es_test_reset_callbacks();
  /* Tiny 32-byte transport MTU forces multi-chunk fragmentation on PUBLISH_SIGNED_COMPRESSED_FILE and .apx */
  mock_transport_init(&mt, 32u);

  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.stream_rx_buf = stream_rx;
  cfg.stream_rx_buf_size = (uint32_t)sizeof(stream_rx);
  cfg.stream_frame_buf = stream_frame;
  cfg.stream_frame_buf_size = (uint32_t)sizeof(stream_frame);
  cfg.transport = mock_transport_interface(&mt);
  cfg.framing_mode = APX_ES_FRAMING_NUMHEADER16;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&rp_bufs, 0, sizeof(rp_bufs));
  rp_bufs.provide_data = out_buf;
  rp_bufs.provide_data_cap = (uint32_t)sizeof(out_buf);
  rp_bufs.require_data = in_buf;
  rp_bufs.require_data_cap = (uint32_t)sizeof(in_buf);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &rp_node, &rp_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider((struct apx_client_tag *)&client));

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);
  mt.read_cursor = 1u;

  msg_len = build_accept_header_msg(msg, sizeof(msg), 7u);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 4u));

  /* Drain publish commands across 32-byte MTU */
  while (apx_es_file_manager_has_pending_tx(&client.file_manager))
  {
    total_frames += apx_es_client_run(&client);
  }
  CuAssertTrue(tc, total_frames > 4u);

  /* Reassemble publish commands and verify PUBLISH_SIGNED_COMPRESSED_FILE for RefProvider.apx */
  while (pop_nh16_reassembled(&mt, &addr, payload, sizeof(payload), &payload_len, &chunks))
  {
    uint32_t cmd_type = 0u;
    CuAssertIntEquals(tc, (int)RMF_CMD_AREA_START_ADDRESS, (int)addr);
    CuAssertTrue(tc, apx_es_rmf_decode_cmd_type(payload, payload + payload_len, &cmd_type) > 0u);
    if (cmd_type == RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG)
    {
      apx_es_rmf_file_info_t info;
      apx_error_t dec_err = APX_NO_ERROR;
      CuAssertTrue(tc, apx_es_rmf_decode_publish_file(payload, payload + payload_len, &info, &dec_err) > 0u);
      CuAssertIntEquals(tc, APX_NO_ERROR, dec_err);
      CuAssertTrue(tc, chunks > 1u); /* Fragmented over 32-byte MTU! */
      CuAssertIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, info.signature_type);
      CuAssertIntEquals(tc, RMF_DIGEST_TYPE_SHA256, info.digest_type);
      CuAssertIntEquals(tc, 728, (int)info.size);
      CuAssertIntEquals(tc, 1741, (int)info.uncompressed_size);
      found_signed_compressed = true;
      apx_addr = info.address;
      apx_size = info.size;
    }
  }
  CuAssertTrue(tc, found_signed_compressed);

  /* Server opens RefProvider.apx -> streams all 728 compressed bytes in 32-byte MTU chunks */
  mock_transport_reset(&mt);
  msg_len = build_open_file_msg(msg, sizeof(msg), apx_addr);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 4u));
  while (apx_es_file_manager_has_pending_tx(&client.file_manager))
  {
    (void)apx_es_client_run(&client);
  }
  CuAssertTrue(tc, pop_nh16_reassembled(&mt, &addr, payload, sizeof(payload), &payload_len, &chunks));
  CuAssertIntEquals(tc, (int)apx_addr, (int)addr);
  CuAssertIntEquals(tc, (int)apx_size, (int)payload_len);
  CuAssertTrue(tc, chunks >= 25u);

  ApxNode_Detach_RefProvider();
}

static void test_client_numheader16_and_numheader32_multibyte_framing(CuTest *tc)
{
  /* Verify >127-byte frames use 2-byte NumHeader16 vs 4-byte NumHeader32 */
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t rp_node;
  apx_es_node_buffers_t rp_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[512];
  uint8_t stream_rx[512];
  uint8_t stream_frame[512];
  uint8_t out_buf[222];
  uint8_t in_buf[4];
  uint8_t msg[64];
  uint32_t msg_len;
  uint32_t nh32_len = 0u;
  uint8_t const *body;

  /* Part A: NumHeader16 with 512-byte MTU -> 222-byte RefProvider.out uses 2-byte NumHeader16 (0x80 high bit) */
  mock_transport_init(&mt, 512u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.stream_rx_buf = stream_rx;
  cfg.stream_rx_buf_size = (uint32_t)sizeof(stream_rx);
  cfg.stream_frame_buf = stream_frame;
  cfg.stream_frame_buf_size = (uint32_t)sizeof(stream_frame);
  cfg.transport = mock_transport_interface(&mt);
  cfg.framing_mode = APX_ES_FRAMING_NUMHEADER16;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&rp_bufs, 0, sizeof(rp_bufs));
  rp_bufs.provide_data = out_buf;
  rp_bufs.provide_data_cap = 222u;
  rp_bufs.require_data = in_buf;
  rp_bufs.require_data_cap = 4u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &rp_node, &rp_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider((struct apx_client_tag *)&client));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  msg_len = build_accept_header_msg(msg, sizeof(msg), 1u);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 64u));
  (void)apx_es_client_run(&client);
  mock_transport_reset(&mt);

  /* Open RefProvider.out (address 0x00000000) -> 222 + 2 = 224-byte RMFP frame -> 2-byte NumHeader16 */
  msg_len = build_open_file_msg(msg, sizeof(msg), rp_node.out_file.info.address);
  CuAssertIntEquals(tc, APX_NO_ERROR, feed_nh16_message_chunked(&client, msg, msg_len, 64u));
  CuAssertIntEquals(tc, 1, (int)apx_es_client_run(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);
  CuAssertTrue(tc, (mt.frames[0].data[0] & 0x80u) != 0u);
  CuAssertIntEquals(tc, 226, (int)mt.frames[0].len); /* 2-byte NH16 + 2-byte low addr + 222-byte .out */
  ApxNode_Detach_RefProvider();

  /* Part B: NumHeader32 mode sends Message-Size: 32 and encodes >127-byte frames with 4-byte NumHeader32 */
  mock_transport_init(&mt, 512u);
  cfg.framing_mode = APX_ES_FRAMING_NUMHEADER32;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &rp_node, &rp_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider((struct apx_client_tag *)&client));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);
  body = numheader_decode32(mt.frames[0].data, mt.frames[0].data + mt.frames[0].len, &nh32_len);
  CuAssertPtrNotNull(tc, body);
  CuAssertTrue(tc, memcmp(body, "RMFP/1.1\nMessage-Size: 32\n\n", nh32_len) == 0);

  /* Feed ACCEPT_HEADER wrapped in NumHeader32 */
  {
    uint8_t wire[64];
    size_t hlen;
    msg_len = build_accept_header_msg(msg, sizeof(msg), 2u);
    hlen = numheader_encode32(wire, sizeof(wire), msg_len);
    memcpy(wire + hlen, msg, msg_len);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_rx_bytes(&client, wire, (uint32_t)hlen + msg_len));
    (void)apx_es_client_run(&client);
    mock_transport_reset(&mt);

    msg_len = build_open_file_msg(msg, sizeof(msg), rp_node.out_file.info.address);
    hlen = numheader_encode32(wire, sizeof(wire), msg_len);
    memcpy(wire + hlen, msg, msg_len);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_rx_bytes(&client, wire, (uint32_t)hlen + msg_len));
  }
  CuAssertIntEquals(tc, 1, (int)apx_es_client_run(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);
  CuAssertIntEquals(tc, 228, (int)mt.frames[0].len); /* 4-byte NH32 + 2-byte low addr + 222-byte .out */
  ApxNode_Detach_RefProvider();
}

static void test_client_message_mode_multi_node(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t sensor_node;
  apx_es_node_t display_node;
  apx_es_node_buffers_t sensor_bufs;
  apx_es_node_buffers_t display_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[256];
  uint8_t sensor_out[2];
  uint8_t display_in[2];
  uint8_t msg[128];
  uint32_t msg_len;
  uint32_t addr = 0u;
  uint8_t payload[256];
  uint32_t payload_len = 0u;
  uint32_t chunks = 0u;
  uint32_t published_count = 0u;
  TempDisplay_Temperature_t temp = 0;

  mock_transport_init(&mt, 256u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  /* Note: stream_rx_buf and stream_frame_buf intentionally NULL in MESSAGE mode! */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&sensor_bufs, 0, sizeof(sensor_bufs));
  sensor_bufs.provide_data = sensor_out;
  sensor_bufs.provide_data_cap = 2u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &sensor_node, &sensor_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempSensor((struct apx_client_tag *)&client));

  memset(&display_bufs, 0, sizeof(display_bufs));
  display_bufs.require_data = display_in;
  display_bufs.require_data_cap = 2u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &display_node, &display_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempDisplay((struct apx_client_tag *)&client));

  /* Open sends raw greeting text without NumHeader */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  CuAssertIntEquals(tc, 1, (int)mt.frame_count);
  CuAssertIntEquals(tc, (int)strlen("RMFP/1.1\nMessage-Size: 16\n\n"), (int)mt.frames[0].len);
  CuAssertTrue(tc, memcmp(mt.frames[0].data, "RMFP/1.1\nMessage-Size: 16\n\n", mt.frames[0].len) == 0);
  mt.read_cursor = 1u;

  /* Feed raw RMFP ACCEPT_HEADER via on_message */
  msg_len = build_accept_header_msg(msg, sizeof(msg), 99u);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_message(&client, msg, msg_len));
  CuAssertTrue(tc, apx_es_client_is_connected(&client));

  /* Should publish 3 local files: TempSensor.out, TempSensor.apx, TempDisplay.apx */
  CuAssertTrue(tc, apx_es_client_run(&client) >= 3u);
  while (mock_transport_pop_reassembled(&mt, &addr, payload, sizeof(payload), &payload_len, &chunks))
  {
    if (addr == RMF_CMD_AREA_START_ADDRESS)
    {
      published_count++;
    }
  }
  CuAssertIntEquals(tc, 3, (int)published_count);

  /* Peer publishes TempDisplay.in and writes 375 (+37.5 C) */
  msg_len = build_publish_file_msg(msg, sizeof(msg), "TempDisplay.in", 0x00001000u, 2u);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_message(&client, msg, msg_len));
  (void)apx_es_client_run(&client);

  {
    uint8_t wire_t[2];
    cutil_pack_u16_le(wire_t, (uint16_t)375);
    msg_len = build_data_write_msg(msg, sizeof(msg), 0x00001000u, wire_t, 2u);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_message(&client, msg, msg_len));
  }
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_TempDisplay_Temperature(&temp));
  CuAssertIntEquals(tc, 375, (int)temp);

  ApxNode_Detach_TempSensor();
  ApxNode_Detach_TempDisplay();
}

static void test_client_nack_and_reconnect(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  client_cb_tracker_t tr;
  apx_es_node_t sensor_node;
  apx_es_node_buffers_t sensor_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[256];
  uint8_t sensor_out[2];
  uint8_t msg[128];
  uint8_t cmd[64];
  uint32_t hdr_len;
  uint32_t cmd_len;

  memset(&tr, 0, sizeof(tr));
  mock_transport_init(&mt, 256u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  cfg.cb_arg = &tr;
  cfg.on_connected = on_test_connected;
  cfg.on_disconnected = on_test_disconnected;
  cfg.on_nack = on_test_nack;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&sensor_bufs, 0, sizeof(sensor_bufs));
  sensor_bufs.provide_data = sensor_out;
  sensor_bufs.provide_data_cap = 2u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &sensor_node, &sensor_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempSensor((struct apx_client_tag *)&client));

  /* Attempt 1: Server replies with NACK during greeting -> client stays non-connected, on_nack fires */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  cmd_len = apx_es_rmf_encode_nack(cmd, sizeof(cmd), 0x1001u, "greeting");
  hdr_len = apx_es_rmf_address_encode(msg, sizeof(msg), RMF_CMD_AREA_START_ADDRESS, false);
  memcpy(msg + hdr_len, cmd, cmd_len);
  CuAssertIntEquals(tc, (int)0x1001, apx_es_client_on_message(&client, msg, hdr_len + cmd_len));
  CuAssertTrue(tc, !apx_es_client_is_connected(&client));
  CuAssertIntEquals(tc, 1, (int)tr.nack_count);
  CuAssertIntEquals(tc, 0x1001, (int)tr.last_nack_code);
  CuAssertStrEquals(tc, "greeting", tr.last_nack_name);

  /* Close and reconnect -> Attempt 2 succeeds cleanly */
  apx_es_client_on_close(&client);
  mock_transport_reset(&mt);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_open(&client));
  cmd_len = build_accept_header_msg(msg, sizeof(msg), 123u);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_on_message(&client, msg, cmd_len));
  CuAssertTrue(tc, apx_es_client_is_connected(&client));
  CuAssertIntEquals(tc, 123, (int)apx_es_client_get_connection_id(&client));
  CuAssertTrue(tc, apx_es_client_run(&client) >= 2u);

  ApxNode_Detach_TempSensor();
}

//////////////////////////////////////////////////////////////////////////////
// SUITE EXPORT
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_es_client(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_client_numheader16_default_handshake_and_simple_client);
  SUITE_ADD_TEST(suite, test_client_numheader16_32b_mtu_signed_compressed_ref_provider);
  SUITE_ADD_TEST(suite, test_client_numheader16_and_numheader32_multibyte_framing);
  SUITE_ADD_TEST(suite, test_client_message_mode_multi_node);
  SUITE_ADD_TEST(suite, test_client_nack_and_reconnect);
  return suite;
}
