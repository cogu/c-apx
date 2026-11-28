/*****************************************************************************
 * \file      testsuite_node_manager_server.c
 * \author    Conny Gustafsson
 * \date      2021-02-04
 * \brief     Unit tests for node manager (server)
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/compress.h"
#include "apx/node_data.h"
#include "apx/node_manager.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void test_empty_definition_data_is_initialized_on_new_instance(CuTest *tc);
static void test_definition_replacement_error_rejects_node(CuTest *tc);
static void test_definition_name_mismatch_rejects_node(CuTest *tc);
static void test_port_data_created_after_definition_data_is_written(CuTest *tc);
static void test_checksum_data_is_copied_from_file_info(CuTest *tc);
static void test_port_signature_uint8(CuTest *tc);
static void test_port_signature_uint8_with_limits(CuTest *tc);
static void test_port_signature_uint8_array(CuTest *tc);
static void test_port_signature_dynamic_uint8_array(CuTest *tc);
static void test_node_instance_port_count_buffers_v12_vs_v13(CuTest *tc);
static void test_node_instance_batch_lifecycle(CuTest *tc);
static void test_queued_port_definition_rejects_node(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_node_manager_server_mode(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_empty_definition_data_is_initialized_on_new_instance);
  SUITE_ADD_TEST(suite, test_definition_replacement_error_rejects_node);
  SUITE_ADD_TEST(suite, test_definition_name_mismatch_rejects_node);
  SUITE_ADD_TEST(suite, test_port_data_created_after_definition_data_is_written);
  SUITE_ADD_TEST(suite, test_checksum_data_is_copied_from_file_info);
  SUITE_ADD_TEST(suite, test_port_signature_uint8);
  SUITE_ADD_TEST(suite, test_port_signature_uint8_with_limits);
  SUITE_ADD_TEST(suite, test_port_signature_uint8_array);
  SUITE_ADD_TEST(suite, test_port_signature_dynamic_uint8_array);
  SUITE_ADD_TEST(suite, test_node_instance_port_count_buffers_v12_vs_v13);
  SUITE_ADD_TEST(suite, test_node_instance_batch_lifecycle);
  SUITE_ADD_TEST(suite, test_queued_port_definition_rejects_node);

  return suite;
}
//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void test_empty_definition_data_is_initialized_on_new_instance(CuTest *tc)
{
  const char *apx_text = "APX/1.2\n"
                         "N\"TestNode\"\n"
                         "P\"U16Signal\"S:=65535\n"
                         "P\"U8Signal1\"C:=7\n"
                         "P\"U8Signal2\"C:=15\n"
                         "R\"U8Signal3\"C:=7\n"
                         "R\"U32Signal\"L:=0\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  rmf_file_info_t *file_info =
    rmf_file_info_make_fixed("TestNode.apx", (uint32_t)definition_size, APX_DEFINITION_ADDRESS_START);
  CuAssertPtrNotNull(tc, file_info);
  bool file_open_request = false;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, file_info, &file_open_request));
  CuAssertTrue(tc, file_open_request);
  rmf_file_info_delete(file_info);
  CuAssertUIntEquals(tc, 1u, apx_node_manager_length(manager));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  CuAssertPtrNotNull(tc, node_instance);

  apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  uint8_t *snapshot = apx_node_data_take_definition_data_snapshot(node_data);
  CuAssertPtrNotNull(tc, snapshot);
  apx_size_t i;
  for (i = 0; i < definition_size; i++)
  {
    CuAssertUIntEquals(tc, 0u, snapshot[i]);
  }
  free(snapshot);
  apx_node_manager_delete(manager);
}

static void test_definition_replacement_error_rejects_node(CuTest *tc)
{
  uint8_t const text[] = "APX/1.2\nN\"ReplacementFailure\"\nR\"Value\"C:=0\n";
  uint8_t encoded[256];
  size_t encoded_size = sizeof(encoded);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_compress(encoded, &encoded_size, text, sizeof(text) - 1u));
  rmf_file_info_t *info = rmf_file_info_make_compressed("ReplacementFailure.apx", (uint32_t)encoded_size,
    sizeof(text) - 1u, APX_DEFINITION_ADDRESS_START, RMF_DIGEST_TYPE_NONE, NULL);
  CuAssertPtrNotNull(tc, info);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  bool open = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, info, &open));
  apx_node_instance_t *node = apx_node_manager_get_last_attached(manager);
  apx_file_t *file = apx_file_new(info);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_remote_file_published_notification(node, file));
  apx_file_open(file);
  apx_node_data_t *data = apx_node_instance_get_node_data(node);
  free(data->definition_data);
  data->definition_data = encoded;
  data->is_weak_ref = true;
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_node_manager_build_node_from_data(manager, node));
  CuAssertUIntEquals(tc, 0u, apx_node_manager_length(manager));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_get_last_attached(manager));
  CuAssertTrue(tc, !apx_file_is_open(file));
  CuAssertIntEquals(
    tc, APX_INVALID_WRITE_HANDLER_ERROR, apx_file_write_notify(file, 0u, encoded, (uint32_t)encoded_size));
  apx_file_delete(file);
  rmf_file_info_delete(info);
  apx_node_manager_delete(manager);
}

static void test_definition_name_mismatch_rejects_node(CuTest *tc)
{
  char const *apx_text = "APX/1.3\n"
                         "N\"DifferentName\"\n"
                         "R\"Value\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  rmf_file_info_t *info = rmf_file_info_make_fixed("FileName.apx", definition_size, APX_DEFINITION_ADDRESS_START);
  CuAssertPtrNotNull(tc, info);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  bool open = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, info, &open));
  CuAssertTrue(tc, open);
  apx_node_instance_t *node = apx_node_manager_get_last_attached(manager);
  CuAssertPtrNotNull(tc, node);
  apx_file_t *file = apx_file_new(info);
  CuAssertPtrNotNull(tc, file);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_remote_file_published_notification(node, file));
  apx_file_open(file);
  apx_node_data_t *data = apx_node_instance_get_node_data(node);
  CuAssertPtrNotNull(tc, data);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_write_definition_data(data, 0u, (uint8_t const *)apx_text, definition_size));
  CuAssertIntEquals(tc, APX_INVALID_NAME_ERROR, apx_node_manager_build_node_from_data(manager, node));
  CuAssertUIntEquals(tc, 0u, apx_node_manager_length(manager));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(manager, "FileName"));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(manager, "DifferentName"));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_get_last_attached(manager));
  CuAssertTrue(tc, !apx_file_is_open(file));
  CuAssertIntEquals(
    tc, APX_INVALID_WRITE_HANDLER_ERROR, apx_file_write_notify(file, 0u, (uint8_t const *)apx_text, definition_size));
  apx_file_delete(file);
  rmf_file_info_delete(info);
  apx_node_manager_delete(manager);
}

static void test_port_data_created_after_definition_data_is_written(CuTest *tc)
{
  const char *apx_text = "APX/1.2\n"
                         "N\"TestNode\"\n"
                         "P\"U16Signal\"S:=65535\n"
                         "P\"U8Signal1\"C:=7\n"
                         "P\"U8Signal2\"C:=15\n"
                         "R\"U8Signal3\"C:=7\n"
                         "R\"U32Signal\"L:=0\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  rmf_file_info_t *file_info =
    rmf_file_info_make_fixed("TestNode.apx", (uint32_t)definition_size, APX_DEFINITION_ADDRESS_START);
  CuAssertPtrNotNull(tc, file_info);
  bool file_open_request = false;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, file_info, &file_open_request));
  CuAssertTrue(tc, file_open_request);
  rmf_file_info_delete(file_info);
  CuAssertUIntEquals(tc, 1u, apx_node_manager_length(manager));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  CuAssertPtrNotNull(tc, node_instance);

  apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, (unsigned int)definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_write_definition_data(node_data, 0u, (uint8_t const *)apx_text, definition_size));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node_from_data(manager, node_instance));
  CuAssertUIntEquals(tc, 3u, apx_node_data_num_provide_ports(node_data));
  CuAssertUIntEquals(tc, 2u, apx_node_data_num_require_ports(node_data));
  CuAssertUIntEquals(tc, UINT16_SIZE + UINT8_SIZE + UINT8_SIZE, apx_node_data_provide_port_data_size(node_data));
  CuAssertUIntEquals(tc, UINT8_SIZE + UINT32_SIZE, apx_node_data_require_port_data_size(node_data));
  uint8_t *provide_port_data = apx_node_data_take_provide_port_data_snapshot(node_data);
  uint8_t *require_port_data = apx_node_data_take_require_port_data_snapshot(node_data);
  CuAssertPtrNotNull(tc, provide_port_data);
  CuAssertPtrNotNull(tc, require_port_data);
  CuAssertUIntEquals(tc, 0xffu, provide_port_data[0]);
  CuAssertUIntEquals(tc, 0xffu, provide_port_data[1]);
  CuAssertUIntEquals(tc, 7u, provide_port_data[2]);
  CuAssertUIntEquals(tc, 15u, provide_port_data[3]);
  CuAssertUIntEquals(tc, 7u, require_port_data[0]);
  CuAssertUIntEquals(tc, 0u, require_port_data[1]);
  CuAssertUIntEquals(tc, 0u, require_port_data[2]);
  CuAssertUIntEquals(tc, 0u, require_port_data[3]);
  CuAssertUIntEquals(tc, 0u, require_port_data[4]);
  free(provide_port_data);
  free(require_port_data);
  apx_node_manager_delete(manager);
}

static void test_checksum_data_is_copied_from_file_info(CuTest *tc)
{
  const char *apx_text = "APX/1.2\n"
                         "N\"TestNode\"\n"
                         "P\"U16Signal\"S:=65535\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  uint8_t const checksum_data[RMF_SHA256_SIZE] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
    21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  rmf_digest_type_t const checksum_type = RMF_DIGEST_TYPE_SHA256;
  rmf_file_info_t *file_info = rmf_file_info_make_fixed_with_digest(
    "TestNode.apx", (uint32_t)definition_size, APX_DEFINITION_ADDRESS_START, checksum_type, checksum_data);
  CuAssertPtrNotNull(tc, file_info);
  bool file_open_request = false;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, file_info, &file_open_request));
  rmf_file_info_delete(file_info);
  CuAssertUIntEquals(tc, 1u, apx_node_manager_length(manager));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  CuAssertPtrNotNull(tc, node_instance);

  apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, (unsigned int)definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertUIntEquals(tc, checksum_type, apx_node_data_get_checksum_type(node_data));
  uint8_t const *stored_checksum_data = apx_node_data_get_checksum_data(node_data);
  CuAssertIntEquals(tc, 0, memcmp(checksum_data, stored_checksum_data, RMF_SHA256_SIZE));
  apx_node_manager_delete(manager);
}

static void test_port_signature_uint8(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"TestPort\"C:=255\n";

  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  apx_port_instance_t *port = apx_node_instance_get_provide_port(node_instance, 0);
  CuAssertPtrNotNull(tc, port);
  bool has_dynamic_data = false;
  CuAssertStrEquals(tc, "\"TestPort\"C", apx_port_instance_get_port_signature(port, &has_dynamic_data));
  apx_node_manager_delete(manager);
}

static void test_port_signature_uint8_with_limits(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"TestPort\"C(0,7):=7\n";

  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  apx_port_instance_t *port = apx_node_instance_get_provide_port(node_instance, 0);
  CuAssertPtrNotNull(tc, port);
  bool has_dynamic_data = false;
  CuAssertStrEquals(tc, "\"TestPort\"C(0,7)", apx_port_instance_get_port_signature(port, &has_dynamic_data));
  apx_node_manager_delete(manager);
}

static void test_port_signature_uint8_array(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"TestPort\"C[10]\n";

  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  apx_port_instance_t *port = apx_node_instance_get_provide_port(node_instance, 0);
  CuAssertPtrNotNull(tc, port);
  bool has_dynamic_data = false;
  CuAssertStrEquals(tc, "\"TestPort\"C[10]", apx_port_instance_get_port_signature(port, &has_dynamic_data));
  apx_node_manager_delete(manager);
}

static void test_port_signature_dynamic_uint8_array(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"TestPort\"C[100*]:={}\n";

  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text));
  apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(manager);
  apx_port_instance_t *port = apx_node_instance_get_provide_port(node_instance, 0);
  CuAssertPtrNotNull(tc, port);
  bool has_dynamic_data = false;
  CuAssertStrEquals(tc, "\"TestPort\"C[*]", apx_port_instance_get_port_signature(port, &has_dynamic_data));
  apx_node_manager_delete(manager);
}

static void test_node_instance_port_count_buffers_v12_vs_v13(CuTest *tc)
{
  const char *apx_text_1_2 = "APX/1.2\n"
                             "N\"Node12\"\n"
                             "P\"ProvidePort1\"C:=0\n"
                             "P\"ProvidePort2\"S:=0\n"
                             "R\"RequirePort1\"C:=0\n";

  const char *apx_text_1_3 = "APX/1.3\n"
                             "N\"Node13\"\n"
                             "P\"ProvidePort1\"C:=0\n"
                             "P\"ProvidePort2\"S:=0\n"
                             "R\"RequirePort1\"C:=0\n";

  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);

   // Test APX/1.2 node
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text_1_2));
  apx_node_instance_t *node_instance12 = apx_node_manager_find(manager, "Node12");
  CuAssertPtrNotNull(tc, node_instance12);
  CuAssertIntEquals(tc, 1, apx_node_instance_get_major_version(node_instance12));
  CuAssertIntEquals(tc, 2, apx_node_instance_get_minor_version(node_instance12));
  CuAssertFalse(tc, apx_node_instance_has_provide_port_count_data(node_instance12));
  CuAssertFalse(tc, apx_node_instance_has_require_port_count_data(node_instance12));
  apx_node_data_t *data12 = apx_node_instance_get_node_data(node_instance12);
  CuAssertPtrNotNull(tc, data12);
  CuAssertUIntEquals(tc, 0u, apx_node_data_provide_port_connection_count_data_size(data12));
  CuAssertUIntEquals(tc, 0u, apx_node_data_require_port_connection_count_data_size(data12));

   // Test APX/1.3 node
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_build_node(manager, apx_text_1_3));
  apx_node_instance_t *node_instance13 = apx_node_manager_find(manager, "Node13");
  CuAssertPtrNotNull(tc, node_instance13);
  CuAssertIntEquals(tc, 1, apx_node_instance_get_major_version(node_instance13));
  CuAssertIntEquals(tc, 3, apx_node_instance_get_minor_version(node_instance13));
  CuAssertTrue(tc, apx_node_instance_has_provide_port_count_data(node_instance13));
  CuAssertTrue(tc, apx_node_instance_has_require_port_count_data(node_instance13));
  apx_node_data_t *data13 = apx_node_instance_get_node_data(node_instance13);
  CuAssertPtrNotNull(tc, data13);
  CuAssertUIntEquals(tc, 2u * sizeof(uint16_t), apx_node_data_provide_port_connection_count_data_size(data13));
  CuAssertUIntEquals(tc, 1u * sizeof(uint16_t), apx_node_data_require_port_connection_count_data_size(data13));

  apx_node_manager_delete(manager);
}

static void test_node_instance_batch_lifecycle(CuTest *tc)
{
  apx_node_instance_t node;
  apx_node_instance_create(&node, APX_SERVER_MODE, "TestNode");
  CuAssertUIntEquals(tc, 0u, node.batch_depth);
  CuAssertTrue(tc, adt_u32_range_list_is_empty(&node.dirty_in));
  CuAssertTrue(tc, adt_u32_range_list_is_empty(&node.dirty_cin));
  CuAssertTrue(tc, adt_u32_range_list_is_empty(&node.dirty_cout));

  // begin batch
  apx_node_instance_begin_batch(&node);
  CuAssertUIntEquals(tc, 1u, node.batch_depth);

  // nested batch
  apx_node_instance_begin_batch(&node);
  CuAssertUIntEquals(tc, 2u, node.batch_depth);

  // end nested batch
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_end_batch(&node));
  CuAssertUIntEquals(tc, 1u, node.batch_depth);

  // end outer batch
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_end_batch(&node));
  CuAssertUIntEquals(tc, 0u, node.batch_depth);

  // extra end_batch when 0 depth does nothing and returns APX_NO_ERROR
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_end_batch(&node));
  CuAssertUIntEquals(tc, 0u, node.batch_depth);

  // NULL checks
  apx_node_instance_begin_batch(NULL);
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_node_instance_end_batch(NULL));

  apx_node_instance_destroy(&node);
}

static void test_queued_port_definition_rejects_node(CuTest *tc)
{
  char const *apx_text = "APX/1.2\n"
                         "N\"QueuedServerNode\"\n"
                         "P\"NormalPort\"C:=0\n"
                         "R\"QueuedPort\"C:Q[8]\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  rmf_file_info_t *info =
    rmf_file_info_make_fixed("QueuedServerNode.apx", definition_size, APX_DEFINITION_ADDRESS_START);
  CuAssertPtrNotNull(tc, info);
  apx_node_manager_t *manager = apx_node_manager_new(APX_SERVER_MODE);
  CuAssertPtrNotNull(tc, manager);
  bool open = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_manager_init_node_from_file_info(manager, info, &open));
  CuAssertTrue(tc, open);
  apx_node_instance_t *node = apx_node_manager_get_last_attached(manager);
  CuAssertPtrNotNull(tc, node);
  apx_file_t *file = apx_file_new(info);
  CuAssertPtrNotNull(tc, file);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_remote_file_published_notification(node, file));
  apx_file_open(file);
  apx_node_data_t *data = apx_node_instance_get_node_data(node);
  CuAssertPtrNotNull(tc, data);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_write_definition_data(data, 0u, (uint8_t const *)apx_text, definition_size));
  CuAssertIntEquals(tc, APX_NOT_IMPLEMENTED_ERROR, apx_node_manager_build_node_from_data(manager, node));
  CuAssertIntEquals(tc, 4, apx_node_manager_get_error_line(manager));
  CuAssertUIntEquals(tc, 0u, apx_node_manager_length(manager));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(manager, "QueuedServerNode"));
  CuAssertTrue(tc, !apx_file_is_open(file));
  apx_file_delete(file);
  rmf_file_info_delete(info);
  apx_node_manager_delete(manager);
}
