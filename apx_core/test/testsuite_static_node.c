/*****************************************************************************
 * \file      testsuite_static_node.c
 * \author    Conny Gustafsson
 * \date      2026-12-18
 * \brief     Unit tests for hosted static APX nodes
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/cfg.h"
#include "apx/client.h"
#include "apx/client_test_connection.h"
#include "apx/compress.h"
#include "apx/crypto.h"
#include "apx/file_manager.h"
#include "apx/node_manager.h"
#include "apx/numheader.h"
#include "apx/remotefile.h"
#include "apx/static_node.h"
#include "dtl_sv.h"
#include "osmacro.h"
#include "pack.h"
#include "testsocket.h"
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
static char const *const m_static_node_def = "APX/1.3\n"
                                             "N\"StaticNode\"\n"
                                             "P\"OutU8\"C:=3\n"
                                             "P\"OutU16\"S:=0x1234\n"
                                             "R\"InU16\"S:=0\n"
                                             "R\"InPolled\"C:=0xFF\n"
                                             "R\"InU32\"L:=0\n";

static char const *const m_dynamic_node_def = "APX/1.3\n"
                                              "N\"DynamicPeer\"\n"
                                              "P\"DynOut\"C:=9\n"
                                              "R\"DynIn\"S:=0\n";

static uint8_t const m_static_provide_init[3] = {0x03u, 0x34u, 0x12u};
static uint8_t const m_static_require_init[7] = {0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u};
static uint16_t const m_static_require_offsets_u16[4] = {0u, 2u, 3u, 7u};

typedef struct static_node_test_spy_tag
{
  uint32_t raw_write_calls;
  uint32_t last_raw_offset;
  apx_size_t last_raw_size;
  uint32_t port0_calls;
  uint16_t last_port0_u16;
  uint32_t port2_calls;
  uint32_t last_port2_u32;
  uint32_t cout_calls;
  apx_port_id_t last_cout_first;
  apx_size_t last_cout_count;
  uint32_t cin_calls;
  apx_port_id_t last_cin_first;
  apx_size_t last_cin_count;
  uint32_t dyn_port_calls;
  uint16_t last_dyn_u16;
} static_node_test_spy_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void init_valid_static_desc(apx_static_node_desc_t *desc);
static void on_raw_require_written(void *arg, uint32_t offset, uint8_t const *data, apx_size_t size);
static void on_require_port0_dispatch(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port2_dispatch(void *arg, uint8_t const *data, apx_size_t size);
static void on_provide_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_require_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_dynamic_require_write(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);

static void test_static_partition_binary_search(CuTest *tc);
static void test_static_node_desc_validation(CuTest *tc);
static void test_static_only_client_keeps_dynamic_pipeline_lazy(CuTest *tc);
static void test_static_node_full_lifecycle_dispatch_and_counts(CuTest *tc);
static void test_static_node_precompressed_and_presigned_without_raw_text(CuTest *tc);
static void test_static_node_compressed_rejected_on_rmfp_1_0(CuTest *tc);
static void test_mixed_static_and_dynamic_nodes_on_single_client(CuTest *tc);
static void test_static_node_concurrent_rw_and_disconnect(CuTest *tc);

static apx_static_require_port_dispatch_func_t *const m_static_dispatch_table[3] = {
  on_require_port0_dispatch,
  NULL, // Port 1 ("InPolled") has no callback
  on_require_port2_dispatch,
};

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_static_node(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_static_partition_binary_search);
  SUITE_ADD_TEST(suite, test_static_node_desc_validation);
  SUITE_ADD_TEST(suite, test_static_only_client_keeps_dynamic_pipeline_lazy);
  SUITE_ADD_TEST(suite, test_static_node_full_lifecycle_dispatch_and_counts);
  SUITE_ADD_TEST(suite, test_static_node_precompressed_and_presigned_without_raw_text);
  SUITE_ADD_TEST(suite, test_static_node_compressed_rejected_on_rmfp_1_0);
  SUITE_ADD_TEST(suite, test_mixed_static_and_dynamic_nodes_on_single_client);
  SUITE_ADD_TEST(suite, test_static_node_concurrent_rw_and_disconnect);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void init_valid_static_desc(apx_static_node_desc_t *desc)
{
  memset(desc, 0, sizeof(*desc));
  desc->name = "StaticNode";
  desc->major_version = 1;
  desc->minor_version = 3;
  desc->definition_data = (uint8_t const *)m_static_node_def;
  desc->definition_size = (apx_size_t)strlen(m_static_node_def);
  desc->num_provide_ports = 2u;
  desc->provide_init_data = &m_static_provide_init[0];
  desc->provide_data_size = sizeof(m_static_provide_init);
  desc->num_require_ports = 3u;
  desc->require_init_data = &m_static_require_init[0];
  desc->require_data_size = sizeof(m_static_require_init);
  desc->require_port_offsets_u16 = &m_static_require_offsets_u16[0];
}

static void on_raw_require_written(void *arg, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  (void)data;
  if (spy != NULL)
  {
    spy->raw_write_calls++;
    spy->last_raw_offset = offset;
    spy->last_raw_size = size;
  }
}

static void on_require_port0_dispatch(void *arg, uint8_t const *data, apx_size_t size)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  if ((spy != NULL) && (data != NULL) && (size == UINT16_SIZE))
  {
    spy->port0_calls++;
    spy->last_port0_u16 = (uint16_t)unpackLE(data, UINT16_SIZE);
  }
}

static void on_require_port2_dispatch(void *arg, uint8_t const *data, apx_size_t size)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  if ((spy != NULL) && (data != NULL) && (size == UINT32_SIZE))
  {
    spy->port2_calls++;
    spy->last_port2_u32 = unpackLE(data, UINT32_SIZE);
  }
}

static void on_provide_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  if (spy != NULL)
  {
    spy->cout_calls++;
    spy->last_cout_first = first_port_id;
    spy->last_cout_count = num_ports;
  }
}

static void on_require_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  if (spy != NULL)
  {
    spy->cin_calls++;
    spy->last_cin_first = first_port_id;
    spy->last_cin_count = num_ports;
  }
}

static void on_dynamic_require_write(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size)
{
  static_node_test_spy_t *spy = (static_node_test_spy_t *)arg;
  (void)port_instance;
  if ((spy != NULL) && (data != NULL) && (size == UINT16_SIZE))
  {
    spy->dyn_port_calls++;
    spy->last_dyn_u16 = (uint16_t)unpackLE(data, UINT16_SIZE);
  }
}

static void test_static_partition_binary_search(CuTest *tc)
{
  uint16_t const offsets16[5] = {0u, 2u, 3u, 7u, 15u};
  uint32_t const offsets32[4] = {0u, 70000u, 70004u, 140000u};

  CuAssertIntEquals(tc, -1, apx_static_partition_find_u16(NULL, 4u, 0u));
  CuAssertIntEquals(tc, -1, apx_static_partition_find_u16(offsets16, 0u, 0u));
  CuAssertIntEquals(tc, 0, apx_static_partition_find_u16(offsets16, 4u, 0u));
  CuAssertIntEquals(tc, 0, apx_static_partition_find_u16(offsets16, 4u, 1u));
  CuAssertIntEquals(tc, 1, apx_static_partition_find_u16(offsets16, 4u, 2u));
  CuAssertIntEquals(tc, 2, apx_static_partition_find_u16(offsets16, 4u, 3u));
  CuAssertIntEquals(tc, 2, apx_static_partition_find_u16(offsets16, 4u, 6u));
  CuAssertIntEquals(tc, 3, apx_static_partition_find_u16(offsets16, 4u, 7u));
  CuAssertIntEquals(tc, 3, apx_static_partition_find_u16(offsets16, 4u, 14u));
  CuAssertIntEquals(tc, -1, apx_static_partition_find_u16(offsets16, 4u, 15u));

  CuAssertIntEquals(tc, -1, apx_static_partition_find_u32(NULL, 3u, 0u));
  CuAssertIntEquals(tc, 0, apx_static_partition_find_u32(offsets32, 3u, 69999u));
  CuAssertIntEquals(tc, 1, apx_static_partition_find_u32(offsets32, 3u, 70000u));
  CuAssertIntEquals(tc, 2, apx_static_partition_find_u32(offsets32, 3u, 139999u));
  CuAssertIntEquals(tc, -1, apx_static_partition_find_u32(offsets32, 3u, 140000u));
}

static void test_static_node_desc_validation(CuTest *tc)
{
  apx_static_node_desc_t desc;
  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.require_port_dispatch = &m_static_dispatch_table[0];

  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(NULL, NULL));

  init_valid_static_desc(&desc);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_validate_desc(&desc, &handlers));

  desc.name = NULL;
  CuAssertIntEquals(tc, APX_NAME_MISSING_ERROR, apx_static_node_validate_desc(&desc, NULL));

  desc.name = "Bad/Name";
  CuAssertIntEquals(tc, APX_INVALID_NAME_ERROR, apx_static_node_validate_desc(&desc, NULL));

  char long_name[RMF_MAX_FILE_NAME_SIZE + 2];
  memset(long_name, 'A', sizeof(long_name) - 1u);
  long_name[sizeof(long_name) - 1u] = '\0';
  desc.name = long_name;
  CuAssertIntEquals(tc, APX_NAME_TOO_LONG_ERROR, apx_static_node_validate_desc(&desc, NULL));

  init_valid_static_desc(&desc);
  desc.major_version = 2;
  CuAssertIntEquals(tc, APX_VERSION_ERROR, apx_static_node_validate_desc(&desc, NULL));

  init_valid_static_desc(&desc);
  desc.definition_data = NULL;
  desc.definition_size = 0u;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(&desc, NULL));

  // Pre-compressed without raw text requires both uncompressed_definition_size and has_definition_sha256
  static uint8_t const dummy_comp[] = {0x78u, 0x9Cu, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u};
  desc.compressed_definition_data = dummy_comp;
  desc.compressed_definition_size = sizeof(dummy_comp);
  desc.uncompressed_definition_size = 16u;
  desc.has_definition_sha256 = false;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(&desc, NULL));
  desc.has_definition_sha256 = true;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_validate_desc(&desc, NULL));

  // Port count vs data size mismatch
  init_valid_static_desc(&desc);
  desc.num_provide_ports = 0u;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(&desc, NULL));

  // Non-monotonic partition offsets rejected
  init_valid_static_desc(&desc);
  uint16_t const bad_offsets[4] = {0u, 3u, 3u, 7u};
  desc.require_port_offsets_u16 = bad_offsets;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(&desc, &handlers));

  // Dispatch table without partition offsets rejected
  init_valid_static_desc(&desc);
  desc.require_port_offsets_u16 = NULL;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_static_node_validate_desc(&desc, &handlers));
}

static void test_static_only_client_keeps_dynamic_pipeline_lazy(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertFalse(tc, apx_node_manager_has_dynamic_pipeline(apx_client_get_node_manager(client)));
  CuAssertPtrEquals(tc, NULL, client->vm);

  // Error/warning getters stay safe before any parser exists
  CuAssertIntEquals(tc, 0, apx_client_get_error_line(client));
  CuAssertIntEquals(tc, 0, apx_client_get_error_column(client));
  CuAssertIntEquals(tc, 0, apx_client_num_warnings(client));
  CuAssertTrue(tc, apx_client_get_warning(client, 0) == NULL);
  CuAssertPtrEquals(tc, NULL, apx_client_format_parse_error(client, "none.apx"));

  apx_static_node_desc_t desc;
  init_valid_static_desc(&desc);
  apx_node_instance_t *node = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, NULL, &node));
  CuAssertPtrNotNull(tc, node);
  CuAssertTrue(tc, apx_node_instance_is_static(node));
  CuAssertPtrEquals(tc, node, apx_client_get_last_attached_node(client));
  CuAssertIntEquals(tc, 1, apx_client_get_num_attached_nodes(client));

  // Definition pointer points directly to ROM array (zero heap copy)
  CuAssertTrue(tc, (uint8_t const *)m_static_node_def == apx_node_instance_get_definition_data(node));
  CuAssertPtrEquals(tc, node, apx_node_data_get_parent(apx_node_instance_get_node_data(node)));

  // Dynamic pipeline and VM remain unallocated
  CuAssertFalse(tc, apx_node_manager_has_dynamic_pipeline(apx_client_get_node_manager(client)));
  CuAssertPtrEquals(tc, NULL, client->vm);

  // Duplicate node name rejected
  apx_node_instance_t *dup = NULL;
  CuAssertIntEquals(tc, APX_NODE_ALREADY_EXISTS_ERROR, apx_client_attach_static_node(client, &desc, NULL, &dup));
  CuAssertPtrEquals(tc, NULL, dup);
  CuAssertIntEquals(tc, 1, apx_client_get_num_attached_nodes(client));

  apx_client_delete(client);
}

static void test_static_node_full_lifecycle_dispatch_and_counts(CuTest *tc)
{
  static_node_test_spy_t spy;
  memset(&spy, 0, sizeof(spy));

  apx_static_node_desc_t desc;
  init_valid_static_desc(&desc);

  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.arg = &spy;
  handlers.require_port_dispatch = &m_static_dispatch_table[0];
  handlers.on_require_data_written = on_raw_require_written;
  handlers.on_provide_port_count_written = on_provide_count_written;
  handlers.on_require_port_count_written = on_require_count_written;

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  apx_node_instance_t *node = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, &handlers, &node));
  CuAssertPtrNotNull(tc, node);
  CuAssertFalse(tc, apx_static_node_is_connected(node));

  // Verify initial require data and pre-connect provide write
  uint8_t read_buf[7] = {0};
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_read_require_data(node, 0u, read_buf, sizeof(read_buf)));
  CuAssertUIntEquals(tc, 0xFFu, read_buf[2]);
  uint8_t const pre_out_u8 = 0x07u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_write_provide_data(node, 0u, &pre_out_u8, 1u));

  // Attach test connection and accept greeting
  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  CuAssertFalse(tc, apx_static_node_is_connected(node));
  apx_client_test_connection_clear_log(conn);

  // Server opens StaticNode.apx and StaticNode.out
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "StaticNode.apx"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "StaticNode.out"));
  apx_client_test_connection_run(conn);
  CuAssertFalse(tc, apx_static_node_is_connected(node));
  apx_client_test_connection_clear_log(conn);

  // Server publishes .cout, .cin, and .in
  uint32_t const cout_addr = APX_PORT_COUNT_ADDRESS_START;
  uint32_t const cin_addr = APX_PORT_COUNT_ADDRESS_START + 0x400u;
  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cout_addr, "StaticNode.cout", 4u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cin_addr, "StaticNode.cin", 6u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, in_addr, "StaticNode.in", 7u));
  apx_client_test_connection_run(conn);
  apx_client_test_connection_clear_log(conn);

  // Write initial .in data first: still NOT connected until .cout and .cin initial snapshots arrive!
  uint8_t const initial_in[7] = {0x34u, 0x12u, 0x42u, 0x78u, 0x56u, 0x34u, 0x12u};
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr, initial_in, sizeof(initial_in)));
  CuAssertFalse(tc, apx_static_node_is_connected(node));

  // Verify batched multi-port .in write dispatched port 0 and port 2 (skipping NULL port 1 cleanly!)
  CuAssertUIntEquals(tc, 1u, spy.raw_write_calls);
  CuAssertUIntEquals(tc, 1u, spy.port0_calls);
  CuAssertUIntEquals(tc, 0x1234u, spy.last_port0_u16);
  CuAssertUIntEquals(tc, 1u, spy.port2_calls);
  CuAssertUIntEquals(tc, 0x12345678u, spy.last_port2_u32);
  uint8_t polled_u8 = 0u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_read_require_data(node, 2u, &polled_u8, 1u));
  CuAssertUIntEquals(tc, 0x42u, polled_u8);

  // Write initial .cout and .cin snapshots -> node transitions to connected!
  uint8_t const initial_cout[4] = {0x01u, 0x00u, 0x02u, 0x00u};
  uint8_t const initial_cin[6] = {0x01u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u};
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(conn, cout_addr, initial_cout, sizeof(initial_cout)));
  CuAssertFalse(tc, apx_static_node_is_connected(node));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cin_addr, initial_cin, sizeof(initial_cin)));
  CuAssertTrue(tc, apx_static_node_is_connected(node));

  CuAssertUIntEquals(tc, 1u, spy.cout_calls);
  CuAssertUIntEquals(tc, 0u, spy.last_cout_first);
  CuAssertUIntEquals(tc, 2u, spy.last_cout_count);
  CuAssertUIntEquals(tc, 1u, spy.cin_calls);
  CuAssertUIntEquals(tc, 0u, spy.last_cin_first);
  CuAssertUIntEquals(tc, 3u, spy.last_cin_count);
  CuAssertUIntEquals(tc, 1u, apx_static_node_get_provide_port_connection_count(node, 0u));
  CuAssertUIntEquals(tc, 2u, apx_static_node_get_provide_port_connection_count(node, 1u));
  CuAssertUIntEquals(tc, 1u, apx_static_node_get_require_port_connection_count(node, 0u));
  CuAssertUIntEquals(tc, 0u, apx_static_node_get_require_port_connection_count(node, 1u));
  CuAssertUIntEquals(tc, 3u, apx_static_node_get_require_port_connection_count(node, 2u));

  // Partial sub-port write into byte 6 (MSB of 4-byte port 2 at [3..7)) delivers full merged 4-byte slice!
  uint8_t const msb_patch = 0x9Au;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 6u, &msb_patch, 1u));
  CuAssertUIntEquals(tc, 2u, spy.port2_calls);
  CuAssertUIntEquals(tc, 0x9A345678u, spy.last_port2_u32);

  // Live provide-port write transmits on the open .out file
  apx_client_test_connection_clear_log(conn);
  uint8_t live_u16[2];
  packLE(live_u16, 0xBEEFu, UINT16_SIZE);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_write_provide_data(node, 1u, live_u16, sizeof(live_u16)));
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, 1, apx_client_test_connection_log_length(conn));

  // Disconnect resets connected state and clears port connection counts
  apx_client_disconnect(client);
  CuAssertFalse(tc, apx_static_node_is_connected(node));
  CuAssertUIntEquals(tc, 0u, apx_static_node_get_provide_port_connection_count(node, 0u));
  CuAssertUIntEquals(tc, 0u, apx_static_node_get_require_port_connection_count(node, 2u));

  apx_client_delete(client);
}

static void test_static_node_precompressed_and_presigned_without_raw_text(CuTest *tc)
{
  size_t const logical_size = strlen(m_static_node_def);
  size_t comp_size = apx_compress_bound(logical_size);
  uint8_t *comp_buf = (uint8_t *)malloc(comp_size);
  CuAssertPtrNotNull(tc, comp_buf);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_compress_level(comp_buf, &comp_size, (uint8_t const *)m_static_node_def, logical_size, -1));

  uint8_t sha256[RMF_SHA256_SIZE];
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_crypto_sha256((uint8_t const *)m_static_node_def, logical_size, sha256));

  uint8_t signature[RMF_SIGNATURE_SIZE_ECDSA_P256];
  memset(signature, 0xA5, sizeof(signature));

  apx_static_node_desc_t desc;
  memset(&desc, 0, sizeof(desc));
  desc.name = "StaticNode";
  desc.major_version = 1;
  desc.minor_version = 3;
  desc.definition_data = NULL; // No uncompressed text embedded in ROM!
  desc.definition_size = 0u;
  desc.compressed_definition_data = comp_buf;
  desc.compressed_definition_size = (apx_size_t)comp_size;
  desc.uncompressed_definition_size = (apx_size_t)logical_size;
  desc.has_definition_sha256 = true;
  memcpy(desc.definition_sha256, sha256, sizeof(sha256));
  desc.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
  memcpy(desc.signature_data, signature, sizeof(signature));
  desc.num_provide_ports = 2u;
  desc.provide_init_data = &m_static_provide_init[0];
  desc.provide_data_size = sizeof(m_static_provide_init);

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  apx_node_instance_t *node = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, NULL, &node));
  CuAssertPtrNotNull(tc, node);
  CuAssertTrue(tc, apx_node_instance_has_compressed_definition(node));
  CuAssertUIntEquals(tc, (apx_size_t)logical_size, apx_node_instance_get_definition_size(node));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);

  apx_file_manager_t *fm = apx_client_get_file_manager(client);
  CuAssertPtrNotNull(tc, fm);
  apx_file_t *def_file = apx_file_manager_find_local_file_by_name(fm, "StaticNode.apx");
  CuAssertPtrNotNull(tc, def_file);
  CuAssertTrue(tc, apx_file_is_compressed(def_file));
  CuAssertTrue(tc, apx_file_is_signed(def_file));
  CuAssertUIntEquals(tc, (uint32_t)comp_size, apx_file_get_size(def_file));
  CuAssertUIntEquals(tc, (uint32_t)logical_size, apx_file_get_uncompressed_size(def_file));
  CuAssertTrue(tc, memcmp(sha256, apx_file_get_digest_data(def_file), sizeof(sha256)) == 0);
  CuAssertTrue(tc, memcmp(signature, apx_file_get_signature_data(def_file), sizeof(signature)) == 0);

  // Opening StaticNode.apx transmits the pre-compressed ROM bytes
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  apx_client_test_connection_clear_log(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "StaticNode.apx"));
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, 1, apx_client_test_connection_log_length(conn));
  adt_bytearray_t *pkt = apx_client_test_connection_get_log_packet(conn, 0);
  CuAssertPtrNotNull(tc, pkt);
  uint8_t const *raw = adt_bytearray_const_data(pkt);
  int const raw_len = (int)adt_bytearray_length(pkt);
  uint32_t msg_len = 0u;
  uint8_t const *msg = numheader_decode32(raw, raw + raw_len, &msg_len);
  CuAssertPtrNotNull(tc, msg);
  uint32_t write_addr = 0u;
  bool more_bit = false;
  uint8_t const *payload = msg + rmf_address_decode(msg, msg + msg_len, &write_addr, &more_bit);
  CuAssertFalse(tc, more_bit);
  CuAssertUIntEquals(tc, apx_file_get_address_without_flags(def_file), write_addr);
  CuAssertUIntEquals(tc, (unsigned int)comp_size, (unsigned int)((msg + msg_len) - payload));
  CuAssertTrue(tc, memcmp(payload, comp_buf, comp_size) == 0);

  apx_client_delete(client);
  free(comp_buf);
}

static void test_static_node_compressed_rejected_on_rmfp_1_0(CuTest *tc)
{
  static uint8_t const dummy_comp[] = {0x78u, 0x9Cu, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u};
  apx_static_node_desc_t desc;
  init_valid_static_desc(&desc);
  desc.compressed_definition_data = dummy_comp;
  desc.compressed_definition_size = sizeof(dummy_comp);

  // Order 1: Set RMFP 1.0 first, then attempt to attach pre-compressed static node
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_0);
  apx_node_instance_t *node = NULL;
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_client_attach_static_node(client, &desc, NULL, &node));
  CuAssertPtrEquals(tc, NULL, node);
  CuAssertIntEquals(tc, 0, apx_client_get_num_attached_nodes(client));

  // Order 2: Attach pre-compressed static node on RMFP 1.1, switch to RMFP 1.0, then connect
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_1);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, NULL, &node));
  CuAssertPtrNotNull(tc, node);
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_0);
  testsocket_t *sock = testsocket_new();
  CuAssertPtrNotNull(tc, sock);
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_client_connect_testsocket(client, sock));
  CuAssertPtrEquals(tc, NULL, apx_client_get_connection(client));
  testsocket_delete(sock);

  apx_client_delete(client);
}

static void test_mixed_static_and_dynamic_nodes_on_single_client(CuTest *tc)
{
  static_node_test_spy_t spy;
  memset(&spy, 0, sizeof(spy));

  apx_static_node_desc_t desc;
  init_valid_static_desc(&desc);

  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.arg = &spy;
  handlers.require_port_dispatch = &m_static_dispatch_table[0];

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);

  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.require_port_write = on_dynamic_require_write;
  void *listener_handle = apx_client_register_event_listener(client, &listener);
  CuAssertPtrNotNull(tc, listener_handle);

  // Attach static node first (dynamic pipeline still lazy), then build dynamic node
  apx_node_instance_t *static_node = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, &handlers, &static_node));
  CuAssertFalse(tc, apx_node_manager_has_dynamic_pipeline(apx_client_get_node_manager(client)));

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_dynamic_node_def));
  CuAssertTrue(tc, apx_node_manager_has_dynamic_pipeline(apx_client_get_node_manager(client)));
  CuAssertIntEquals(tc, 2, apx_client_get_num_attached_nodes(client));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);

  apx_file_manager_t *fm = apx_client_get_file_manager(client);
  CuAssertPtrNotNull(tc, fm);
  apx_file_t *static_apx = apx_file_manager_find_local_file_by_name(fm, "StaticNode.apx");
  apx_file_t *dyn_apx = apx_file_manager_find_local_file_by_name(fm, "DynamicPeer.apx");
  CuAssertPtrNotNull(tc, static_apx);
  CuAssertPtrNotNull(tc, dyn_apx);
  CuAssertTrue(tc, apx_file_get_address_without_flags(static_apx) != apx_file_get_address_without_flags(dyn_apx));

  // Publish and write remote .in files for BOTH static and dynamic nodes
  uint32_t const static_in_addr = APX_PORT_DATA_ADDRESS_START;
  uint32_t const dyn_in_addr = APX_PORT_DATA_ADDRESS_START + 0x400u;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, static_in_addr, "StaticNode.in", 7u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, dyn_in_addr, "DynamicPeer.in", 2u));
  apx_client_test_connection_run(conn);

  uint8_t const static_in_payload[7] = {0xCDu, 0xABu, 0x11u, 0xEFu, 0xBEu, 0xADu, 0xDEu};
  uint8_t const dyn_in_payload[2] = {0x34u, 0x12u};
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, static_in_addr, static_in_payload, 7u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, dyn_in_addr, dyn_in_payload, 2u));

  // Static node dispatched via partition table; dynamic node dispatched via client event listener & VM read!
  CuAssertUIntEquals(tc, 1u, spy.port0_calls);
  CuAssertUIntEquals(tc, 0xABCDu, spy.last_port0_u16);
  CuAssertUIntEquals(tc, 1u, spy.port2_calls);
  CuAssertUIntEquals(tc, 0xDEADBEEFu, spy.last_port2_u32);
  CuAssertUIntEquals(tc, 1u, spy.dyn_port_calls);
  CuAssertUIntEquals(tc, 0x1234u, spy.last_dyn_u16);

  apx_port_instance_t *dyn_in_port = apx_client_get_port_instance_by_name(client, "DynamicPeer", "DynIn");
  CuAssertPtrNotNull(tc, dyn_in_port);
  dtl_dv_t *dv = NULL;
  bool ok = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, dyn_in_port, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x1234u, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);

  apx_client_unregister_event_listener(client, listener_handle);
  apx_client_delete(client);
}

typedef struct concurrent_rx_ctx_tag
{
  apx_client_test_connection_t *conn;
  uint32_t cout_addr;
  uint32_t cin_addr;
  uint32_t in_addr;
} concurrent_rx_ctx_t;

static THREAD_PROTO(concurrent_rx_worker, arg)
{
  concurrent_rx_ctx_t *ctx = (concurrent_rx_ctx_t *)arg;
  for (uint32_t i = 0u; i < 200u; ++i)
  {
    uint8_t in_payload[7];
    packLE(&in_payload[0], (uint16_t)(i & 0xFFFFu), UINT16_SIZE);
    in_payload[2] = (uint8_t)(i & 0xFFu);
    packLE(&in_payload[3], 0x10000000u + i, UINT32_SIZE);
    (void)apx_client_test_connection_write_remote_data(ctx->conn, ctx->in_addr, in_payload, sizeof(in_payload));

    uint8_t const sub_patch = (uint8_t)((i + 1u) & 0xFFu);
    (void)apx_client_test_connection_write_remote_data(ctx->conn, ctx->in_addr + 6u, &sub_patch, 1u);

    uint8_t cout_payload[4];
    packLE(&cout_payload[0], (uint16_t)((i % 3u) + 1u), UINT16_SIZE);
    packLE(&cout_payload[2], (uint16_t)(i % 5u), UINT16_SIZE);
    (void)apx_client_test_connection_write_remote_data(ctx->conn, ctx->cout_addr, cout_payload, sizeof(cout_payload));

    uint8_t cin_payload[6];
    packLE(&cin_payload[0], 1u, UINT16_SIZE);
    packLE(&cin_payload[2], 0u, UINT16_SIZE);
    packLE(&cin_payload[4], (uint16_t)((i % 4u) + 1u), UINT16_SIZE);
    (void)apx_client_test_connection_write_remote_data(ctx->conn, ctx->cin_addr, cin_payload, sizeof(cin_payload));
  }
  apx_client_connection_disconnected_notification(&ctx->conn->base);
  THREAD_RETURN(0);
}

static void test_static_node_concurrent_rw_and_disconnect(CuTest *tc)
{
  static_node_test_spy_t spy;
  memset(&spy, 0, sizeof(spy));

  apx_static_node_desc_t desc;
  init_valid_static_desc(&desc);

  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.arg = &spy;
  handlers.require_port_dispatch = &m_static_dispatch_table[0];
  handlers.on_require_data_written = on_raw_require_written;
  handlers.on_provide_port_count_written = on_provide_count_written;
  handlers.on_require_port_count_written = on_require_count_written;

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  apx_node_instance_t *node = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_attach_static_node(client, &desc, &handlers, &node));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "StaticNode.apx"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "StaticNode.out"));
  apx_client_test_connection_run(conn);

  concurrent_rx_ctx_t ctx;
  ctx.conn = conn;
  ctx.cout_addr = APX_PORT_COUNT_ADDRESS_START;
  ctx.cin_addr = APX_PORT_COUNT_ADDRESS_START + 0x400u;
  ctx.in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, ctx.cout_addr, "StaticNode.cout", 4u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, ctx.cin_addr, "StaticNode.cin", 6u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, ctx.in_addr, "StaticNode.in", 7u));
  apx_client_test_connection_run(conn);

  THREAD_T rx_thread;
#ifdef _WIN32
  unsigned int rx_thread_id = 0u;
  THREAD_CREATE(rx_thread, concurrent_rx_worker, &ctx, rx_thread_id);
#else
  int const thread_rc = THREAD_CREATE(rx_thread, concurrent_rx_worker, &ctx);
  CuAssertIntEquals(tc, 0, thread_rc);
#endif

  for (uint32_t i = 0u; i < 400u; ++i)
  {
    (void)apx_static_node_is_connected(node);
    uint8_t read_buf[7];
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_read_require_data(node, 0u, read_buf, sizeof(read_buf)));
    (void)apx_static_node_get_provide_port_connection_count(node, 0u);
    (void)apx_static_node_get_require_port_connection_count(node, 2u);
    uint8_t out_u16[2];
    packLE(out_u16, (uint16_t)(i & 0xFFFFu), UINT16_SIZE);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_static_node_write_provide_data(node, 1u, out_u16, sizeof(out_u16)));
  }

  THREAD_JOIN(rx_thread);
  THREAD_DESTROY(rx_thread);

  CuAssertFalse(tc, apx_static_node_is_connected(node));
  CuAssertUIntEquals(tc, 0u, apx_static_node_get_provide_port_connection_count(node, 0u));
  CuAssertUIntEquals(tc, 0u, apx_static_node_get_require_port_connection_count(node, 2u));
  CuAssertUIntEquals(tc, 200u, spy.port0_calls);
  CuAssertUIntEquals(tc, 400u, spy.port2_calls);
  /* 200 updates + 2 disconnect-to-0 notifications for the 2 non-zero ports */
  CuAssertUIntEquals(tc, 202u, spy.cout_calls);
  CuAssertUIntEquals(tc, 202u, spy.cin_calls);

  apx_client_delete(client);
}
