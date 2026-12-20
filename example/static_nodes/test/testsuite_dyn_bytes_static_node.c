/*****************************************************************************
 * \file      testsuite_dyn_bytes_static_node.c
 * \author    Conny Gustafsson
 * \date      2026-12-20
 * \brief     Unit tests for DynBytes static node (1-, 2-, and 4-byte prefixes)
 *
 * Verifies:
 *   - 1-byte (B[128*]), 2-byte LE (B[4095*]), and 4-byte LE (B[68000*])
 *     length-prefix serialization and deserialization
 *   - 32-bit ROM partition table dispatch (> 64 KiB total port data)
 *   - Write/Read validation (APX_VALUE_LENGTH_ERROR, APX_BUFFER_BOUNDARY_ERROR,
 *     APX_INVALID_ARGUMENT_ERROR, OnReadError_Cbk)
 *   - Byte-for-byte wire parity with dynamic APX VM in both directions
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
#include "CuTest.h"
#include "apx/cfg.h"
#include "apx/client.h"
#include "apx/client_test_connection.h"
#include "apx/node_data.h"
#include "apx/node_instance.h"
#include "dtl_type.h"
#include "pack.h"
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define DYN_BYTES_SMALL_OFFSET 0u
#define DYN_BYTES_SMALL_WIRE_LEN 129u
#define DYN_BYTES_UDS_OFFSET 129u
#define DYN_BYTES_UDS_WIRE_LEN 4097u
#define DYN_BYTES_LARGE_OFFSET 4226u
#define DYN_BYTES_LARGE_WIRE_LEN 68004u
#define DYN_BYTES_TOTAL_WIRE_LEN 72230u

typedef struct dyn_bytes_spy_tag
{
  uint32_t small_calls;
  uint32_t uds_calls;
  uint32_t large_calls;
  uint32_t large_last_len;
  uint32_t read_errors;
  apx_port_id_t last_error_port_id;
  apx_error_t last_error_code;
  uint16_t uds_last_len;
  uint8_t small_last_len;
  uint8_t small_first_byte;
  uint8_t small_last_byte;
  uint8_t uds_first_byte;
  uint8_t uds_last_byte;
  uint8_t large_first_byte;
  uint8_t large_last_byte;
} dyn_bytes_spy_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static dyn_bytes_spy_t m_spy;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void reset_spy(void);
static void test_dyn_bytes_write_and_prefix_encoding(CuTest *tc);
static void test_dyn_bytes_read_and_callback_validation(CuTest *tc);
static void test_dyn_bytes_vm_wire_parity(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// CALLBACK IMPLEMENTATIONS (ApxNode_DynBytes_Cbk.h)
//////////////////////////////////////////////////////////////////////////////
void DynBytes_SmallRqst_Cbk(uint8_t const *data, uint8_t length)
{
  m_spy.small_calls += 1u;
  m_spy.small_last_len = length;
  if (length > 0u)
  {
    m_spy.small_first_byte = data[0];
    m_spy.small_last_byte = data[length - 1u];
  }
}

void DynBytes_UdsRqst_Cbk(uint8_t const *data, uint16_t length)
{
  m_spy.uds_calls += 1u;
  m_spy.uds_last_len = length;
  if (length > 0u)
  {
    m_spy.uds_first_byte = data[0];
    m_spy.uds_last_byte = data[length - 1u];
  }
}

void DynBytes_LargeRqst_Cbk(uint8_t const *data, uint32_t length)
{
  m_spy.large_calls += 1u;
  m_spy.large_last_len = length;
  if (length > 0u)
  {
    m_spy.large_first_byte = data[0];
    m_spy.large_last_byte = data[length - 1u];
  }
}

void DynBytes_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  (void)port_id;
  (void)count;
}

void DynBytes_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  (void)port_id;
  (void)count;
}

void DynBytes_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  m_spy.read_errors += 1u;
  m_spy.last_error_port_id = port_id;
  m_spy.last_error_code = error;
}

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_dyn_bytes_static_node(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_dyn_bytes_write_and_prefix_encoding);
  SUITE_ADD_TEST(suite, test_dyn_bytes_read_and_callback_validation);
  SUITE_ADD_TEST(suite, test_dyn_bytes_vm_wire_parity);
  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void reset_spy(void) { memset(&m_spy, 0, sizeof(m_spy)); }

static void test_dyn_bytes_write_and_prefix_encoding(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_DynBytes();

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_DynBytes(client));

  uint8_t const sample[4] = {0x11u, 0x22u, 0x33u, 0x44u};

  // Validation errors
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_DynBytes_SmallRsp(NULL, 1u));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_DynBytes_UdsRsp(NULL, 1u));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_DynBytes_LargeRsp(NULL, 1u));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_DynBytes_SmallRsp(sample, 129u));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_DynBytes_UdsRsp(sample, 4096u));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_DynBytes_LargeRsp(sample, 68001u));

  // Empty writes with NULL data pointer are valid
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_SmallRsp(NULL, 0u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_UdsRsp(NULL, 0u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_LargeRsp(NULL, 0u));

  // Write non-trivial payloads crossing 1-byte, 2-byte (>255), and 4-byte (>65535) thresholds
  uint8_t small_in[128];
  for (size_t i = 0u; i < sizeof(small_in); ++i)
  {
    small_in[i] = (uint8_t)(i + 1u);
  }
  uint8_t *uds_in = (uint8_t *)malloc(1024u);
  CuAssertPtrNotNull(tc, uds_in);
  for (size_t i = 0u; i < 1024u; ++i)
  {
    uds_in[i] = (uint8_t)(i & 0xFFu);
  }
  uds_in[0] = 0x62u; // Positive UDS ReadDataByIdentifier response SID
  uds_in[1023] = 0xEEu;

  uint32_t const large_len = 66000u; // > 65535 (0x000101D0 -> LE: D0 01 01 00)
  uint8_t *large_in = (uint8_t *)malloc(large_len);
  CuAssertPtrNotNull(tc, large_in);
  memset(large_in, 0x5Au, large_len);
  large_in[0] = 0xA1u;
  large_in[large_len - 1u] = 0xB2u;

  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_SmallRsp(small_in, 128u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_UdsRsp(uds_in, 1024u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_LargeRsp(large_in, large_len));

  apx_node_instance_t *node = ApxNode_GetNodeInstance_DynBytes();
  uint8_t *wire = apx_node_data_take_provide_port_data_snapshot(apx_node_instance_get_node_data(node));
  CuAssertPtrNotNull(tc, wire);

  // Verify 1-byte length prefix at offset 0: 0x80 (128)
  CuAssertUIntEquals(tc, 128u, wire[DYN_BYTES_SMALL_OFFSET]);
  CuAssertUIntEquals(tc, 1u, wire[DYN_BYTES_SMALL_OFFSET + 1u]);
  CuAssertUIntEquals(tc, 128u, wire[DYN_BYTES_SMALL_OFFSET + 128u]);

  // Verify 2-byte LE length prefix at offset 129: 1024 = 0x0400 -> [0x00, 0x04]
  CuAssertUIntEquals(tc, 0x00u, wire[DYN_BYTES_UDS_OFFSET]);
  CuAssertUIntEquals(tc, 0x04u, wire[DYN_BYTES_UDS_OFFSET + 1u]);
  CuAssertUIntEquals(tc, 0x62u, wire[DYN_BYTES_UDS_OFFSET + 2u]);
  CuAssertUIntEquals(tc, 0xEEu, wire[DYN_BYTES_UDS_OFFSET + 2u + 1023u]);

  // Verify 4-byte LE length prefix at offset 4226: 66000 = 0x000101D0 -> [0xD0, 0x01, 0x01, 0x00]
  CuAssertUIntEquals(tc, 0xD0u, wire[DYN_BYTES_LARGE_OFFSET]);
  CuAssertUIntEquals(tc, 0x01u, wire[DYN_BYTES_LARGE_OFFSET + 1u]);
  CuAssertUIntEquals(tc, 0x01u, wire[DYN_BYTES_LARGE_OFFSET + 2u]);
  CuAssertUIntEquals(tc, 0x00u, wire[DYN_BYTES_LARGE_OFFSET + 3u]);
  CuAssertUIntEquals(tc, 0xA1u, wire[DYN_BYTES_LARGE_OFFSET + 4u]);
  CuAssertUIntEquals(tc, 0xB2u, wire[DYN_BYTES_LARGE_OFFSET + 4u + large_len - 1u]);

  free(wire);
  free(large_in);
  free(uds_in);
  ApxNode_Detach_DynBytes();
  apx_client_delete(client);
}

static void test_dyn_bytes_read_and_callback_validation(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_DynBytes();

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_DynBytes(client));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);

  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_publish_remote_file(conn, in_addr, "DynBytes.in", DYN_BYTES_TOTAL_WIRE_LEN));
  apx_client_test_connection_run(conn);

  // 1. Overlong SmallRqst wire prefix (129 > 128) -> OnReadError_Cbk
  uint8_t bad_small[DYN_BYTES_SMALL_WIRE_LEN];
  memset(bad_small, 0, sizeof(bad_small));
  cutil_pack_u8(&bad_small[0], 129u);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(conn, in_addr + DYN_BYTES_SMALL_OFFSET, bad_small, sizeof(bad_small)));
  CuAssertUIntEquals(tc, 0u, m_spy.small_calls);
  CuAssertUIntEquals(tc, 1u, m_spy.read_errors);
  CuAssertUIntEquals(tc, APX_DYNBYTES_REQUIRE_PORT_SMALLRQST, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);

  // 2. Overlong UdsRqst wire prefix (4096 > 4095) -> OnReadError_Cbk
  uint8_t *bad_uds = (uint8_t *)calloc(1u, DYN_BYTES_UDS_WIRE_LEN);
  CuAssertPtrNotNull(tc, bad_uds);
  cutil_pack_u16_le(&bad_uds[0], 4096u);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(
      conn, in_addr + DYN_BYTES_UDS_OFFSET, bad_uds, DYN_BYTES_UDS_WIRE_LEN));
  CuAssertUIntEquals(tc, 0u, m_spy.uds_calls);
  CuAssertUIntEquals(tc, 2u, m_spy.read_errors);
  CuAssertUIntEquals(tc, APX_DYNBYTES_REQUIRE_PORT_UDSRQST, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);

  // 3. Valid UdsRqst (length 500) -> callback fires, Read rejects undersized buffer, succeeds on >= 500
  cutil_pack_u16_le(&bad_uds[0], 500u);
  bad_uds[2] = 0x22u;
  bad_uds[2u + 499u] = 0x99u;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(
      conn, in_addr + DYN_BYTES_UDS_OFFSET, bad_uds, DYN_BYTES_UDS_WIRE_LEN));
  CuAssertUIntEquals(tc, 1u, m_spy.uds_calls);
  CuAssertUIntEquals(tc, 500u, m_spy.uds_last_len);
  CuAssertUIntEquals(tc, 0x22u, m_spy.uds_first_byte);
  CuAssertUIntEquals(tc, 0x99u, m_spy.uds_last_byte);

  uint8_t small_dest[64];
  uint16_t actual_uds_len = 0u;
  CuAssertIntEquals(tc, APX_BUFFER_BOUNDARY_ERROR,
    ApxNode_Read_DynBytes_UdsRqst(small_dest, (uint16_t)sizeof(small_dest), &actual_uds_len));
  uint8_t *uds_dest = (uint8_t *)malloc(500u);
  CuAssertPtrNotNull(tc, uds_dest);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_DynBytes_UdsRqst(uds_dest, 500u, &actual_uds_len));
  CuAssertUIntEquals(tc, 500u, actual_uds_len);
  CuAssertUIntEquals(tc, 0x22u, uds_dest[0]);
  CuAssertUIntEquals(tc, 0x99u, uds_dest[499]);

  // 4. Overlong LargeRqst wire prefix (68001 > 68000) -> OnReadError_Cbk via 32-bit partition table
  uint8_t *large_buf = (uint8_t *)calloc(1u, DYN_BYTES_LARGE_WIRE_LEN);
  CuAssertPtrNotNull(tc, large_buf);
  cutil_pack_u32_le(&large_buf[0], 68001u);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(
      conn, in_addr + DYN_BYTES_LARGE_OFFSET, large_buf, DYN_BYTES_LARGE_WIRE_LEN));
  CuAssertUIntEquals(tc, 0u, m_spy.large_calls);
  CuAssertUIntEquals(tc, 3u, m_spy.read_errors);
  CuAssertUIntEquals(tc, APX_DYNBYTES_REQUIRE_PORT_LARGERQST, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);

  free(large_buf);
  free(uds_dest);
  free(bad_uds);
  ApxNode_Detach_DynBytes();
  apx_client_delete(client);
}

static void test_dyn_bytes_vm_wire_parity(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_DynBytes();

  apx_client_t *static_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_DynBytes(static_client));
  apx_node_instance_t *static_node = ApxNode_GetNodeInstance_DynBytes();
  apx_client_test_connection_t *static_conn = apx_client_test_connection_new();
  apx_client_attach_connection(static_client, &static_conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(static_conn);
  apx_client_test_connection_run(static_conn);
  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_publish_remote_file(static_conn, in_addr, "DynBytes.in", DYN_BYTES_TOTAL_WIRE_LEN));
  apx_client_test_connection_run(static_conn);

  // Build dynamic mirror node from the exact same definition text
  char const *def_text = (char const *)apx_node_instance_get_definition_data(static_node);
  apx_client_t *dyn_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(dyn_client, def_text));
  apx_client_test_connection_t *dyn_conn = apx_client_test_connection_new();
  apx_client_attach_connection(dyn_client, &dyn_conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(dyn_conn);
  apx_client_test_connection_run(dyn_conn);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_publish_remote_file(dyn_conn, in_addr, "DynBytes.in", DYN_BYTES_TOTAL_WIRE_LEN));
  apx_client_test_connection_run(dyn_conn);

  // 1. Static writes SmallRsp (10 B), UdsRsp (300 B), LargeRsp (66000 B) -> Dynamic VM unpacks all 3
  uint8_t small_payload[10] = {0x01u, 0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u, 0x08u, 0x09u, 0x0Au};
  uint8_t *uds_payload = (uint8_t *)malloc(300u);
  uint8_t *large_payload = (uint8_t *)malloc(66000u);
  CuAssertPtrNotNull(tc, uds_payload);
  CuAssertPtrNotNull(tc, large_payload);
  memset(uds_payload, 0x3Cu, 300u);
  uds_payload[0] = 0x22u;
  uds_payload[299] = 0xF1u;
  memset(large_payload, 0x7Eu, 66000u);
  large_payload[0] = 0xDEu;
  large_payload[65999] = 0xADu;

  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_SmallRsp(small_payload, 10u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_UdsRsp(uds_payload, 300u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_DynBytes_LargeRsp(large_payload, 66000u));

  uint8_t *static_wire = apx_node_data_take_provide_port_data_snapshot(apx_node_instance_get_node_data(static_node));
  CuAssertPtrNotNull(tc, static_wire);

  // Feed static .out bytes into dynamic .in (identical layout: Small, Uds, Large)
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(dyn_conn, in_addr, static_wire, DYN_BYTES_TOTAL_WIRE_LEN));

  dtl_dv_t *dv = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "SmallRqst"), &dv));
  CuAssertUIntEquals(tc, 10u, adt_bytearray_length(dtl_sv_get_bytearray((dtl_sv_t *)dv)));
  CuAssertTrue(tc, memcmp(adt_bytearray_const_data(dtl_sv_get_bytearray((dtl_sv_t *)dv)), small_payload, 10u) == 0);
  dtl_dv_dec_ref(dv);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "UdsRqst"), &dv));
  CuAssertUIntEquals(tc, 300u, adt_bytearray_length(dtl_sv_get_bytearray((dtl_sv_t *)dv)));
  CuAssertTrue(tc, memcmp(adt_bytearray_const_data(dtl_sv_get_bytearray((dtl_sv_t *)dv)), uds_payload, 300u) == 0);
  dtl_dv_dec_ref(dv);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "LargeRqst"), &dv));
  CuAssertUIntEquals(tc, 66000u, adt_bytearray_length(dtl_sv_get_bytearray((dtl_sv_t *)dv)));
  CuAssertTrue(tc, memcmp(adt_bytearray_const_data(dtl_sv_get_bytearray((dtl_sv_t *)dv)), large_payload, 66000u) == 0);
  dtl_dv_dec_ref(dv);

  // 2. Reverse direction: Dynamic VM packs SmallRsp, UdsRsp, LargeRsp -> Static unpacks in ONE batched write!
  dtl_sv_t *sv_small = dtl_sv_make_bytearray_raw(small_payload, 10u);
  dtl_sv_t *sv_uds = dtl_sv_make_bytearray_raw(uds_payload, 300u);
  dtl_sv_t *sv_large = dtl_sv_make_bytearray_raw(large_payload, 66000u);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "SmallRsp"), (dtl_dv_t *)sv_small));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "UdsRsp"), (dtl_dv_t *)sv_uds));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(
      dyn_client, apx_client_get_port_instance_by_name(dyn_client, "DynBytes", "LargeRsp"), (dtl_dv_t *)sv_large));
  dtl_sv_delete(sv_small);
  dtl_sv_delete(sv_uds);
  dtl_sv_delete(sv_large);

  uint8_t *dyn_wire = apx_node_data_take_provide_port_data_snapshot(
    apx_node_instance_get_node_data(apx_client_get_last_attached_node(dyn_client)));
  CuAssertPtrNotNull(tc, dyn_wire);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(static_conn, in_addr, dyn_wire, DYN_BYTES_TOTAL_WIRE_LEN));
  CuAssertUIntEquals(tc, 0u, m_spy.read_errors);
  CuAssertUIntEquals(tc, 1u, m_spy.small_calls);
  CuAssertUIntEquals(tc, 10u, m_spy.small_last_len);
  CuAssertUIntEquals(tc, 0x01u, m_spy.small_first_byte);
  CuAssertUIntEquals(tc, 0x0Au, m_spy.small_last_byte);
  CuAssertUIntEquals(tc, 1u, m_spy.uds_calls);
  CuAssertUIntEquals(tc, 300u, m_spy.uds_last_len);
  CuAssertUIntEquals(tc, 0x22u, m_spy.uds_first_byte);
  CuAssertUIntEquals(tc, 0xF1u, m_spy.uds_last_byte);
  CuAssertUIntEquals(tc, 1u, m_spy.large_calls);
  CuAssertUIntEquals(tc, 66000u, m_spy.large_last_len);
  CuAssertUIntEquals(tc, 0xDEu, m_spy.large_first_byte);
  CuAssertUIntEquals(tc, 0xADu, m_spy.large_last_byte);

  free(dyn_wire);
  free(static_wire);
  free(large_payload);
  free(uds_payload);
  apx_client_delete(dyn_client);
  ApxNode_Detach_DynBytes();
  apx_client_delete(static_client);
}
