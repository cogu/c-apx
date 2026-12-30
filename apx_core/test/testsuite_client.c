/*****************************************************************************
 * \file      testsuite_client.c
 * \author    Conny Gustafsson
 * \date      2019-08-04
 * \brief     Unit tests for apx_client
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/apx.h"
#include "apx/client_internal.h"
#include "apx/client_test_connection.h"
#include "apx/compress.h"
#include "apx/crypto.h"
#include "apx/file_manager.h"
#include "client_event_listener_spy.h"
#include "osmacro.h"
#include "pack.h"
#include "testsocket.h"
#include <stdio.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

static const char *m_apx_definition1 = "APX/1.2\n"
                                       "N\"TestNode1\"\n"
                                       "P\"U8Value\"C:=0xff\n"
                                       "P\"U16Value\"S:=0xffff\n"
                                       "P\"U32Value\"L:=0xffffffff\n"
                                       "\n";

static const char *m_apx_definition2 = "APX/1.2\n"
                                       "N\"TestNode2\"\n"
                                       "R\"U8Value\"C:=0xff\n"
                                       "R\"U16Value\"S:=0xffff\n"
                                       "R\"U32Value\"L:=0xffffffff\n"
                                       "\n";

static const char *m_apx_definition3 = "APX/1.2\n"
                                       "N\"TestNode3\"\n"
                                       "T\"RecordType\"{\"First\"C(0,7)\"Second\"C[4]}\n"
                                       "R\"RecordPort\"T[0]:={7,{0,0,0,0}}\n"
                                       "\n";

static const char *m_apx_definition4 = "APX/1.3\n"
                                       "N\"TestNode4\"\n"
                                       "T\"ArrayType\"{\"First\"C(0,15)\"Second\"C(0,15)}[3]\n"
                                       "R\"ArrayPort\"T[0]:={{0xf,0xf},{0xf,0xf},{0xf,0xf}}\n"
                                       "\n";
/*
static const char *m_apx_definition5 = "APX/1.2\n"
      "N\"TestNode5\"\n"
      "P\"S8Value\"c:=-1\n"
      "P\"S16Value\"s:=-1\n"
      "P\"S32Value\"l:=-1\n"
      "\n";

static const char *m_apx_definition6 = "APX/1.2\n"
      "N\"TestNode6\"\n"
      "R\"S8Value\"c:=-1\n"
      "R\"S16Value\"s:=-1\n"
      "R\"S32Value\"l:=-1\n"
      "\n";

static const char *m_apx_definition7 = "APX/1.2\n"
      "N\"TestNode7\"\n"
      "P\"S8Array\"c[4]:={-1, -1, -1, -1}\n"
      "P\"S16Array\"s[4]:={-1, -1, -1, -1}\n"
      "P\"S32Array\"l[4]:={-1, -1, -1, -1}\n"
      "\n";

static const char *m_apx_definition8 = "APX/1.2\n"
      "N\"TestNode8\"\n"
      "R\"S8Array\"c[4]:={-1, -1, -1, -1}\n"
      "R\"S16Array\"s[4]:={-1, -1, -1, -1}\n"
      "R\"S32Array\"l[4]:={-1, -1, -1, -1}\n"
      "\n";

static const char *m_apx_definition9 = "APX/1.2\n"
      "N\"TestNode9\"\n"
      "P\"ColorSetting\"{\"Red\"C\"Green\"C\"Blue\"C}:={0,0,0}\n"
      "P\"StringInRecord\"{\"UserName\"a[8]\"UserId\"L}:={\"Guest\", 0xffffffff}\n"
      "\n";

static const char *m_apx_definition10 = "APX/1.2\n"
      "N\"TestNode10\"\n"
      "R\"ColorSetting\"{\"Red\"C\"Green\"C\"Blue\"C}:={0,0,0}\n"
      "R\"StringInRecord\"{\"UserName\"a[8]\"UserId\"L}:={\"Guest\", 0xffffffff}\n"
      "\n";

static const char *m_apx_definition11 = "APX/1.2\n"
      "N\"TestNode11\"\n"
      "P\"String16\"a[16]:=\"\"\n"
      "P\"String8\"a[8]:=\"\342\204\203\"\n" //degrees Centigrade symbol U+2103
      "\n";

static const char *m_apx_definition12 = "APX/1.2\n"
      "N\"TestNode12\"\n"
      "R\"String16\"a[16]:=\"\"\n"
      "R\"String8\"a[8]:=\"\342\204\203\"\n" //degrees Centigrade symbol U+2103
      "\n";
*/

#define UNSIGNED_ARRAY_LEN 3
#define SIGNED_ARRAY_LEN 4

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void test_apx_client_create(CuTest *tc);
static void test_definition_compression_selection(CuTest *tc);
static void test_definition_compression_levels(CuTest *tc);
static void test_definition_compression_legacy_protocol(CuTest *tc);
static rmf_version_id_t on_protocol_version_requested(void *arg);
static void test_apx_client_build_node_from_string1(CuTest *tc);
static void test_apx_client_build_node_from_string2(CuTest *tc);
static void test_apx_client_port_instance_without_defining_node_name1(CuTest *tc);
static void test_apx_client_port_instance_without_defining_node_name2(CuTest *tc);
static void test_apx_client_write_port_dtl_u8(CuTest *tc);
static void test_apx_client_read_port_dtl_u8(CuTest *tc);
static void test_apx_client_write_port_dtl_u16(CuTest *tc);
static void test_apx_client_read_port_dtl_u16(CuTest *tc);
static void test_apx_client_write_port_dtl_u32(CuTest *tc);
static void test_apx_client_read_port_dtl_u32(CuTest *tc);
static void test_apx_client_read_struct_with_array(CuTest *tc);
static void test_apx_client_read_array_of_structs(CuTest *tc);
static void test_apx_client_error_event_listener(CuTest *tc);
static void test_apx_client_multi_node_duplicate_name_rejected(CuTest *tc);
static void test_apx_client_multi_node_reconnect_assigns_distinct_files(CuTest *tc);
static void test_apx_client_reconnect_config_defaults_and_validation(CuTest *tc);
static void test_apx_client_is_connected_and_wait_connected(CuTest *tc);
static void test_apx_client_typed_port_helpers(CuTest *tc);
static void test_apx_client_dynamic_port_counts_and_disconnect(CuTest *tc);
static void test_apx_client_build_node_from_file(CuTest *tc);


//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_client(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_apx_client_create);
  SUITE_ADD_TEST(suite, test_definition_compression_selection);
  SUITE_ADD_TEST(suite, test_definition_compression_levels);
  SUITE_ADD_TEST(suite, test_definition_compression_legacy_protocol);
  SUITE_ADD_TEST(suite, test_apx_client_build_node_from_string1);
  SUITE_ADD_TEST(suite, test_apx_client_build_node_from_string2);
  SUITE_ADD_TEST(suite, test_apx_client_port_instance_without_defining_node_name1);
  SUITE_ADD_TEST(suite, test_apx_client_port_instance_without_defining_node_name2);
  SUITE_ADD_TEST(suite, test_apx_client_write_port_dtl_u8);
  SUITE_ADD_TEST(suite, test_apx_client_read_port_dtl_u8);
  SUITE_ADD_TEST(suite, test_apx_client_write_port_dtl_u16);
  SUITE_ADD_TEST(suite, test_apx_client_read_port_dtl_u16);
  SUITE_ADD_TEST(suite, test_apx_client_write_port_dtl_u32);
  SUITE_ADD_TEST(suite, test_apx_client_read_port_dtl_u32);
  SUITE_ADD_TEST(suite, test_apx_client_read_struct_with_array);
  SUITE_ADD_TEST(suite, test_apx_client_read_array_of_structs);
  SUITE_ADD_TEST(suite, test_apx_client_error_event_listener);
  SUITE_ADD_TEST(suite, test_apx_client_multi_node_duplicate_name_rejected);
  SUITE_ADD_TEST(suite, test_apx_client_multi_node_reconnect_assigns_distinct_files);
  SUITE_ADD_TEST(suite, test_apx_client_reconnect_config_defaults_and_validation);
  SUITE_ADD_TEST(suite, test_apx_client_is_connected_and_wait_connected);
  SUITE_ADD_TEST(suite, test_apx_client_typed_port_helpers);
  SUITE_ADD_TEST(suite, test_apx_client_dynamic_port_counts_and_disconnect);
  SUITE_ADD_TEST(suite, test_apx_client_build_node_from_file);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void test_apx_client_create(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  apx_client_delete(client);
}

static void test_definition_compression_selection(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  apx_node_instance_t *plain = apx_client_get_last_attached_node(client);
  CuAssertPtrEquals(tc, NULL, plain->compressed_definition_data);
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_set_definition_compression(NULL, true, -1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_definition_compression(client, true, 0));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  apx_node_instance_t *compressed = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, compressed->compressed_definition_data);
  CuAssertTrue(tc, compressed->compressed_definition_size > strlen(m_apx_definition2));
  CuAssertPtrEquals(tc, NULL, plain->compressed_definition_data);
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_set_definition_compression(client, false, -2));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_set_definition_compression(client, false, 10));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition3));
  CuAssertPtrNotNull(tc, apx_client_get_last_attached_node(client)->compressed_definition_data);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_definition_compression(client, false, -1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition4));
  CuAssertPtrEquals(tc, NULL, apx_client_get_last_attached_node(client)->compressed_definition_data);
  CuAssertPtrNotNull(tc, compressed->compressed_definition_data);
  apx_client_delete(client);
}

static rmf_version_id_t on_protocol_version_requested(void *arg)
{
  (void)arg;
  return RMF_PROTOCOL_VERSION_ID_1_1;
}

static void test_definition_compression_levels(CuTest *tc)
{
  for (int level = APX_COMPRESSION_DEFAULT_LEVEL; level <= 9; ++level)
  {
    for (int signed_node = 0; signed_node <= 1; ++signed_node)
    {
      apx_client_t *client = apx_client_new();
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_definition_compression(client, true, level));
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
      apx_node_instance_t *node = apx_client_get_last_attached_node(client);
      uint32_t const logical_size = (uint32_t)strlen(m_apx_definition1);
      CuAssertUIntEquals(tc, logical_size, apx_node_instance_get_definition_size(node));
      CuAssertTrue(tc, memcmp(apx_node_instance_get_definition_data(node), m_apx_definition1, logical_size) == 0);
      uint8_t decoded[1024];
      size_t decoded_size = sizeof(decoded);
      CuAssertIntEquals(tc, APX_NO_ERROR,
        apx_decompress(
          decoded, &decoded_size, node->compressed_definition_data, node->compressed_definition_size, logical_size));
      CuAssertUIntEquals(tc, logical_size, (unsigned int)decoded_size);
      CuAssertTrue(tc, memcmp(decoded, m_apx_definition1, logical_size) == 0);
      uint8_t signature[RMF_SIGNATURE_SIZE_ECDSA_P256];
      memset(signature, 0x5a, sizeof(signature));
      if (signed_node)
      {
        CuAssertIntEquals(
          tc, APX_NO_ERROR, apx_node_instance_set_signature(node, RMF_SIGNATURE_TYPE_ECDSA_P256, signature));
      }
      apx_connection_interface_t connection_interface;
      memset(&connection_interface, 0, sizeof(connection_interface));
      connection_interface.get_remotefile_protocol_version_id = on_protocol_version_requested;
      apx_file_manager_t file_manager;
      CuAssertIntEquals(
        tc, APX_NO_ERROR, apx_file_manager_create(&file_manager, APX_CLIENT_MODE, &connection_interface));
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_instance_attach_to_file_manager(node, &file_manager));
      apx_file_t *file = apx_file_manager_find_local_file_by_name(&file_manager, "TestNode1.apx");
      CuAssertPtrNotNull(tc, file);
      CuAssertTrue(tc, apx_file_is_compressed(file));
      CuAssertUIntEquals(tc, node->compressed_definition_size, apx_file_get_size(file));
      CuAssertUIntEquals(tc, logical_size, apx_file_get_uncompressed_size(file));
      uint8_t digest[RMF_SHA256_SIZE];
      CuAssertIntEquals(tc, APX_NO_ERROR, apx_crypto_sha256((uint8_t const *)m_apx_definition1, logical_size, digest));
      CuAssertTrue(tc, memcmp(digest, apx_file_get_digest_data(file), sizeof(digest)) == 0);
      CuAssertIntEquals(tc, signed_node != 0, apx_file_is_signed(file));
      if (signed_node)
      {
        CuAssertTrue(tc, memcmp(signature, apx_file_get_signature_data(file), sizeof(signature)) == 0);
      }
      apx_file_manager_destroy(&file_manager);
      apx_client_delete(client);
    }
  }
}

static void test_definition_compression_legacy_protocol(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_0);
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_client_set_definition_compression(client, true, -1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_1);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_definition_compression(client, true, -1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  apx_client_set_rmf_proto_id(client, RMF_PROTOCOL_VERSION_ID_1_0);
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_client_build_node(client, m_apx_definition3));
  testsocket_t *socket = testsocket_new();
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, apx_client_connect_testsocket(client, socket));
  CuAssertPtrEquals(tc, NULL, apx_client_get_connection(client));
  testsocket_delete(socket);
  apx_client_delete(client);
}

static void test_apx_client_build_node_from_string1(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  apx_node_instance_t *node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(tc, 3, apx_node_instance_get_num_provide_ports(node_instance));
  CuAssertIntEquals(tc, 0, apx_node_instance_get_num_require_ports(node_instance));
  apx_client_delete(client);
}

static void test_apx_client_build_node_from_string2(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  apx_node_instance_t *node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(tc, 0, apx_node_instance_get_num_provide_ports(node_instance));
  CuAssertIntEquals(tc, 3, apx_node_instance_get_num_require_ports(node_instance));
  apx_client_delete(client);
}

static void test_apx_client_port_instance_without_defining_node_name1(CuTest *tc)
{
  apx_port_instance_t *uint8_port_instance;
  apx_port_instance_t *uint16_port_instance;
  apx_port_instance_t *uint32_port_instance;
  apx_node_instance_t *node;
  apx_client_t *client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));

  node = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node);

  uint8_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U8Value");
  uint16_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U16Value");
  uint32_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U32Value");
  CuAssertPtrEquals(tc, apx_node_instance_get_provide_port(node, 0), uint8_port_instance);
  CuAssertPtrEquals(tc, apx_node_instance_get_provide_port(node, 1), uint16_port_instance);
  CuAssertPtrEquals(tc, apx_node_instance_get_provide_port(node, 2), uint32_port_instance);

  apx_client_delete(client);
}

static void test_apx_client_port_instance_without_defining_node_name2(CuTest *tc)
{
  apx_port_instance_t *uint8_port_instance;
  apx_port_instance_t *uint16_port_instance;
  apx_port_instance_t *uint32_port_instance;
  apx_node_instance_t *node;
  apx_client_t *client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));

  node = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node);

  uint8_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U8Value");
  uint16_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U16Value");
  uint32_port_instance = apx_client_get_port_instance_by_name(client, NULL, "U32Value");
  CuAssertPtrEquals(tc, apx_node_instance_get_require_port(node, 0), uint8_port_instance);
  CuAssertPtrEquals(tc, apx_node_instance_get_require_port(node, 1), uint16_port_instance);
  CuAssertPtrEquals(tc, apx_node_instance_get_require_port(node, 2), uint32_port_instance);
  apx_client_delete(client);
}

static void test_apx_client_write_port_dtl_u8(CuTest *tc)
{
  uint32_t const offset = 0;
  apx_port_instance_t *port_instance;
  uint8_t raw_data[UINT8_SIZE] = {0};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  apx_client_t *client = apx_client_new();
  dtl_sv_t *sv = dtl_sv_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U8Value");
  node_instance = apx_client_get_last_attached_node(client);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], UINT8_SIZE));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);

  dtl_sv_set_u32(sv, 0x00);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], UINT8_SIZE));
  CuAssertUIntEquals(tc, 0x00, raw_data[0]);

  dtl_sv_set_u32(sv, 0x12);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], UINT8_SIZE));
  CuAssertUIntEquals(tc, 0x12u, raw_data[0]);

  dtl_sv_set_u32(sv, 0xff);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], UINT8_SIZE));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);

  apx_client_delete(client);
  dtl_dec_ref((dtl_dv_t *)sv);
}

static void test_apx_client_read_port_dtl_u8(CuTest *tc)
{
  const uint32_t offset = 0u;
  apx_port_instance_t *port_instance = NULL;
  uint8_t raw_data[UINT8_SIZE] = {0xff};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  dtl_dv_t *dv = NULL;
  bool ok = false;
  apx_client_t *client;

  client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U8Value");
  node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, port_instance);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 255, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x12, UINT8_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, UINT8_SIZE);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x12, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x00, UINT8_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, UINT8_SIZE);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x00, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);

  apx_client_delete(client);
}

static void test_apx_client_write_port_dtl_u16(CuTest *tc)
{
  uint32_t const offset = UINT8_SIZE;
  apx_port_instance_t *port_instance;
  uint8_t raw_data[UINT16_SIZE] = {0, 0};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  apx_client_t *client = apx_client_new();
  dtl_sv_t *sv = dtl_sv_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U16Value");
  node_instance = apx_client_get_last_attached_node(client);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[1]);

  dtl_sv_set_u32(sv, 0x0000);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0x00, raw_data[0]);
  CuAssertUIntEquals(tc, 0x00, raw_data[1]);

  dtl_sv_set_u32(sv, 0x1234);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0x34u, raw_data[0]);
  CuAssertUIntEquals(tc, 0x12u, raw_data[1]);

  dtl_sv_set_u32(sv, 0xffff);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[1]);

  apx_client_delete(client);
  dtl_dec_ref((dtl_dv_t *)sv);
}

static void test_apx_client_read_port_dtl_u16(CuTest *tc)
{
  const uint32_t offset = UINT8_SIZE;
  void *port_instance = NULL;
  uint8_t raw_data[UINT16_SIZE] = {0xff, 0xff};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  dtl_dv_t *dv = NULL;
  bool ok = false;
  apx_client_t *client;

  client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U16Value");
  node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, port_instance);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, UINT16_MAX, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x1234, UINT16_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x1234, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x0, UINT16_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x0, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);

  apx_client_delete(client);
}

static void test_apx_client_write_port_dtl_u32(CuTest *tc)
{
  uint32_t const offset = UINT8_SIZE + UINT16_SIZE;
  void *port_instance;
  uint8_t raw_data[UINT32_SIZE] = {0, 0, 0, 0};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  apx_client_t *client = apx_client_new();
  dtl_sv_t *sv = dtl_sv_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U32Value");
  node_instance = apx_client_get_last_attached_node(client);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[1]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[2]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[3]);

  dtl_sv_set_u32(sv, 0x0000);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0x00, raw_data[0]);
  CuAssertUIntEquals(tc, 0x00, raw_data[1]);
  CuAssertUIntEquals(tc, 0x00, raw_data[2]);
  CuAssertUIntEquals(tc, 0x00, raw_data[3]);

  dtl_sv_set_u32(sv, 0x12345678);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0x78u, raw_data[0]);
  CuAssertUIntEquals(tc, 0x56u, raw_data[1]);
  CuAssertUIntEquals(tc, 0x34u, raw_data[2]);
  CuAssertUIntEquals(tc, 0x12u, raw_data[3]);

  dtl_sv_set_u32(sv, 0xffffffff);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data(client, port_instance, (dtl_dv_t *)sv));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_node_data_read_provide_port_data(node_data, offset, &raw_data[0], (apx_size_t)sizeof(raw_data)));
  CuAssertUIntEquals(tc, 0xffu, raw_data[0]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[1]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[2]);
  CuAssertUIntEquals(tc, 0xffu, raw_data[3]);

  apx_client_delete(client);
  dtl_dec_ref((dtl_dv_t *)sv);
}

static void test_apx_client_read_port_dtl_u32(CuTest *tc)
{
  const uint32_t offset = UINT8_SIZE + UINT16_SIZE;
  void *port_instance = NULL;
  uint8_t raw_data[UINT32_SIZE] = {0xff, 0xff, 0xff, 0xff};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  dtl_dv_t *dv = NULL;
  bool ok = false;
  apx_client_t *client;

  client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "U32Value");
  node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, port_instance);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, UINT32_MAX, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x12345678, UINT32_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x12345678, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);
  dv = NULL;
  ok = false;

  packLE(raw_data, 0x0, UINT32_SIZE);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, &dv));
  CuAssertPtrNotNull(tc, dv);
  CuAssertUIntEquals(tc, 0x0, dtl_sv_to_u32((dtl_sv_t *)dv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref(dv);

  apx_client_delete(client);
}

static void test_apx_client_read_struct_with_array(CuTest *tc)
{
  const uint32_t offset = 0;
  void *port_instance = NULL;
  uint8_t raw_data[UINT8_SIZE * 5] = {0x01, 0x02, 0x03, 0x04, 0x05};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  dtl_hv_t *hv = NULL;
  dtl_sv_t *child_sv = NULL;
  dtl_av_t *child_av = NULL;
  bool ok = false;
  apx_client_t *client;

  client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition3));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "RecordPort");
  CuAssertPtrNotNull(tc, port_instance);
  node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node_instance);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, (dtl_dv_t **)&hv));
  CuAssertPtrNotNull(tc, hv);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x01, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_av = (dtl_av_t *)dtl_hv_get_cstr(hv, "Second");
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type((dtl_dv_t *)child_av));
  CuAssertPtrNotNull(tc, child_av);
  CuAssertIntEquals(tc, 4, dtl_av_length(child_av));
  child_sv = (dtl_sv_t *)dtl_av_value(child_av, 0);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)child_sv));
  CuAssertUIntEquals(tc, 0x02, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(child_av, 1);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x03, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(child_av, 2);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x04, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(child_av, 3);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x05, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dv_dec_ref((dtl_dv_t *)hv);
  apx_client_delete(client);
}

static void test_apx_client_read_array_of_structs(CuTest *tc)
{
  const uint32_t offset = 0;
  void *port_instance = NULL;
  uint8_t raw_data[UINT8_SIZE * 6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
  apx_node_instance_t *node_instance;
  apx_node_data_t *node_data;
  dtl_av_t *av = NULL;
  dtl_hv_t *child_hv = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  apx_client_t *client;

  client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition4));
  port_instance = apx_client_get_port_instance_by_name(client, NULL, "ArrayPort");
  CuAssertPtrNotNull(tc, port_instance);
  node_instance = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node_instance);
  node_data = apx_node_instance_get_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  apx_node_data_write_require_port_data(node_data, offset, raw_data, (apx_size_t)sizeof(raw_data));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data(client, port_instance, (dtl_dv_t **)&av));
  CuAssertPtrNotNull(tc, av);
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type((dtl_dv_t *)av));
  CuAssertIntEquals(tc, 3, dtl_av_length(av));
  child_hv = (dtl_hv_t *)dtl_av_value(av, 0);
  CuAssertPtrNotNull(tc, child_hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)child_hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x01, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x02, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_hv = (dtl_hv_t *)dtl_av_value(av, 1);
  CuAssertPtrNotNull(tc, child_hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)child_hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x03, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x04, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_hv = (dtl_hv_t *)dtl_av_value(av, 2);
  CuAssertPtrNotNull(tc, child_hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)child_hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x05, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 0x06, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);

  dtl_dv_dec_ref((dtl_dv_t *)av);
  apx_client_delete(client);
}

typedef struct client_error_test_spy_tag
{
  int call_count;
  apx_error_t last_error;
  char last_error_node[64];
} client_error_test_spy_t;

static void on_test_client_error(
  void *arg, struct apx_client_connection_tag *connection, apx_error_t error_code, char const *name)
{
  client_error_test_spy_t *spy = (client_error_test_spy_t *)arg;
  (void)connection;
  spy->call_count++;
  spy->last_error = error_code;
  if (name != NULL)
  {
    strncpy(spy->last_error_node, name, sizeof(spy->last_error_node) - 1);
    spy->last_error_node[sizeof(spy->last_error_node) - 1] = '\0';
  }
  else
  {
    spy->last_error_node[0] = '\0';
  }
}

static void test_apx_client_error_event_listener(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);

  client_error_test_spy_t spy = {0, APX_NO_ERROR, {0}};
  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.error_notify = on_test_client_error;
  void *handle = apx_client_register_event_listener(client, &listener);
  CuAssertPtrNotNull(tc, handle);

  apx_client_internal_error_notification(client, NULL, APX_SIGNATURE_VERIFICATION_ERROR, "TestNode");
  CuAssertIntEquals(tc, 1, spy.call_count);
  CuAssertIntEquals(tc, APX_SIGNATURE_VERIFICATION_ERROR, spy.last_error);
  CuAssertStrEquals(tc, "TestNode", spy.last_error_node);

  apx_client_unregister_event_listener(client, handle);
  apx_client_delete(client);
}

static void test_apx_client_multi_node_duplicate_name_rejected(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));
  CuAssertIntEquals(tc, 2, apx_client_get_num_attached_nodes(client));

  apx_port_instance_t *port1 = apx_client_get_port_instance_by_name(client, "TestNode1", "U8Value");
  apx_port_instance_t *port2 = apx_client_get_port_instance_by_name(client, "TestNode2", "U8Value");
  CuAssertPtrNotNull(tc, port1);
  CuAssertPtrNotNull(tc, port2);
  CuAssertTrue(tc, port1 != port2);

  CuAssertIntEquals(tc, APX_NODE_ALREADY_EXISTS_ERROR, apx_client_build_node(client, m_apx_definition1));
  CuAssertIntEquals(tc, 2, apx_client_get_num_attached_nodes(client));
  CuAssertPtrEquals(tc, port1, apx_client_get_port_instance_by_name(client, "TestNode1", "U8Value"));

  apx_client_delete(client);
}

static void test_apx_client_multi_node_reconnect_assigns_distinct_files(CuTest *tc)
{
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition2));

  testsocket_t *sock1 = testsocket_new();
  CuAssertPtrNotNull(tc, sock1);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_connect_testsocket(client, sock1));
  apx_file_manager_t *fm1 = apx_client_get_file_manager(client);
  CuAssertPtrNotNull(tc, fm1);
  apx_file_t *apx1 = apx_file_manager_find_local_file_by_name(fm1, "TestNode1.apx");
  apx_file_t *apx2 = apx_file_manager_find_local_file_by_name(fm1, "TestNode2.apx");
  apx_file_t *out1 = apx_file_manager_find_local_file_by_name(fm1, "TestNode1.out");
  CuAssertPtrNotNull(tc, apx1);
  CuAssertPtrNotNull(tc, apx2);
  CuAssertPtrNotNull(tc, out1);
  CuAssertTrue(tc, apx_file_get_address_without_flags(apx1) != apx_file_get_address_without_flags(apx2));

  /* Disconnect and reconnect with a fresh socket — verifies old connection is freed and files re-created cleanly */
  apx_client_disconnect(client);
  testsocket_t *sock2 = testsocket_new();
  CuAssertPtrNotNull(tc, sock2);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_connect_testsocket(client, sock2));
  apx_file_manager_t *fm2 = apx_client_get_file_manager(client);
  CuAssertPtrNotNull(tc, fm2);
  CuAssertPtrNotNull(tc, apx_file_manager_find_local_file_by_name(fm2, "TestNode1.apx"));
  CuAssertPtrNotNull(tc, apx_file_manager_find_local_file_by_name(fm2, "TestNode2.apx"));
  CuAssertPtrNotNull(tc, apx_file_manager_find_local_file_by_name(fm2, "TestNode1.out"));

  apx_client_delete(client);
}

static void test_apx_client_reconnect_config_defaults_and_validation(CuTest *tc)
{
  apx_client_reconnect_config_t cfg;
  apx_client_reconnect_config_init(&cfg);
  CuAssertTrue(tc, cfg.enabled);
  CuAssertUIntEquals(tc, 500u, cfg.initial_delay_ms);
  CuAssertUIntEquals(tc, 10000u, cfg.max_delay_ms);
  CuAssertUIntEquals(tc, 5000u, cfg.connect_timeout_ms);
  CuAssertUIntEquals(tc, 0u, cfg.max_attempts);
  CuAssertTrue(tc, cfg.retry_initial_connect);
  CuAssertTrue(tc, cfg.jitter);

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);

  apx_client_reconnect_config_t got;
  memset(&got, 0xAA, sizeof(got));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_get_reconnect_config(client, &got));
  CuAssertFalse(tc, got.enabled);
  CuAssertUIntEquals(tc, 500u, got.initial_delay_ms);
  CuAssertUIntEquals(tc, 10000u, got.max_delay_ms);

  /* Invalid configs */
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_set_reconnect_config(NULL, &cfg));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_get_reconnect_config(NULL, &got));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_get_reconnect_config(client, NULL));

  apx_client_reconnect_config_init(&cfg);
  cfg.enabled = true;
  cfg.initial_delay_ms = 2000u;
  cfg.max_delay_ms = 1000u;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_set_reconnect_config(client, &cfg));

  /* Zero initial/max delays default cleanly */
  apx_client_reconnect_config_init(&cfg);
  cfg.initial_delay_ms = 0u;
  cfg.max_delay_ms = 0u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_reconnect_config(client, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_get_reconnect_config(client, &got));
  CuAssertUIntEquals(tc, 500u, got.initial_delay_ms);
  CuAssertUIntEquals(tc, 10000u, got.max_delay_ms);

  /* Valid config round-trip */
  apx_client_reconnect_config_init(&cfg);
  cfg.enabled = true;
  cfg.initial_delay_ms = 100u;
  cfg.max_delay_ms = 2500u;
  cfg.connect_timeout_ms = 1500u;
  cfg.max_attempts = 5u;
  cfg.retry_initial_connect = false;
  cfg.jitter = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_reconnect_config(client, &cfg));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_get_reconnect_config(client, &got));
  CuAssertTrue(tc, got.enabled);
  CuAssertUIntEquals(tc, 100u, got.initial_delay_ms);
  CuAssertUIntEquals(tc, 2500u, got.max_delay_ms);
  CuAssertUIntEquals(tc, 1500u, got.connect_timeout_ms);
  CuAssertUIntEquals(tc, 5u, got.max_attempts);
  CuAssertFalse(tc, got.retry_initial_connect);
  CuAssertFalse(tc, got.jitter);

  /* NULL resets to default disabled config */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_set_reconnect_config(client, NULL));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_get_reconnect_config(client, &got));
  CuAssertFalse(tc, got.enabled);
  CuAssertUIntEquals(tc, 500u, got.initial_delay_ms);

  apx_client_delete(client);
}

typedef struct wait_connected_thread_ctx_tag
{
  apx_client_t *client;
  uint32_t timeout_ms;
  bool result;
} wait_connected_thread_ctx_t;

static THREAD_PROTO(wait_connected_worker, arg)
{
  wait_connected_thread_ctx_t *ctx = (wait_connected_thread_ctx_t *)arg;
  ctx->result = apx_client_wait_connected(ctx->client, ctx->timeout_ms);
  THREAD_RETURN(0);
}

static void test_apx_client_is_connected_and_wait_connected(CuTest *tc)
{
  CuAssertFalse(tc, apx_client_is_connected(NULL));
  CuAssertFalse(tc, apx_client_wait_connected(NULL, 10u));

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, m_apx_definition1));

  CuAssertFalse(tc, apx_client_is_connected(client));
  CuAssertFalse(tc, apx_client_wait_connected(client, 0u));
  CuAssertFalse(tc, apx_client_wait_connected(client, 20u));

  /* Spawn a waiter thread, then connect via test connection so condvar wakeup is exercised */
  wait_connected_thread_ctx_t wctx;
  wctx.client = client;
  wctx.timeout_ms = 2000u;
  wctx.result = false;

  THREAD_T waiter_thread;
#ifdef _WIN32
  unsigned int waiter_tid = 0u;
  THREAD_CREATE(waiter_thread, wait_connected_worker, &wctx, waiter_tid);
#else
  int const thread_rc = THREAD_CREATE(waiter_thread, wait_connected_worker, &wctx);
  CuAssertIntEquals(tc, 0, thread_rc);
#endif

  SLEEP(25);
  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);
  apx_client_connection_connected_notification(&conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);

  THREAD_JOIN(waiter_thread);
  THREAD_DESTROY(waiter_thread);

  CuAssertTrue(tc, wctx.result);
  CuAssertTrue(tc, apx_client_is_connected(client));
  CuAssertTrue(tc, apx_client_wait_connected(client, 0u));

  apx_client_disconnect(client);
  CuAssertFalse(tc, apx_client_is_connected(client));

  apx_client_delete(client);
}

static void test_apx_client_typed_port_helpers(CuTest *tc)
{
  char const *apx_def = "APX/1.3\n"
                        "N\"TypedNode\"\n"
                        "P\"PBool\"b:=false\n"
                        "P\"PI8\"c:=0\n"
                        "P\"PU8\"C:=0\n"
                        "P\"PI16\"s:=0\n"
                        "P\"PU16\"S:=0\n"
                        "P\"PI32\"l:=0\n"
                        "P\"PU32\"L:=0\n"
                        "P\"PI64\"q:=0\n"
                        "P\"PU64\"Q:=0\n"
                        "P\"PStr\"A[16*]:=\"\"\n"
                        "P\"PBytes\"B[16*]:={}\n"
                        "R\"RBool\"b:=false\n"
                        "R\"RI8\"c:=0\n"
                        "R\"RU8\"C:=0\n"
                        "R\"RI16\"s:=0\n"
                        "R\"RU16\"S:=0\n"
                        "R\"RI32\"l:=0\n"
                        "R\"RU32\"L:=0\n"
                        "R\"RI64\"q:=0\n"
                        "R\"RU64\"Q:=0\n"
                        "R\"RStr\"A[16*]:=\"\"\n"
                        "R\"RBytes\"B[16*]:={}\n";

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, apx_def));
  apx_node_instance_t *node = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node);
  apx_node_data_t *nd = apx_node_instance_get_node_data(node);
  CuAssertPtrNotNull(tc, nd);

  apx_port_instance_t *p_bool = apx_client_get_port_instance_by_name(client, "TypedNode", "PBool");
  apx_port_instance_t *p_i8 = apx_client_get_port_instance_by_name(client, "TypedNode", "PI8");
  apx_port_instance_t *p_u8 = apx_client_get_port_instance_by_name(client, "TypedNode", "PU8");
  apx_port_instance_t *p_i16 = apx_client_get_port_instance_by_name(client, "TypedNode", "PI16");
  apx_port_instance_t *p_u16 = apx_client_get_port_instance_by_name(client, "TypedNode", "PU16");
  apx_port_instance_t *p_i32 = apx_client_get_port_instance_by_name(client, "TypedNode", "PI32");
  apx_port_instance_t *p_u32 = apx_client_get_port_instance_by_name(client, "TypedNode", "PU32");
  apx_port_instance_t *p_i64 = apx_client_get_port_instance_by_name(client, "TypedNode", "PI64");
  apx_port_instance_t *p_u64 = apx_client_get_port_instance_by_name(client, "TypedNode", "PU64");
  apx_port_instance_t *p_str = apx_client_get_port_instance_by_name(client, "TypedNode", "PStr");
  apx_port_instance_t *p_bytes = apx_client_get_port_instance_by_name(client, "TypedNode", "PBytes");

  apx_port_instance_t *r_bool = apx_client_get_port_instance_by_name(client, "TypedNode", "RBool");
  apx_port_instance_t *r_i8 = apx_client_get_port_instance_by_name(client, "TypedNode", "RI8");
  apx_port_instance_t *r_u8 = apx_client_get_port_instance_by_name(client, "TypedNode", "RU8");
  apx_port_instance_t *r_i16 = apx_client_get_port_instance_by_name(client, "TypedNode", "RI16");
  apx_port_instance_t *r_u16 = apx_client_get_port_instance_by_name(client, "TypedNode", "RU16");
  apx_port_instance_t *r_i32 = apx_client_get_port_instance_by_name(client, "TypedNode", "RI32");
  apx_port_instance_t *r_u32 = apx_client_get_port_instance_by_name(client, "TypedNode", "RU32");
  apx_port_instance_t *r_i64 = apx_client_get_port_instance_by_name(client, "TypedNode", "RI64");
  apx_port_instance_t *r_u64 = apx_client_get_port_instance_by_name(client, "TypedNode", "RU64");
  apx_port_instance_t *r_str = apx_client_get_port_instance_by_name(client, "TypedNode", "RStr");
  apx_port_instance_t *r_bytes = apx_client_get_port_instance_by_name(client, "TypedNode", "RBytes");

  uint8_t const sample_bytes[4] = {0xDEu, 0xADu, 0xBEu, 0xEFu};

  /* Write all provide ports */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_bool(client, p_bool, true));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_i8(client, p_i8, -42));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_u8(client, p_u8, 200u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_i16(client, p_i16, -12345));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_u16(client, p_u16, 54321u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_i32(client, p_i32, -123456789));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_u32(client, p_u32, 3123456789u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_i64(client, p_i64, -5000000000LL));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_u64(client, p_u64, 1700000000123456789ULL));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_write_port_data_cstr(client, p_str, "G\xC3\xB6teborg"));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_write_port_data_bytes(client, p_bytes, sample_bytes, sizeof(sample_bytes)));

  /* Loopback serialized provide data buffer directly into require data buffer */
  apx_size_t const out_size = apx_node_data_provide_port_data_size(nd);
  CuAssertUIntEquals(tc, out_size, apx_node_data_require_port_data_size(nd));
  uint8_t *loopback = (uint8_t *)malloc(out_size);
  CuAssertPtrNotNull(tc, loopback);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_data_read_provide_port_data(nd, 0u, loopback, out_size));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_node_data_write_require_port_data(nd, 0u, loopback, out_size));
  free(loopback);

  /* Read back all require ports using typed helpers */
  bool v_bool = false;
  int8_t v_i8 = 0;
  uint8_t v_u8 = 0u;
  int16_t v_i16 = 0;
  uint16_t v_u16 = 0u;
  int32_t v_i32 = 0;
  uint32_t v_u32 = 0u;
  int64_t v_i64 = 0;
  uint64_t v_u64 = 0u;
  char str_buf[32];
  uint8_t byte_buf[16];
  apx_size_t byte_len = 0u;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_bool(client, r_bool, &v_bool));
  CuAssertTrue(tc, v_bool);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_i8(client, r_i8, &v_i8));
  CuAssertIntEquals(tc, -42, (int)v_i8);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_u8(client, r_u8, &v_u8));
  CuAssertUIntEquals(tc, 200u, (unsigned int)v_u8);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_i16(client, r_i16, &v_i16));
  CuAssertIntEquals(tc, -12345, (int)v_i16);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_u16(client, r_u16, &v_u16));
  CuAssertUIntEquals(tc, 54321u, (unsigned int)v_u16);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_i32(client, r_i32, &v_i32));
  CuAssertIntEquals(tc, -123456789, v_i32);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_u32(client, r_u32, &v_u32));
  CuAssertUIntEquals(tc, 3123456789u, v_u32);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_i64(client, r_i64, &v_i64));
  CuAssertTrue(tc, v_i64 == -5000000000LL);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_read_port_data_u64(client, r_u64, &v_u64));
  CuAssertTrue(tc, v_u64 == 1700000000123456789ULL);

  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_read_port_data_cstr(client, r_str, str_buf, (apx_size_t)sizeof(str_buf)));
  CuAssertStrEquals(tc, "G\xC3\xB6teborg", str_buf);

  /* Buffer-too-small check for cstr and bytes */
  char tiny_str[4];
  apx_size_t needed_len = 0u;
  CuAssertIntEquals(
    tc, APX_VALUE_LENGTH_ERROR, apx_client_read_port_data_cstr(client, r_str, tiny_str, (apx_size_t)sizeof(tiny_str)));

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data_bytes(client, r_bytes, byte_buf, (apx_size_t)sizeof(byte_buf), &byte_len));
  CuAssertUIntEquals(tc, 4u, byte_len);
  CuAssertTrue(tc, memcmp(byte_buf, sample_bytes, 4u) == 0);

  uint8_t tiny_bytes[2];
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR,
    apx_client_read_port_data_bytes(client, r_bytes, tiny_bytes, (apx_size_t)sizeof(tiny_bytes), &needed_len));
  CuAssertUIntEquals(tc, 4u, needed_len);

  /* Range error when reading 54321 into uint8_t */
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, apx_client_read_port_data_u8(client, r_u16, &v_u8));
  /* Invalid arguments */
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_read_port_data_u16(NULL, r_u16, &v_u16));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_read_port_data_u16(client, r_u16, NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_write_port_data_cstr(client, p_str, NULL));

  apx_client_delete(client);
}

typedef struct port_count_spy_tag
{
  uint32_t provide_calls;
  uint32_t require_calls;
  apx_port_instance_t *last_provide_port;
  apx_port_instance_t *last_require_port;
  apx_port_count_t last_provide_count;
  apx_port_count_t last_require_count;
} port_count_spy_t;

static void on_spy_provide_port_count(void *arg, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  port_count_spy_t *spy = (port_count_spy_t *)arg;
  spy->provide_calls++;
  spy->last_provide_port = port_instance;
  spy->last_provide_count = count;
}

static void on_spy_require_port_count(void *arg, apx_port_instance_t *port_instance, apx_port_count_t count)
{
  port_count_spy_t *spy = (port_count_spy_t *)arg;
  spy->require_calls++;
  spy->last_require_port = port_instance;
  spy->last_require_count = count;
}

static void test_apx_client_dynamic_port_counts_and_disconnect(CuTest *tc)
{
  char const *apx_def = "APX/1.3\n"
                        "N\"CountNode\"\n"
                        "P\"OutSig\"C:=0\n"
                        "R\"InSig\"C:=0\n";

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);

  port_count_spy_t spy;
  memset(&spy, 0, sizeof(spy));
  apx_client_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.provide_port_count_change = on_spy_provide_port_count;
  listener.require_port_count_change = on_spy_require_port_count;
  apx_client_register_event_listener(client, &listener);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(client, apx_def));
  apx_port_instance_t *out_port = apx_client_get_port_instance_by_name(client, "CountNode", "OutSig");
  apx_port_instance_t *in_port = apx_client_get_port_instance_by_name(client, "CountNode", "InSig");
  CuAssertPtrNotNull(tc, out_port);
  CuAssertPtrNotNull(tc, in_port);

  CuAssertUIntEquals(tc, 0u, apx_client_get_port_connection_count(client, out_port));
  CuAssertUIntEquals(tc, 0u, apx_client_get_port_connection_count(client, in_port));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);

  uint32_t const cout_addr = APX_PORT_COUNT_ADDRESS_START;
  uint32_t const cin_addr = APX_PORT_COUNT_ADDRESS_START + 0x400u;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cout_addr, "CountNode.cout", 2u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cin_addr, "CountNode.cin", 2u));
  apx_client_test_connection_run(conn);

  uint8_t count_buf[2];
  packLE(count_buf, 1u, UINT16_SIZE);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cout_addr, count_buf, 2u));
  packLE(count_buf, 2u, UINT16_SIZE);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cin_addr, count_buf, 2u));
  apx_client_test_connection_run(conn);

  CuAssertUIntEquals(tc, 1u, apx_client_get_port_connection_count(client, out_port));
  CuAssertUIntEquals(tc, 2u, apx_client_get_port_connection_count(client, in_port));
  CuAssertUIntEquals(tc, 1u, spy.provide_calls);
  CuAssertPtrEquals(tc, out_port, spy.last_provide_port);
  CuAssertUIntEquals(tc, 1u, spy.last_provide_count);
  CuAssertUIntEquals(tc, 1u, spy.require_calls);
  CuAssertPtrEquals(tc, in_port, spy.last_require_port);
  CuAssertUIntEquals(tc, 2u, spy.last_require_count);

  /* Writing the same count again must not fire duplicate notifications */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cin_addr, count_buf, 2u));
  apx_client_test_connection_run(conn);
  CuAssertUIntEquals(tc, 1u, spy.require_calls);

  /* Disconnecting must zero counts and fire drop-to-0 notifications */
  apx_client_connection_disconnected_notification(&conn->base);
  CuAssertUIntEquals(tc, 0u, apx_client_get_port_connection_count(client, out_port));
  CuAssertUIntEquals(tc, 0u, apx_client_get_port_connection_count(client, in_port));
  CuAssertUIntEquals(tc, 2u, spy.provide_calls);
  CuAssertUIntEquals(tc, 0u, spy.last_provide_count);
  CuAssertUIntEquals(tc, 2u, spy.require_calls);
  CuAssertUIntEquals(tc, 0u, spy.last_require_count);

  apx_client_delete(client);
}

static void test_apx_client_build_node_from_file(CuTest *tc)
{
  char const *apx_path = "apx_unit_test_file_node.apx";
  char const *sig_path = "apx_unit_test_file_node.sig";
  char const *apx_content = "APX/1.3\n"
                            "N\"FileLoadedNode\"\n"
                            "P\"Heartbeat\"L:=0\n";

  FILE *f = fopen(apx_path, "wb");
  CuAssertPtrNotNull(tc, f);
  CuAssertUIntEquals(
    tc, (unsigned int)strlen(apx_content), (unsigned int)fwrite(apx_content, 1u, strlen(apx_content), f));
  fclose(f);
  (void)remove(sig_path);

  /* Load unsigned node from file */
  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_build_node_from_file(NULL, apx_path));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_client_build_node_from_file(client, NULL));
  CuAssertIntEquals(tc, APX_FILE_NOT_FOUND_ERROR, apx_client_build_node_from_file(client, "nonexistent_apx_12345.apx"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node_from_file(client, apx_path));

  apx_node_instance_t *node = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "FileLoadedNode", apx_node_instance_get_name(node));
  CuAssertIntEquals(tc, RMF_SIGNATURE_TYPE_NONE, (int)node->signature_type);
  apx_client_delete(client);

  /* Create adjacent 64-byte .sig file and reload */
  uint8_t dummy_sig[RMF_SIGNATURE_SIZE_ECDSA_P256];
  for (size_t i = 0u; i < sizeof(dummy_sig); ++i)
  {
    dummy_sig[i] = (uint8_t)(i + 1u);
  }
  f = fopen(sig_path, "wb");
  CuAssertPtrNotNull(tc, f);
  CuAssertUIntEquals(tc, (unsigned int)sizeof(dummy_sig), (unsigned int)fwrite(dummy_sig, 1u, sizeof(dummy_sig), f));
  fclose(f);

  client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node_from_file(client, apx_path));
  node = apx_client_get_last_attached_node(client);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, (int)node->signature_type);
  CuAssertTrue(tc, memcmp(node->signature_data, dummy_sig, sizeof(dummy_sig)) == 0);
  apx_client_delete(client);

  (void)remove(sig_path);
  (void)remove(apx_path);
}