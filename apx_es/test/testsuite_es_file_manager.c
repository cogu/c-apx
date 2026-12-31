/*****************************************************************************
 * \file      testsuite_es_file_manager.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Unit tests for zero-heap cooperative apx_es_file_manager
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include "apx_es/file_manager.h"
#include "mock_transport.h"
#include <string.h>

typedef struct fm_spy_tag
{
  int lock_depth;
  int lock_calls;
  int unlock_calls;
  int cb_while_locked;
  int open_calls;
  int close_calls;
  int write_calls;
  uint32_t last_write_offset;
  uint32_t last_write_len;
  int error_calls;
  apx_error_t last_error;
  int nack_calls;
  uint32_t last_nack_err;
  char last_nack_name[APX_ES_MAX_FILE_NAME_LEN + 1u];
  int remote_pub_calls;
  int remote_revoke_calls;
} fm_spy_t;

static void spy_lock(void *arg)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  spy->lock_depth++;
  spy->lock_calls++;
}

static void spy_unlock(void *arg)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  spy->lock_depth--;
  spy->unlock_calls++;
}

static apx_error_t on_file_open_spy(void *arg, apx_es_file_t *file)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  (void)file;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->open_calls++;
  return APX_NO_ERROR;
}

static apx_error_t on_file_close_spy(void *arg, apx_es_file_t *file)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  (void)file;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->close_calls++;
  return APX_NO_ERROR;
}

static apx_error_t on_file_write_spy(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  (void)file;
  (void)src;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->write_calls++;
  spy->last_write_offset = offset;
  spy->last_write_len = len;
  return APX_NO_ERROR;
}

static void on_error_spy(void *arg, apx_error_t err)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->error_calls++;
  spy->last_error = err;
}

static void on_nack_spy(void *arg, uint32_t error_code, char const *name)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->nack_calls++;
  spy->last_nack_err = error_code;
  if (name != NULL)
  {
    strncpy(spy->last_nack_name, name, sizeof(spy->last_nack_name) - 1u);
    spy->last_nack_name[sizeof(spy->last_nack_name) - 1u] = '\0';
  }
}

static void on_remote_pub_spy(void *arg, apx_es_rmf_file_info_t const *info)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  (void)info;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->remote_pub_calls++;
}

static void on_remote_revoke_spy(void *arg, apx_es_file_t *file)
{
  fm_spy_t *spy = (fm_spy_t *)arg;
  (void)file;
  if (spy->lock_depth != 0)
  {
    spy->cb_while_locked++;
  }
  spy->remote_revoke_calls++;
}

static uint32_t build_cmd_frame(uint8_t *out, uint32_t cap, uint8_t const *cmd_payload, uint32_t cmd_len)
{
  apx_size_t const hdr_len = apx_es_rmf_address_encode(out, cap, RMF_CMD_AREA_START_ADDRESS, false);
  memcpy(out + hdr_len, cmd_payload, (size_t)cmd_len);
  return hdr_len + cmd_len;
}

static void run_mtu_upload_scenario(CuTest *tc, uint32_t mtu, bool signed_compressed)
{
  uint8_t cmd_q_buf[sizeof(apx_es_cmd_t) * 16u];
  uint8_t tx_buf[1024];
  uint8_t rx_buf[512];
  uint8_t apx_rom[260];
  uint8_t out_ram[20];
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t sig[RMF_SIGNATURE_SIZE_ECDSA_P256];
  apx_es_file_t apx_file;
  apx_es_file_t out_file;
  apx_es_file_manager_t fm;
  apx_es_file_manager_config_t cfg;
  mock_transport_t mock;
  fm_spy_t spy;
  uint32_t i;

  memset(&spy, 0, sizeof(spy));
  for (i = 0u; i < sizeof(apx_rom); i++)
  {
    apx_rom[i] = (uint8_t)((i * 7u + 3u) & 0xFFu);
  }
  for (i = 0u; i < sizeof(out_ram); i++)
  {
    out_ram[i] = (uint8_t)(0x50u + i);
  }
  memset(digest, 0xABu, sizeof(digest));
  memset(sig, 0xCDu, sizeof(sig));

  mock_transport_init(&mock, mtu);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_q_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (mtu < sizeof(tx_buf)) ? mtu : (uint32_t)sizeof(tx_buf);
  cfg.rx_buf = rx_buf;
  cfg.rx_buf_size = sizeof(rx_buf);
  cfg.transport = mock_transport_interface(&mock);
  cfg.lock.lock = spy_lock;
  cfg.lock.unlock = spy_unlock;
  cfg.lock.arg = &spy;
  cfg.cb_arg = &spy;
  cfg.on_error = on_error_spy;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_create(&fm, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_const(&apx_file, "Node.apx", apx_rom, sizeof(apx_rom)));
  if (signed_compressed)
  {
    CuAssertIntEquals(
      tc, APX_NO_ERROR, apx_es_file_set_compression(&apx_file, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, 900u));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_set_digest(&apx_file, RMF_DIGEST_TYPE_SHA256, digest));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_set_signature(&apx_file, RMF_SIGNATURE_TYPE_ECDSA_P256, sig));
  }
  apx_es_file_set_handlers(&apx_file, &spy, on_file_open_spy, on_file_close_spy, NULL, NULL);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&out_file, "Node.out", out_ram, sizeof(out_ram)));
  apx_es_file_set_handlers(&out_file, &spy, on_file_open_spy, on_file_close_spy, NULL, NULL);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_attach_local_file(&fm, &apx_file));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_attach_local_file(&fm, &out_file));

  /* Connect and pump all publish frames */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_connected(&fm));
  CuAssertTrue(tc, apx_es_file_manager_run(&fm) > 0u);
  CuAssertFalse(tc, apx_es_file_manager_has_pending_tx(&fm));

  /* Reassemble the 2 publish commands (sorted order: .out at 0x0 first, .apx at 0x4000000 second) */
  {
    uint32_t addr = 0u;
    uint8_t msg[256];
    uint32_t len = 0u;
    uint32_t chunks = 0u;
    apx_es_rmf_file_info_t pub1;
    apx_es_rmf_file_info_t pub2;
    apx_error_t err = APX_NO_ERROR;

    CuAssertTrue(tc, mock_transport_pop_reassembled(&mock, &addr, msg, sizeof(msg), &len, &chunks));
    CuAssertUIntEquals(tc, RMF_CMD_AREA_START_ADDRESS, addr);
    CuAssertTrue(tc, apx_es_rmf_decode_publish_file(msg, msg + len, &pub1, &err) > 0u);
    CuAssertStrEquals(tc, "Node.out", pub1.name);

    CuAssertTrue(tc, mock_transport_pop_reassembled(&mock, &addr, msg, sizeof(msg), &len, &chunks));
    CuAssertUIntEquals(tc, RMF_CMD_AREA_START_ADDRESS, addr);
    CuAssertTrue(tc, apx_es_rmf_decode_publish_file(msg, msg + len, &pub2, &err) > 0u);
    CuAssertStrEquals(tc, "Node.apx", pub2.name);
    if (signed_compressed)
    {
      CuAssertUIntEquals(tc, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, pub2.compression_type);
      CuAssertUIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, pub2.signature_type);
      CuAssertUIntEquals(tc, 900u, pub2.uncompressed_size);
      CuAssertIntEquals(tc, 0, memcmp(pub2.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256));
      if (mtu <= 64u)
      {
        CuAssertTrue(tc, chunks > 1u);
      }
    }
  }

  /* Peer opens Node.apx -> file manager fragments entire 260-byte ROM payload */
  {
    uint8_t cmd_payload[16];
    uint8_t frame[32];
    apx_size_t const cmd_len =
      apx_es_rmf_encode_open_file(cmd_payload, sizeof(cmd_payload), APX_DEFINITION_ADDRESS_START);
    uint32_t const frame_len = build_cmd_frame(frame, sizeof(frame), cmd_payload, cmd_len);
    uint32_t addr = 0u;
    uint8_t reassembled[512];
    uint32_t len = 0u;
    uint32_t chunks = 0u;

    mock_transport_reset(&mock);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frame, frame_len));
    CuAssertIntEquals(tc, 1, spy.open_calls);
    CuAssertTrue(tc, apx_file.is_open);

    CuAssertTrue(tc, apx_es_file_manager_run(&fm) > 0u);
    CuAssertFalse(tc, apx_es_file_manager_has_pending_tx(&fm));

    CuAssertTrue(tc, mock_transport_pop_reassembled(&mock, &addr, reassembled, sizeof(reassembled), &len, &chunks));
    CuAssertUIntEquals(tc, APX_DEFINITION_ADDRESS_START, addr);
    CuAssertUIntEquals(tc, sizeof(apx_rom), len);
    CuAssertIntEquals(tc, 0, memcmp(reassembled, apx_rom, sizeof(apx_rom)));
    if (mtu < sizeof(apx_rom))
    {
      CuAssertTrue(tc, chunks > 1u);
    }
    else
    {
      CuAssertUIntEquals(tc, 1u, chunks);
    }
  }

  CuAssertIntEquals(tc, 0, spy.error_calls);
  CuAssertIntEquals(tc, 0, spy.cb_while_locked);
  CuAssertIntEquals(tc, 0, spy.lock_depth);
}

static void test_tx_fragmentation_across_mtus(CuTest *tc)
{
  run_mtu_upload_scenario(tc, 16u, false);
  run_mtu_upload_scenario(tc, 32u, false);
  run_mtu_upload_scenario(tc, 64u, false);
  run_mtu_upload_scenario(tc, 1024u, false);
  run_mtu_upload_scenario(tc, 16u, true);
  run_mtu_upload_scenario(tc, 32u, true);
  run_mtu_upload_scenario(tc, 64u, true);
  run_mtu_upload_scenario(tc, 1024u, true);
}

static void test_backpressure_and_busy_retry(CuTest *tc)
{
  uint8_t cmd_q_buf[sizeof(apx_es_cmd_t) * 8u];
  uint8_t tx_buf[32];
  uint8_t data[40];
  apx_es_file_t out_file;
  apx_es_file_manager_t fm;
  apx_es_file_manager_config_t cfg;
  mock_transport_t mock;
  uint32_t i;

  for (i = 0u; i < sizeof(data); i++)
  {
    data[i] = (uint8_t)(i + 1u);
  }

  mock_transport_init(&mock, 20u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_q_buf;
  cfg.cmd_queue_capacity = 8u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mock);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_create(&fm, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&out_file, "Out.out", data, sizeof(data)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_attach_local_file(&fm, &out_file));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_connected(&fm));
  CuAssertTrue(tc, apx_es_file_manager_run(&fm) > 0u);
  mock_transport_reset(&mock);

  /* Open Out.out */
  {
    uint8_t cmd_payload[16];
    uint8_t frame[32];
    apx_size_t const cmd_len = apx_es_rmf_encode_open_file(cmd_payload, sizeof(cmd_payload), 0u);
    uint32_t const frame_len = build_cmd_frame(frame, sizeof(frame), cmd_payload, cmd_len);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frame, frame_len));
  }

  /* Simulate send_avail == 0 -> run() sends 0 frames but preserves pending TX */
  mock_transport_set_avail(&mock, 0u);
  CuAssertUIntEquals(tc, 0u, apx_es_file_manager_run(&fm));
  CuAssertTrue(tc, apx_es_file_manager_has_pending_tx(&fm));

  /* Simulate send() returning APX_BUSY_ERROR twice */
  mock_transport_set_avail(&mock, 20u);
  mock.busy_fail_count = 2u;
  CuAssertUIntEquals(tc, 0u, apx_es_file_manager_run(&fm));
  CuAssertUIntEquals(tc, 0u, apx_es_file_manager_run(&fm));
  CuAssertTrue(tc, apx_es_file_manager_has_pending_tx(&fm));

  /* Next run completes all chunks cleanly without data loss */
  CuAssertTrue(tc, apx_es_file_manager_run(&fm) > 0u);
  CuAssertFalse(tc, apx_es_file_manager_has_pending_tx(&fm));
  {
    uint32_t addr = 0u;
    uint8_t reassembled[64];
    uint32_t len = 0u;
    uint32_t chunks = 0u;
    CuAssertTrue(tc, mock_transport_pop_reassembled(&mock, &addr, reassembled, sizeof(reassembled), &len, &chunks));
    CuAssertUIntEquals(tc, 0u, addr);
    CuAssertUIntEquals(tc, sizeof(data), len);
    CuAssertIntEquals(tc, 0, memcmp(reassembled, data, sizeof(data)));
    CuAssertTrue(tc, chunks >= 3u);
  }
}

static void test_remote_file_fragmented_rx_and_reconnect(CuTest *tc)
{
  uint8_t cmd_q_buf[sizeof(apx_es_cmd_t) * 16u];
  uint8_t tx_buf[128];
  uint8_t rx_buf[128];
  uint8_t in_ram[32];
  uint8_t expected[32];
  apx_es_file_t in_file;
  apx_es_file_manager_t fm;
  apx_es_file_manager_config_t cfg;
  mock_transport_t mock;
  fm_spy_t spy;
  uint32_t i;

  memset(&spy, 0, sizeof(spy));
  memset(in_ram, 0, sizeof(in_ram));
  for (i = 0u; i < sizeof(expected); i++)
  {
    expected[i] = (uint8_t)(0x20u + i);
  }

  mock_transport_init(&mock, 128u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_q_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = sizeof(tx_buf);
  cfg.rx_buf = rx_buf;
  cfg.rx_buf_size = sizeof(rx_buf);
  cfg.transport = mock_transport_interface(&mock);
  cfg.lock.lock = spy_lock;
  cfg.lock.unlock = spy_unlock;
  cfg.lock.arg = &spy;
  cfg.cb_arg = &spy;
  cfg.on_error = on_error_spy;
  cfg.on_nack = on_nack_spy;
  cfg.on_remote_file_published = on_remote_pub_spy;
  cfg.on_remote_file_revoked = on_remote_revoke_spy;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_create(&fm, &cfg));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_es_file_create_remote(&in_file, "Node.in", in_ram, sizeof(in_ram), sizeof(in_ram)));
  apx_es_file_set_handlers(&in_file, &spy, on_file_open_spy, on_file_close_spy, on_file_write_spy, NULL);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_request_remote_file(&fm, &in_file));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_connected(&fm));

  /* Send peer PUBLISH_FILE for Node.in split into 3 fragmented RX command chunks! */
  {
    apx_es_rmf_file_info_t pub;
    uint8_t pub_bytes[128];
    apx_size_t pub_len;
    uint32_t offset = 0u;

    apx_es_rmf_file_info_init(&pub);
    pub.address = 0x100u;
    pub.size = sizeof(in_ram);
    strcpy(pub.name, "Node.in");
    pub_len = apx_es_rmf_encode_publish_file(pub_bytes, sizeof(pub_bytes), &pub);
    CuAssertTrue(tc, pub_len > 20u);

    while (offset < pub_len)
    {
      uint8_t chunk[32];
      uint32_t const take = ((pub_len - offset) > 20u) ? 20u : (pub_len - offset);
      bool const more = (offset + take) < pub_len;
      apx_size_t const hdr_len =
        apx_es_rmf_address_encode(chunk, sizeof(chunk), RMF_CMD_AREA_START_ADDRESS + offset, more);
      memcpy(chunk + hdr_len, pub_bytes + offset, (size_t)take);
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, chunk, hdr_len + take));
      offset += take;
    }
  }

  CuAssertIntEquals(tc, 1, spy.remote_pub_calls);
  CuAssertIntEquals(tc, 1, spy.open_calls);
  CuAssertTrue(tc, in_file.is_open);

  /* File manager sends OPEN_FILE(0x100) */
  CuAssertUIntEquals(tc, 1u, apx_es_file_manager_run(&fm));
  {
    uint32_t addr = 0u;
    uint8_t msg[32];
    uint32_t len = 0u;
    uint32_t open_addr = 0u;
    CuAssertTrue(tc, mock_transport_pop_reassembled(&mock, &addr, msg, sizeof(msg), &len, NULL));
    CuAssertUIntEquals(tc, RMF_CMD_AREA_START_ADDRESS, addr);
    CuAssertUIntEquals(tc, 8u, apx_es_rmf_decode_open_file(msg, msg + len, &open_addr));
    CuAssertUIntEquals(tc, 0x100u, open_addr);
  }

  /* Send fragmented 32-byte write in 3 chunks (10 + 10 + 12) */
  {
    uint32_t const splits[3] = {10u, 10u, 12u};
    uint32_t off = 0u;
    uint32_t k;
    for (k = 0u; k < 3u; k++)
    {
      uint8_t frame[32];
      bool const more = (k < 2u);
      apx_size_t const hdr_len = apx_es_rmf_address_encode(frame, sizeof(frame), 0x100u + off, more);
      memcpy(frame + hdr_len, expected + off, (size_t)splits[k]);
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frame, hdr_len + splits[k]));
      off += splits[k];
    }
  }

  CuAssertIntEquals(tc, 1, spy.write_calls);
  CuAssertUIntEquals(tc, 0u, spy.last_write_offset);
  CuAssertUIntEquals(tc, sizeof(expected), spy.last_write_len);
  CuAssertIntEquals(tc, 0, memcmp(in_ram, expected, sizeof(expected)));
  CuAssertTrue(tc, in_file.has_first_write);

  /* Peer sends NACK -> callback invoked */
  {
    uint8_t nack_payload[64];
    uint8_t frame[80];
    apx_size_t const nack_len = apx_es_rmf_encode_nack(
      nack_payload, sizeof(nack_payload), (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, "Node.apx");
    uint32_t const frame_len = build_cmd_frame(frame, sizeof(frame), nack_payload, nack_len);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frame, frame_len));
    CuAssertIntEquals(tc, 1, spy.nack_calls);
    CuAssertUIntEquals(tc, (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, spy.last_nack_err);
    CuAssertStrEquals(tc, "Node.apx", spy.last_nack_name);
  }

  /* Disconnect resets remote file back to requested_files and invokes close callback */
  apx_es_file_manager_on_disconnected(&fm);
  CuAssertIntEquals(tc, 1, spy.close_calls);
  CuAssertFalse(tc, in_file.is_open);
  CuAssertUIntEquals(tc, 0u, apx_es_file_map_length(&fm.remote_map));
  CuAssertUIntEquals(tc, 1u, fm.num_requested_files);

  /* Reconnect and re-publish at a new address (0x200) -> opens cleanly again */
  mock_transport_reset(&mock);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_connected(&fm));
  {
    apx_es_rmf_file_info_t pub;
    uint8_t pub_bytes[128];
    uint8_t frame[140];
    apx_size_t pub_len;
    uint32_t frame_len;

    apx_es_rmf_file_info_init(&pub);
    pub.address = 0x200u;
    pub.size = sizeof(in_ram);
    strcpy(pub.name, "Node.in");
    pub_len = apx_es_rmf_encode_publish_file(pub_bytes, sizeof(pub_bytes), &pub);
    frame_len = build_cmd_frame(frame, sizeof(frame), pub_bytes, pub_len);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frame, frame_len));
  }
  CuAssertIntEquals(tc, 2, spy.open_calls);
  CuAssertTrue(tc, in_file.is_open);
  CuAssertUIntEquals(tc, 1u, apx_es_file_manager_run(&fm));
  CuAssertIntEquals(tc, 0, spy.cb_while_locked);
  CuAssertIntEquals(tc, 0, spy.lock_depth);
}

static void test_malformed_rx_and_queue_overflow_recovery(CuTest *tc)
{
  uint8_t cmd_q_buf[sizeof(apx_es_cmd_t) * 2u]; /* tiny 2-slot queue */
  uint8_t tx_buf[64];
  uint8_t rx_buf[16]; /* tiny 16-byte RX reassembly buffer */
  uint8_t out_ram[8] = {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
  apx_es_file_t out_file;
  apx_es_file_manager_t fm;
  apx_es_file_manager_config_t cfg;
  mock_transport_t mock;
  fm_spy_t spy;

  memset(&spy, 0, sizeof(spy));
  mock_transport_init(&mock, 64u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_q_buf;
  cfg.cmd_queue_capacity = 2u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = sizeof(tx_buf);
  cfg.rx_buf = rx_buf;
  cfg.rx_buf_size = sizeof(rx_buf);
  cfg.transport = mock_transport_interface(&mock);
  cfg.cb_arg = &spy;
  cfg.on_error = on_error_spy;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_create(&fm, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&out_file, "Small.out", out_ram, sizeof(out_ram)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_attach_local_file(&fm, &out_file));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_connected(&fm));
  CuAssertUIntEquals(tc, 1u, apx_es_file_manager_run(&fm));

  /* Empty / truncated RX frames return error without crashing */
  CuAssertIntEquals(tc, APX_INVALID_MSG_ERROR, apx_es_file_manager_on_message(&fm, tx_buf, 0u));
  {
    uint8_t one_byte[1] = {0x80u}; /* high-addr bit set, truncated */
    CuAssertIntEquals(tc, APX_INVALID_MSG_ERROR, apx_es_file_manager_on_message(&fm, one_byte, 1u));
  }

  /* Fragmented RX exceeding 16-byte rx_buf reports APX_BUFFER_FULL_ERROR and resets cleanly */
  {
    uint8_t frag1[14];
    uint8_t frag2[14];
    apx_size_t const h1 = apx_es_rmf_address_encode(frag1, sizeof(frag1), 0x100u, true);
    apx_size_t const h2 = apx_es_rmf_address_encode(frag2, sizeof(frag2), 0x100u + 10u, false);
    memset(frag1 + h1, 0x11u, 10u);
    memset(frag2 + h2, 0x22u, 10u);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frag1, h1 + 10u));
    CuAssertIntEquals(tc, APX_BUFFER_FULL_ERROR, apx_es_file_manager_on_message(&fm, frag2, h2 + 10u));
    CuAssertFalse(tc, fm.rx_active);
  }

  /* Non-contiguous fragment address reports APX_INVALID_ADDRESS_ERROR and resets cleanly */
  {
    uint8_t frag1[8];
    uint8_t frag2[8];
    apx_size_t const h1 = apx_es_rmf_address_encode(frag1, sizeof(frag1), 0x100u, true);
    apx_size_t const h2 = apx_es_rmf_address_encode(frag2, sizeof(frag2), 0x109u, false); /* gap! */
    memset(frag1 + h1, 0xAAu, 4u);
    memset(frag2 + h2, 0xBBu, 4u);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_on_message(&fm, frag1, h1 + 4u));
    CuAssertIntEquals(tc, APX_INVALID_ADDRESS_ERROR, apx_es_file_manager_on_message(&fm, frag2, h2 + 4u));
    CuAssertFalse(tc, fm.rx_active);
  }

  /* Queue overflow & recovery */
  out_file.is_open = true;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_write_local_file(&fm, &out_file, 0u, 2u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_write_local_file(&fm, &out_file, 2u, 2u));
  CuAssertIntEquals(tc, APX_QUEUE_FULL_ERROR, apx_es_file_manager_write_local_file(&fm, &out_file, 4u, 2u));
  CuAssertIntEquals(tc, APX_QUEUE_FULL_ERROR, apx_es_file_manager_last_error(&fm));

  /* Drain queue, then next write succeeds */
  apx_es_file_manager_clear_error(&fm);
  CuAssertUIntEquals(tc, 2u, apx_es_file_manager_run(&fm));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_manager_write_local_file(&fm, &out_file, 4u, 2u));
  CuAssertUIntEquals(tc, 1u, apx_es_file_manager_run(&fm));
}

CuSuite *testsuite_es_file_manager(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_tx_fragmentation_across_mtus);
  SUITE_ADD_TEST(suite, test_backpressure_and_busy_retry);
  SUITE_ADD_TEST(suite, test_remote_file_fragmented_rx_and_reconnect);
  SUITE_ADD_TEST(suite, test_malformed_rx_and_queue_overflow_recovery);
  return suite;
}
