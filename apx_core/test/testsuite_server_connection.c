/*****************************************************************************
 * \file      testsuite_server_connection.c
 * \author    Conny Gustafsson
 * \date      2019-11-29
 * \brief     Unit tests for server connection
 *
 * Copyright (c) 2019-2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/cfg.h"
#include "apx/numheader.h"
#include "apx/server_test_connection.h"
#include "pack.h"
#include <stdio.h>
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

static void test_acknowledge_is_sent_when_greeting_is_seen(CuTest *tc);
static void test_node_instance_is_created_when_definition_file_is_seen(CuTest *tc);
static void test_file_open_request_is_sent_after_definition_file_is_seen(CuTest *tc);
static void test_file_open_request_is_sent_after_definition_file_is_seen_in_compatibility_mode(CuTest *tc);
static void test_definition_is_parsed_after_file_has_been_sent(CuTest *tc);
static void test_provide_port_data_is_requested_after_definition_file_has_been_parsed(CuTest *tc);
static void test_provide_port_data_is_received_after_request(CuTest *tc);
static void test_require_port_data_is_published_after_definition_has_been_parsed(CuTest *tc);
static void test_require_port_data_is_sent_after_file_open_request_received(CuTest *tc);
static void test_remotefile_protocol_version_is_parsed_from_greeting_header(CuTest *tc);
static void test_message_format_is_parsed_from_greeting_header(CuTest *tc);
static void test_legacy_greeting_without_headers_is_accepted(CuTest *tc);
static void test_legacy_num_header_format_is_parsed_from_greeting_header(CuTest *tc);
static void test_legacy_greeting_rejects_message_size(CuTest *tc);
static void test_greeting_rejects_invalid_message_format(CuTest *tc);
static void test_greeting_accepts_16bit_message_format(CuTest *tc);
static void test_numheader16_multibyte_rx_and_tx(CuTest *tc);
static void test_greeting_rejects_connection_type_header(CuTest *tc);
static void test_accept_header_is_sent_when_new_greeting_format_is_seen(CuTest *tc);
static void test_msg_size_hint_returned_for_partial_message(CuTest *tc);
static void test_oversized_greeting_and_message_rejected(CuTest *tc);
static void test_port_count_files_published_for_apx13_node(CuTest *tc);
static void test_server_files_wait_when_provide_file_published_after_definition(CuTest *tc);
static void test_incomplete_initial_provide_data_sends_nack(CuTest *tc);
static void test_incomplete_initial_definition_write_sends_nack(CuTest *tc);
static void test_queued_port_definition_sends_nack(CuTest *tc);
static void test_mid_definition_provide_file_not_opened_before_definition_parsed(CuTest *tc);
static void assert_nack_packet(
  CuTest *tc, adt_bytearray_t const *packet, apx_error_t expected_error, char const *expected_name);


//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_server_connection(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_acknowledge_is_sent_when_greeting_is_seen);
  SUITE_ADD_TEST(suite, test_node_instance_is_created_when_definition_file_is_seen);
  SUITE_ADD_TEST(suite, test_file_open_request_is_sent_after_definition_file_is_seen);
  SUITE_ADD_TEST(suite, test_file_open_request_is_sent_after_definition_file_is_seen_in_compatibility_mode);
  SUITE_ADD_TEST(suite, test_definition_is_parsed_after_file_has_been_sent);
  SUITE_ADD_TEST(suite, test_provide_port_data_is_requested_after_definition_file_has_been_parsed);
  SUITE_ADD_TEST(suite, test_provide_port_data_is_received_after_request);
  SUITE_ADD_TEST(suite, test_require_port_data_is_published_after_definition_has_been_parsed);
  SUITE_ADD_TEST(suite, test_require_port_data_is_sent_after_file_open_request_received);
  SUITE_ADD_TEST(suite, test_remotefile_protocol_version_is_parsed_from_greeting_header);
  SUITE_ADD_TEST(suite, test_message_format_is_parsed_from_greeting_header);
  SUITE_ADD_TEST(suite, test_legacy_greeting_without_headers_is_accepted);
  SUITE_ADD_TEST(suite, test_legacy_num_header_format_is_parsed_from_greeting_header);
  SUITE_ADD_TEST(suite, test_legacy_greeting_rejects_message_size);
  SUITE_ADD_TEST(suite, test_greeting_rejects_invalid_message_format);
  SUITE_ADD_TEST(suite, test_greeting_accepts_16bit_message_format);
  SUITE_ADD_TEST(suite, test_numheader16_multibyte_rx_and_tx);
  SUITE_ADD_TEST(suite, test_greeting_rejects_connection_type_header);
  SUITE_ADD_TEST(suite, test_accept_header_is_sent_when_new_greeting_format_is_seen);
  SUITE_ADD_TEST(suite, test_msg_size_hint_returned_for_partial_message);
  SUITE_ADD_TEST(suite, test_oversized_greeting_and_message_rejected);
  SUITE_ADD_TEST(suite, test_port_count_files_published_for_apx13_node);
  SUITE_ADD_TEST(suite, test_server_files_wait_when_provide_file_published_after_definition);
  SUITE_ADD_TEST(suite, test_incomplete_initial_provide_data_sends_nack);
  SUITE_ADD_TEST(suite, test_incomplete_initial_definition_write_sends_nack);
  SUITE_ADD_TEST(suite, test_queued_port_definition_sends_nack);
  SUITE_ADD_TEST(suite, test_mid_definition_provide_file_not_opened_before_definition_parsed);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void test_acknowledge_is_sent_when_greeting_is_seen(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  uint8_t actual[13];
  uint8_t expected[13] = {
      // message size
    12,
      // write address
    0xBFu,
    0xFFu,
    0xFCu,
    0x00u,
      // command type
    (uint8_t)RMF_CMD_ACCEPT_HEADER,
    0u,
    0u,
    0u,
    0xFFu,
    0xFFu,
    0xFFu,
    0xFFu,
  };
  memset(actual, 0, sizeof(actual));
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, (int)sizeof(actual), adt_bytearray_length(packet)); // Should contain acknowledge message
  memcpy(actual, adt_bytearray_data(packet), sizeof(actual));
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, sizeof(actual)));

  apx_server_test_connection_delete(connection);
}

static void test_node_instance_is_created_when_definition_file_is_seen(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  apx_node_manager_t *node_manager;
  adt_bytearray_t *packet;
  int const acknowledge_size = 13;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  CuAssertIntEquals(tc, 0, apx_node_manager_length(node_manager));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  CuAssertIntEquals(tc, 1, apx_node_manager_length(node_manager));
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrNotNull(tc, node_instance);
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertPtrNotNull(tc, apx_node_data_get_definition_data(node_data));
  CuAssertIntEquals(tc, RMF_DIGEST_TYPE_NONE, apx_node_data_get_checksum_type(node_data));
  apx_server_test_connection_delete(connection);
}

static void test_file_open_request_is_sent_after_definition_file_is_seen(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  uint8_t actual[13];
  uint8_t expected[13] = {
         // message size
    12,
         // write address
    0xBFu,
    0xFFu,
    0xFCu,
    0x00u,
         // command type
    (uint8_t)RMF_CMD_OPEN_FILE_MSG,
    0u,
    0u,
    0u,
         // address
    0u,
    0u,
    0u,
    4u,
  };
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  memcpy(actual, adt_bytearray_data(packet), open_request_size);
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, open_request_size));
  apx_server_test_connection_delete(connection);
}

static void test_file_open_request_is_sent_after_definition_file_is_seen_in_compatibility_mode(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  int const acknowledge_size = 9;
  int const open_request_size = 13;
  uint8_t actual[13];
  uint8_t expected[13] = {
      // message size
    12,
      // write address
    0xBFu,
    0xFFu,
    0xFCu,
    0x00u,
      // command type
    (uint8_t)RMF_CMD_OPEN_FILE_MSG,
    0u,
    0u,
    0u,
      // address
    0u,
    0u,
    0u,
    4u,
  };
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_enable_compatibility_mode(connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_0);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  memcpy(actual, adt_bytearray_data(packet), open_request_size);
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, open_request_size));
  apx_server_test_connection_delete(connection);
}

static void test_definition_is_parsed_after_file_has_been_sent(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;

  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  apx_server_test_connection_run(connection);
  apx_server_test_connection_delete(connection);
}

static void test_provide_port_data_is_requested_after_definition_file_has_been_parsed(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const provide_port_data_size = 2u;
  uint8_t actual[13];
  uint8_t expected[13] = {
      // message size
    12,
      // write address
    0xBFu,
    0xFFu,
    0xFCu,
    0x00u,
      // command type
    (uint8_t)RMF_CMD_OPEN_FILE_MSG,
    0u,
    0u,
    0u,
      // address
    0u,
    0u,
    0u,
    0u,
  };


  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"RequirePort1\"C(0,3):=3\n"
                         "P\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_PORT_DATA_ADDRESS_START, "TestNode1.out", provide_port_data_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  memcpy(actual, adt_bytearray_data(packet), open_request_size);
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, open_request_size));
  apx_server_test_connection_delete(connection);
}

static void test_provide_port_data_is_received_after_request(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const provide_port_data_size = 2u;
  uint8_t provide_port_data[2] = {1u, 2u};

  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"RequirePort1\"C(0,3):=3\n"
                         "P\"RequirePort2\"C(0,7):=7\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_PORT_DATA_ADDRESS_START, "TestNode1.out", provide_port_data_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, provide_port_data_size));
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(node_instance));
  apx_server_test_connection_delete(connection);
}

static void test_require_port_data_is_published_after_definition_has_been_parsed(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const require_port_data_size = 2u;
  int const file_info_publish_size = 66;
  uint8_t actual[66];
  uint8_t expected[66] = {      // message size
    65,
      // write address
    0xBFu, 0xFFu, 0xFCu, 0x00u,
      // command type
    (uint8_t)RMF_CMD_PUBLISH_FILE_MSG, 0u, 0u, 0u,
      // address
    0u, 0u, 0u, 0u,
      // FileSize (U32LE)
    (uint8_t)require_port_data_size, 0u, 0u, 0u,
      // FileType (U16LE)
    (uint8_t)RMF_FILE_TYPE_FIXED, 0u,
      // DigestType (U16LE)
    (uint8_t)RMF_DIGEST_TYPE_NONE, 0u,
      // DigestData U8[32]
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u,
      // FileName (Null-terminated string)
    'T', 'e', 's', 't', 'N', 'o', 'd', 'e', '1', '.', 'i', 'n', '\0'};


  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";
  memset(actual, 0, sizeof(actual));
  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, file_info_publish_size, adt_bytearray_length(packet)); // Should be a file info struct
  memcpy(actual, adt_bytearray_data(packet), file_info_publish_size);
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, file_info_publish_size));
  apx_server_test_connection_delete(connection);
}

static void test_require_port_data_is_sent_after_file_open_request_received(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const file_info_publish_size = 66;
  int const data_write_size = 5;
  uint8_t actual[5];
  uint8_t expected[5] = {   // Size
    4u,
   // Address
    0u, 0u,
   // Data
    3u, 7u};


  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"RequirePort1\"C(0,3):=3\n"
                         "R\"RequirePort2\"C(0,7):=7\n";

  memset(actual, 0, sizeof(actual));
  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(connection);
  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  apx_node_data_t const *node_data = apx_node_instance_get_const_node_data(node_instance);
  CuAssertPtrNotNull(tc, node_data);
  CuAssertUIntEquals(tc, definition_size, apx_node_data_definition_data_size(node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, file_info_publish_size, adt_bytearray_length(packet)); // Should be a file info struct
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST, apx_node_instance_get_require_port_data_state(node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(connection, "TestNode1.in"));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_require_port_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, data_write_size, adt_bytearray_length(packet)); // This is the require port data
  memcpy(actual, adt_bytearray_data(packet), data_write_size);
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, data_write_size));
  apx_server_test_connection_delete(connection);
}

static void test_remotefile_protocol_version_is_parsed_from_greeting_header(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  char const *greeting = "RMFP/1.1\n\n";
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greeting));
  apx_server_test_connection_run(connection);
  CuAssertUIntEquals(tc, RMF_PROTOCOL_VERSION_ID_1_1, apx_server_test_connection_get_rmf_proto_id(connection));

  apx_server_test_connection_delete(connection);
}

static void test_message_format_is_parsed_from_greeting_header(CuTest *tc)
{
  char const *const attributes[] = {"Message-Size", "NumHeader-Format"};
  char const *const separators[] = {"", " "};
  uint32_t const connection_id = 42u;

  for (size_t i = 0u; i < sizeof(attributes) / sizeof(attributes[0]); i++)
  {
    for (size_t k = 0u; k < sizeof(separators) / sizeof(separators[0]); k++)
    {
      char greeting[RMF_GREETING_MAX_LEN];
      snprintf(greeting, sizeof(greeting), "RMFP/1.1\n%s:%s32\n\n", attributes[i], separators[k]);
      apx_server_test_connection_t *connection = apx_server_test_connection_new();
      CuAssertPtrNotNull(tc, connection);
      apx_server_test_connection_set_connection_id(connection, connection_id);
      apx_connection_base_start(&connection->base.base);
      CuAssertUIntEquals(
        tc, APX_NO_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greeting));
      CuAssertUIntEquals(tc, RMF_PROTOCOL_VERSION_ID_1_1, apx_server_test_connection_get_rmf_proto_id(connection));
      CuAssertUIntEquals(tc, UINT32_SIZE, apx_server_test_connection_get_num_header_size(connection));
      apx_server_test_connection_run(connection);
      CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
      adt_bytearray_t *packet = apx_server_test_connection_get_log_packet(connection, 0);
      CuAssertPtrNotNull(tc, packet);
      CuAssertIntEquals(tc, 13, adt_bytearray_length(packet));
      uint8_t const *data = adt_bytearray_const_data(packet);
      CuAssertUIntEquals(tc, RMF_CMD_ACCEPT_HEADER, unpackLE(data + 5u, UINT32_SIZE));
      CuAssertUIntEquals(tc, connection_id, unpackLE(data + 9u, UINT32_SIZE));
      apx_server_test_connection_delete(connection);
    }
  }
}

static void test_legacy_greeting_without_headers_is_accepted(CuTest *tc)
{
  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  adt_bytearray_t *packet;
  CuAssertPtrNotNull(tc, connection);
  CuAssertUIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, "RMFP/1.0\n\n"));
  CuAssertUIntEquals(tc, RMF_PROTOCOL_VERSION_ID_1_0, apx_server_test_connection_get_rmf_proto_id(connection));
  CuAssertUIntEquals(tc, UINT32_SIZE, apx_server_test_connection_get_num_header_size(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, 9, adt_bytearray_length(packet));
  apx_server_test_connection_delete(connection);
}

static void test_legacy_num_header_format_is_parsed_from_greeting_header(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  char const *greeting = "RMFP/1.0\n"
                         "NumHeader-Format:32\n"
                         "\n";
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greeting));
  apx_server_test_connection_run(connection);
  CuAssertUIntEquals(tc, RMF_PROTOCOL_VERSION_ID_1_0, apx_server_test_connection_get_rmf_proto_id(connection));
  CuAssertUIntEquals(tc, UINT32_SIZE, apx_server_test_connection_get_num_header_size(connection));

  apx_server_test_connection_delete(connection);
}

static void test_legacy_greeting_rejects_message_size(CuTest *tc)
{
  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertUIntEquals(tc, APX_INVALID_HEADER_ERROR,
    apx_server_test_connection_send_custom_greeting_header(connection, "RMFP/1.0\nMessage-Size: 32\n\n"));
  CuAssertUIntEquals(tc, APX_INVALID_HEADER_ERROR, apx_server_test_connection_get_last_error(connection));
  apx_server_test_connection_delete(connection);
}

static void test_greeting_rejects_invalid_message_format(CuTest *tc)
{
  char const *const attributes[] = {"Message-Size", "NumHeader-Format"};
  char const *const values[] = {"", "8", "64", "invalid"};
  for (size_t i = 0u; i < sizeof(attributes) / sizeof(attributes[0]); i++)
  {
    for (size_t j = 0u; j < sizeof(values) / sizeof(values[0]); j++)
    {
      char greeting[RMF_GREETING_MAX_LEN];
      snprintf(greeting, sizeof(greeting), "RMFP/1.1\n%s: %s\n\n", attributes[i], values[j]);
      apx_server_test_connection_t *connection = apx_server_test_connection_new();
      CuAssertPtrNotNull(tc, connection);
      CuAssertUIntEquals(
        tc, APX_INVALID_HEADER_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greeting));
      CuAssertUIntEquals(tc, APX_INVALID_HEADER_ERROR, apx_server_test_connection_get_last_error(connection));
      CuAssertIntEquals(tc, 0, apx_server_test_connection_log_length(connection));
      apx_server_test_connection_delete(connection);
    }
  }
}

static void test_greeting_accepts_16bit_message_format(CuTest *tc)
{
  char const *const greetings[] = {
    "RMFP/1.1\nMessage-Size: 16\n\n",
    "RMFP/1.1\nMessage-Size:16\n\n",
    "RMFP/1.1\nNumHeader-Format: 16\n\n",
    "RMFP/1.1\nNumHeader-Format:16\n\n",
    "RMFP/1.0\nNumHeader-Format: 16\n\n",
    "RMFP/1.0\nNumHeader-Format:16\n\n",
  };
  for (size_t i = 0u; i < sizeof(greetings) / sizeof(greetings[0]); i++)
  {
    apx_server_test_connection_t *connection = apx_server_test_connection_new();
    CuAssertPtrNotNull(tc, connection);
    apx_connection_base_start(&connection->base.base);
    CuAssertUIntEquals(
      tc, APX_NO_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greetings[i]));
    CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_get_last_error(connection));
    CuAssertUIntEquals(tc, UINT16_SIZE, apx_server_test_connection_get_num_header_size(connection));
    CuAssertIntEquals(tc, APX_CONNECTION_STATE_ACCEPTED, apx_server_connection_get_connection_state(&connection->base));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
    apx_server_test_connection_delete(connection);
  }
}

static void test_numheader16_multibyte_rx_and_tx(CuTest *tc)
{
  /* Build a >127-byte APX definition to exercise 2-byte NumHeader16 on RX and TX */
  static char const apx_def[] = "APX/1.3\n"
                                "N\"Nh16Node\"\n"
                                "R\"LargeInput\"B[200]\n"
                                "R\"ExtraSignalOne\"L:=0\n"
                                "R\"ExtraSignalTwo\"L:=0\n"
                                "R\"ExtraSignalThree\"L:=0\n"
                                "R\"ExtraSignalFour\"L:=0\n"
                                "P\"OutputVal\"L:=0\n";
  apx_size_t const def_len = (apx_size_t)(sizeof(apx_def) - 1u);
  CuAssertTrue(tc, def_len > NUMHEADER16_MAX_NUM_SHORT);

  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_connection_base_start(&connection->base.base);
  CuAssertUIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_send_custom_greeting_header(connection, "RMFP/1.1\nMessage-Size: 16\n\n"));
  CuAssertUIntEquals(tc, UINT16_SIZE, apx_server_test_connection_get_num_header_size(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
  apx_server_test_connection_clear_log(connection);

  /* Send PUBLISH_FILE for Nh16Node.apx framed with NumHeader16 */
  {
    rmf_file_info_t file_info;
    uint8_t cmd_buf[128];
    uint8_t frame[160];
    apx_size_t parse_len = 0u;

    rmf_file_info_create(&file_info, APX_DEFINITION_ADDRESS_START, def_len, "Nh16Node.apx", RMF_FILE_TYPE_FIXED,
      RMF_DIGEST_TYPE_NONE, NULL);
    apx_size_t const cmd_len = rmf_encode_publish_file_cmd(cmd_buf, sizeof(cmd_buf), &file_info);
    rmf_file_info_destroy(&file_info);
    CuAssertTrue(tc, cmd_len > 0u);

    apx_size_t const addr_len = rmf_needed_encoding_size(RMF_CMD_AREA_START_ADDRESS);
    int32_t const nh_len = numheader_encode16(frame, (int32_t)sizeof(frame), (uint16_t)(addr_len + cmd_len));
    CuAssertTrue(tc, nh_len > 0);
    CuAssertUIntEquals(tc, addr_len,
      rmf_address_encode(frame + nh_len, sizeof(frame) - (apx_size_t)nh_len, RMF_CMD_AREA_START_ADDRESS, false));
    memcpy(frame + nh_len + addr_len, cmd_buf, cmd_len);
    apx_size_t const total_len = (apx_size_t)nh_len + addr_len + cmd_len;

    CuAssertIntEquals(
      tc, 0, apx_server_connection_on_data_received(&connection->base, frame, total_len, &parse_len, NULL));
    CuAssertUIntEquals(tc, total_len, parse_len);
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection)); /* OPEN_FILE(0x4000000) */
    apx_server_test_connection_clear_log(connection);
  }

  /* Send >127-byte .apx file content framed with 2-byte NumHeader16 */
  {
    uint8_t frame[512];
    apx_size_t const addr_len = rmf_needed_encoding_size(APX_DEFINITION_ADDRESS_START);
    uint16_t const payload_len = (uint16_t)(addr_len + def_len);
    int32_t const nh_len = numheader_encode16(frame, (int32_t)sizeof(frame), payload_len);
    apx_size_t parse_len = 0u;

    CuAssertIntEquals(tc, (int)NUMHEADER16_LONG_SIZE, nh_len); /* Strictly 2-byte NumHeader16! */
    CuAssertUIntEquals(tc, addr_len,
      rmf_address_encode(frame + nh_len, sizeof(frame) - (apx_size_t)nh_len, APX_DEFINITION_ADDRESS_START, false));
    memcpy(frame + nh_len + addr_len, (uint8_t const *)apx_def, def_len);
    apx_size_t const total_len = (apx_size_t)nh_len + addr_len + def_len;

    CuAssertIntEquals(
      tc, 0, apx_server_connection_on_data_received(&connection->base, frame, total_len, &parse_len, NULL));
    CuAssertUIntEquals(tc, total_len, parse_len);
    apx_server_test_connection_run(connection);
  }

  /* Server published Nh16Node.in (200 bytes) + .cin + .cout; open Nh16Node.in (at address 0) and verify server TX uses
   * 2-byte NumHeader16! */
  apx_server_test_connection_clear_log(connection);
  {
    uint8_t cmd_buf[16];
    uint8_t frame[32];
    apx_size_t const cmd_len = rmf_encode_open_file_cmd(cmd_buf, sizeof(cmd_buf), APX_PORT_DATA_ADDRESS_START);
    apx_size_t const addr_len = rmf_needed_encoding_size(RMF_CMD_AREA_START_ADDRESS);
    int32_t const nh_len = numheader_encode16(frame, (int32_t)sizeof(frame), (uint16_t)(addr_len + cmd_len));
    apx_size_t parse_len = 0u;

    CuAssertTrue(tc, nh_len > 0);
    CuAssertUIntEquals(tc, addr_len,
      rmf_address_encode(frame + nh_len, sizeof(frame) - (apx_size_t)nh_len, RMF_CMD_AREA_START_ADDRESS, false));
    memcpy(frame + nh_len + addr_len, cmd_buf, cmd_len);
    apx_size_t const total_len = (apx_size_t)nh_len + addr_len + cmd_len;

    CuAssertIntEquals(
      tc, 0, apx_server_connection_on_data_received(&connection->base, frame, total_len, &parse_len, NULL));
    CuAssertUIntEquals(tc, total_len, parse_len);
    apx_server_test_connection_run(connection);

    CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
    adt_bytearray_t *packet = apx_server_test_connection_get_log_packet(connection, 0);
    CuAssertPtrNotNull(tc, packet);
    uint8_t const *pkt_data = adt_bytearray_const_data(packet);
    uint32_t const pkt_len = adt_bytearray_length(packet);
    uint16_t decoded_len16 = 0u;
    uint8_t const *after_nh = numheader_decode16(pkt_data, pkt_data + pkt_len, &decoded_len16);
    CuAssertPtrNotNull(tc, after_nh);
    /* Must use 2-byte NumHeader16 (NOT 4-byte NumHeader32) for 218-byte payload (2-byte addr + 216-byte .in)! */
    CuAssertIntEquals(tc, (int)NUMHEADER16_LONG_SIZE, (int)(after_nh - pkt_data));
    CuAssertUIntEquals(tc, 218u, decoded_len16);
    CuAssertUIntEquals(tc, 220u, pkt_len);
  }

  apx_server_test_connection_delete(connection);
}

static void test_greeting_rejects_connection_type_header(CuTest *tc)
{
  char const *greetings[] = {
    "RMFP/1.1\nConnection-Type: Default\n\n",
    "RMFP/1.1\nConnection-Type: Monitor\n\n",
    "RMFP/1.1\nConnection-Type: Event\n\n",
  };
  for (size_t i = 0u; i < sizeof(greetings) / sizeof(greetings[0]); i++)
  {
    apx_server_test_connection_t *connection = apx_server_test_connection_new();
    CuAssertPtrNotNull(tc, connection);
    CuAssertUIntEquals(
      tc, APX_INVALID_HEADER_ERROR, apx_server_test_connection_send_custom_greeting_header(connection, greetings[i]));
    CuAssertUIntEquals(tc, APX_INVALID_HEADER_ERROR, apx_server_test_connection_get_last_error(connection));
    CuAssertUIntEquals(tc, APX_CONNECTION_TYPE_DEFAULT, apx_server_test_connection_get_connection_type(connection));
    CuAssertTrue(tc, apx_server_connection_get_connection_state(&connection->base) != APX_CONNECTION_STATE_ACCEPTED);
    apx_server_test_connection_delete(connection);
  }
}

static void test_accept_header_is_sent_when_new_greeting_format_is_seen(CuTest *tc)
{
  uint32_t const connection_id = 0u;
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet;
  uint8_t actual[13];
  uint8_t expected[13] = {
    // message size
    12,
    // write address
    0xBFu,
    0xFFu,
    0xFCu,
    0x00u,
    // command type
    (uint8_t)RMF_CMD_ACCEPT_HEADER,
    0u,
    0u,
    0u,
    // connection id
    0x00u,
    0x00u,
    0x00u,
    0x00u,
  };
  memset(actual, 0, sizeof(actual));
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_test_connection_set_connection_id(connection, connection_id);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  apx_connection_base_start((apx_connection_base_t *)connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, (int)sizeof(actual), adt_bytearray_length(packet)); // Should contain acknowledge message
  memcpy(actual, adt_bytearray_data(packet), sizeof(actual));
  CuAssertIntEquals(tc, 0, memcmp(actual, expected, sizeof(actual)));

  apx_server_test_connection_delete(connection);
}

static void test_msg_size_hint_returned_for_partial_message(CuTest *tc)
{
  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_connection_base_start((apx_connection_base_t *)connection);

  /* Pre-handshake: partial greeting within APX_MAX_GREETING_SIZE returns msg_size_hint */
  uint8_t greeting_buf[16];
  memset(greeting_buf, 'A', sizeof(greeting_buf));
  uint32_t const expected_greeting_size = 64u;
  int32_t const greeting_hdr_size =
    numheader_encode32(greeting_buf, (int32_t)sizeof(greeting_buf), expected_greeting_size);
  CuAssertTrue(tc, greeting_hdr_size > 0);
  apx_size_t parse_len = 0u;
  apx_size_t msg_size_hint = 0u;
  int result = apx_server_connection_on_data_received(&connection->base, greeting_buf, 5u, &parse_len, &msg_size_hint);
  CuAssertIntEquals(tc, 0, result);
  CuAssertUIntEquals(tc, 0u, parse_len);
  CuAssertUIntEquals(tc, (apx_size_t)greeting_hdr_size + expected_greeting_size, msg_size_hint);

  /* Complete greeting handshake, then verify partial post-handshake message returns msg_size_hint */
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

  uint8_t buffer[16];
  memset(buffer, 0, sizeof(buffer));
  uint32_t expected_payload_size = 1000u;
  int32_t header_size = numheader_encode32(buffer, (int32_t)sizeof(buffer), expected_payload_size);
  CuAssertTrue(tc, header_size > 0);
  apx_size_t total_expected = (apx_size_t)header_size + expected_payload_size;

  parse_len = 0u;
  msg_size_hint = 0u;

  /* Provide only 10 bytes (header + partial payload) */
  result = apx_server_connection_on_data_received(&connection->base, buffer, 10u, &parse_len, &msg_size_hint);
  CuAssertIntEquals(tc, 0, result);
  CuAssertUIntEquals(tc, 0u, parse_len);
  CuAssertUIntEquals(tc, total_expected, msg_size_hint);

  apx_server_test_connection_delete(connection);
}

static void test_oversized_greeting_and_message_rejected(CuTest *tc)
{
  uint8_t buf[16];
  apx_size_t parse_len = 0u;
  apx_size_t msg_size_hint = 0u;

  /* 1. Empty 0-byte greeting is rejected cleanly without crashing */
  apx_server_test_connection_t *conn = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_connection_base_start((apx_connection_base_t *)conn);
  buf[0] = 0u;
  CuAssertIntEquals(tc, -1, apx_server_connection_on_data_received(&conn->base, buf, 1u, &parse_len, &msg_size_hint));
  CuAssertIntEquals(tc, APX_INVALID_HEADER_ERROR, apx_server_connection_get_last_error(&conn->base));
  CuAssertUIntEquals(tc, 0u, msg_size_hint);
  apx_server_test_connection_delete(conn);

  /* 2. Greeting exceeding APX_MAX_GREETING_SIZE (and bogus 0x7FFFFFFF header) rejected before msg_size_hint */
  uint32_t const bad_greeting_sizes[2] = {(uint32_t)APX_MAX_GREETING_SIZE + 1u, NUMHEADER32_MAX_NUM_LONG};
  for (size_t i = 0u; i < 2u; i++)
  {
    conn = apx_server_test_connection_new();
    CuAssertPtrNotNull(tc, conn);
    apx_connection_base_start((apx_connection_base_t *)conn);
    memset(buf, 0, sizeof(buf));
    int32_t const hdr_len = numheader_encode32(buf, (int32_t)sizeof(buf), bad_greeting_sizes[i]);
    CuAssertIntEquals(tc, 4, hdr_len);
    parse_len = 99u;
    msg_size_hint = 99u;
    CuAssertIntEquals(tc, -1,
      apx_server_connection_on_data_received(&conn->base, buf, (apx_size_t)hdr_len, &parse_len, &msg_size_hint));
    CuAssertIntEquals(tc, APX_MSG_TOO_LARGE_ERROR, apx_server_connection_get_last_error(&conn->base));
    CuAssertUIntEquals(tc, 0u, msg_size_hint);
    apx_server_test_connection_delete(conn);
  }

  /* 3. Post-handshake: exact APX_MAX_MESSAGE_SIZE partial frame is permitted */
  conn = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_connection_base_start((apx_connection_base_t *)conn);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(conn));
  apx_server_test_connection_run(conn);
  memset(buf, 0, sizeof(buf));
  int32_t hdr_len = numheader_encode32(buf, (int32_t)sizeof(buf), (uint32_t)APX_MAX_MESSAGE_SIZE);
  CuAssertIntEquals(tc, 4, hdr_len);
  parse_len = 99u;
  msg_size_hint = 0u;
  CuAssertIntEquals(
    tc, 0, apx_server_connection_on_data_received(&conn->base, buf, (apx_size_t)hdr_len, &parse_len, &msg_size_hint));
  CuAssertUIntEquals(tc, 0u, parse_len);
  CuAssertUIntEquals(tc, (apx_size_t)hdr_len + (apx_size_t)APX_MAX_MESSAGE_SIZE, msg_size_hint);

  /* 4. Post-handshake: message exceeding APX_MAX_MESSAGE_SIZE (and 0x7FFFFFFF) rejected with msg_size_hint == 0 */
  uint32_t const bad_msg_sizes[2] = {(uint32_t)APX_MAX_MESSAGE_SIZE + 1u, NUMHEADER32_MAX_NUM_LONG};
  for (size_t i = 0u; i < 2u; i++)
  {
    memset(buf, 0, sizeof(buf));
    hdr_len = numheader_encode32(buf, (int32_t)sizeof(buf), bad_msg_sizes[i]);
    CuAssertIntEquals(tc, 4, hdr_len);
    parse_len = 99u;
    msg_size_hint = 99u;
    CuAssertIntEquals(tc, -1,
      apx_server_connection_on_data_received(&conn->base, buf, (apx_size_t)hdr_len, &parse_len, &msg_size_hint));
    CuAssertIntEquals(tc, APX_MSG_TOO_LARGE_ERROR, apx_server_connection_get_last_error(&conn->base));
    CuAssertUIntEquals(tc, 0u, msg_size_hint);
  }
  apx_server_test_connection_delete(conn);
}

static void test_port_count_files_published_for_apx13_node(CuTest *tc)
{
  apx_server_test_connection_t *connection;
  apx_node_manager_t *node_manager;
  int const acknowledge_size = 13;
  int const open_request_size = 13;

  char const *apx_text = "APX/1.3\n"
                         "N\"TestNode13\"\n"
                         "P\"ProvidePort1\"C:=0\n"
                         "R\"RequirePort1\"C:=0\n";

  apx_size_t definition_size = (apx_size_t)strlen(apx_text);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  adt_bytearray_t *packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet));
  apx_server_test_connection_clear_log(connection);

  // Publish provide port data file and definition file from client
  uint8_t const provide_port_data[1] = {0u};
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(connection, APX_PORT_DATA_ADDRESS_START, "TestNode13.out", 1u));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode13.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet));
  apx_server_test_connection_clear_log(connection);

  // Client writes APX/1.3 definition data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  // Server sends open request for TestNode13.out
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet));
  apx_server_test_connection_clear_log(connection);

  // Client writes initial provide port data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, 1u));
  apx_server_test_connection_run(connection);

  // Verify server announces both .cout and .cin before .in
  rmf_file_info_t announced_file_info;
  rmf_file_info_create(&announced_file_info, 0, 0, NULL, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_NONE, NULL);
  int announce_count = 0;
  for (int32_t i = 0; i < apx_server_test_connection_log_length(connection); ++i)
  {
    adt_bytearray_t *log_packet = apx_server_test_connection_get_log_packet(connection, i);
    CuAssertPtrNotNull(tc, log_packet);
    uint8_t const *p_data = adt_bytearray_const_data(log_packet);
    int p_len = (int)adt_bytearray_length(log_packet);
    while (p_len > 0)
    {
      uint32_t msg_len = 0;
      uint8_t const *next = numheader_decode32(p_data, p_data + p_len, &msg_len);
      CuAssertPtrNotNull(tc, next);
      p_len -= (int)(next - p_data);
      p_data = next;
      CuAssertTrue(tc, p_len >= (int)msg_len);

      uint32_t decoded_address = 0;
      bool more_bit = false;
      apx_size_t h_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_address, &more_bit);
      CuAssertTrue(tc, h_size > 0);
      CuAssertUIntEquals(tc, RMF_CMD_AREA_START_ADDRESS, decoded_address);

      CuAssertTrue(
        tc, rmf_decode_publish_file_cmd(p_data + h_size, (apx_size_t)(msg_len - h_size), &announced_file_info) > 0);
      if (announce_count == 0)
      {
        CuAssertTrue(tc, rmf_file_info_name_ends_with(&announced_file_info, ".cout"));
      }
      else if (announce_count == 1)
      {
        CuAssertTrue(tc, rmf_file_info_name_ends_with(&announced_file_info, ".cin"));
      }
      else if (announce_count == 2)
      {
        CuAssertTrue(tc, rmf_file_info_name_ends_with(&announced_file_info, ".in"));
      }
      announce_count++;
      p_data += msg_len;
      p_len -= (int)msg_len;
    }
  }
  CuAssertIntEquals(tc, 3, announce_count);
  rmf_file_info_destroy(&announced_file_info);

  node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode13");
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(tc, 1, apx_node_instance_get_major_version(node_instance));
  CuAssertIntEquals(tc, 3, apx_node_instance_get_minor_version(node_instance));

  apx_file_t *cout_file = apx_node_instance_get_provide_port_count_file(node_instance);
  CuAssertPtrNotNull(tc, cout_file);
  CuAssertStrEquals(tc, "TestNode13.cout", apx_file_get_name(cout_file));
  CuAssertUIntEquals(tc, 2u, apx_file_get_size(cout_file));

  apx_file_t *cin_file = apx_node_instance_get_require_port_count_file(node_instance);
  CuAssertPtrNotNull(tc, cin_file);
  CuAssertStrEquals(tc, "TestNode13.cin", apx_file_get_name(cin_file));
  CuAssertUIntEquals(tc, 2u, apx_file_get_size(cin_file));

  // Open .cout and verify server marks file open
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(connection, "TestNode13.cout"));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertTrue(tc, apx_file_is_open(cout_file));

  // Open .cin and verify server marks file open
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(connection, "TestNode13.cin"));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertTrue(tc, apx_file_is_open(cin_file));

  apx_server_test_connection_delete(connection);
}

static apx_server_test_connection_t *create_greeted_test_connection(CuTest *tc)
{
  int const acknowledge_size = 13;
  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  adt_bytearray_t *packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet));
  apx_server_test_connection_clear_log(connection);
  return connection;
}

static void test_server_files_wait_when_provide_file_published_after_definition(CuTest *tc)
{
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"Out1\"C:=1\n"
                         "P\"Out2\"C:=2\n"
                         "R\"In1\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  int const open_request_size = 13;
  uint8_t const provide_port_data[2] = {1u, 2u};
  apx_server_test_connection_t *connection = create_greeted_test_connection(tc);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
  apx_server_test_connection_clear_log(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);

  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertTrue(tc, !node_instance->server_files_published);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_PORT_DATA_ADDRESS_START, "TestNode1.out", sizeof(provide_port_data)));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertTrue(tc, !node_instance->server_files_published);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
  apx_server_test_connection_clear_log(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, sizeof(provide_port_data)));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertTrue(tc, node_instance->server_files_published);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));

  apx_server_test_connection_delete(connection);
}

static void assert_nack_packet(
  CuTest *tc, adt_bytearray_t const *packet, apx_error_t expected_error, char const *expected_name)
{
  CuAssertPtrNotNull(tc, packet);
  uint8_t const *data = adt_bytearray_const_data(packet);
  uint32_t const packet_len = adt_bytearray_length(packet);
  uint32_t msg_size = 0u;
  uint8_t const *payload = numheader_decode32(data, data + packet_len, &msg_size);
  CuAssertPtrNotNull(tc, payload);
  CuAssertUIntEquals(tc, (uint32_t)(data + packet_len - payload), msg_size);
  CuAssertTrue(tc, msg_size >= RMF_HIGH_ADDR_SIZE + RMF_CMD_NACK_SIZE + 1u);
  CuAssertUIntEquals(tc, 0xBFFFFC00u, unpackBE(payload, UINT32_SIZE));
  uint8_t const *cmd = payload + RMF_HIGH_ADDR_SIZE;
  CuAssertUIntEquals(tc, RMF_CMD_NACK_MSG, unpackLE(cmd, UINT32_SIZE));
  CuAssertUIntEquals(tc, (uint32_t)expected_error, unpackLE(cmd + RMF_CMD_TYPE_SIZE, UINT32_SIZE));
  if (expected_name != NULL)
  {
    CuAssertStrEquals(tc, expected_name, (char const *)(cmd + RMF_CMD_NACK_SIZE));
  }
}

static void test_incomplete_initial_provide_data_sends_nack(CuTest *tc)
{
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"Out1\"C:=1\n"
                         "P\"Out2\"C:=2\n"
                         "R\"In1\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  int const open_request_size = 13;
  uint8_t const provide_port_data[2] = {1u, 2u};

  for (int mode = 0; mode < 2; ++mode)
  {
    apx_server_test_connection_t *connection = create_greeted_test_connection(tc);

    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_publish_remote_file(
        connection, APX_PORT_DATA_ADDRESS_START, "TestNode1.out", sizeof(provide_port_data)));
    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_publish_remote_file(
        connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    CuAssertIntEquals(
      tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
    apx_server_test_connection_clear_log(connection);

    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_write_remote_data(
        connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    CuAssertIntEquals(
      tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
    apx_server_test_connection_clear_log(connection);

    apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
    apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
    CuAssertPtrNotNull(tc, node_instance);
    CuAssertIntEquals(
      tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(node_instance));
    CuAssertTrue(tc, !node_instance->server_files_published);

    // mode 0: short write at offset 0; mode 1: partial write at non-zero offset
    uint32_t const write_addr = (mode == 0) ? APX_PORT_DATA_ADDRESS_START : (APX_PORT_DATA_ADDRESS_START + 1u);
    uint8_t const *write_ptr = (mode == 0) ? &provide_port_data[0] : &provide_port_data[1];
    CuAssertIntEquals(
      tc, APX_NO_ERROR, apx_server_test_connection_write_remote_data(connection, write_addr, write_ptr, 1u));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, APX_DATA_STATE_DISCONNECTED, apx_node_instance_get_provide_port_data_state(node_instance));
    CuAssertTrue(tc, !node_instance->server_files_published);
    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    assert_nack_packet(
      tc, apx_server_test_connection_get_log_packet(connection, 0), APX_FILE_NOT_COMPLETE_ERROR, "TestNode1");
    apx_server_test_connection_clear_log(connection);

    // Subsequent writes to the closed provide-data file are ignored
    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_write_remote_data(
        connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, sizeof(provide_port_data)));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, APX_DATA_STATE_DISCONNECTED, apx_node_instance_get_provide_port_data_state(node_instance));
    CuAssertTrue(tc, !node_instance->server_files_published);
    CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));

    apx_server_test_connection_delete(connection);
  }
}

static void test_incomplete_initial_definition_write_sends_nack(CuTest *tc)
{
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"Out1\"C:=1\n"
                         "R\"In1\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  int const open_request_size = 13;

  for (int mode = 0; mode < 2; ++mode)
  {
    apx_server_test_connection_t *connection = create_greeted_test_connection(tc);

    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_publish_remote_file(
        connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    CuAssertIntEquals(
      tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
    apx_server_test_connection_clear_log(connection);

    // mode 0: short write at offset 0; mode 1: write at non-zero offset
    uint32_t const write_addr = (mode == 0) ? APX_DEFINITION_ADDRESS_START : (APX_DEFINITION_ADDRESS_START + 1u);
    uint8_t const *write_ptr = (mode == 0) ? (uint8_t const *)apx_text : (uint8_t const *)(apx_text + 1);
    apx_size_t const write_len = (mode == 0) ? 10u : (definition_size - 1u);
    CuAssertIntEquals(
      tc, APX_NO_ERROR, apx_server_test_connection_write_remote_data(connection, write_addr, write_ptr, write_len));
    apx_server_test_connection_run(connection);

    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    assert_nack_packet(
      tc, apx_server_test_connection_get_log_packet(connection, 0), APX_FILE_NOT_COMPLETE_ERROR, "TestNode1");
    apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
    CuAssertPtrEquals(tc, NULL, apx_node_manager_find(node_manager, "TestNode1"));

    apx_server_test_connection_delete(connection);
  }
}

static void test_queued_port_definition_sends_nack(CuTest *tc)
{
  char const *const definitions[] = {
    "APX/1.2\n"
    "N\"QueuedNode\"\n"
    "P\"QueuedOut\"C:Q[10]\n",
    "APX/1.2\n"
    "N\"QueuedNode\"\n"
    "R\"QueuedIn\"C:Q[5]\n",
  };
  int const open_request_size = 13;

  for (size_t i = 0u; i < sizeof(definitions) / sizeof(definitions[0]); ++i)
  {
    apx_size_t const definition_size = (apx_size_t)strlen(definitions[i]);
    apx_server_test_connection_t *connection = create_greeted_test_connection(tc);

    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_publish_remote_file(
        connection, APX_DEFINITION_ADDRESS_START, "QueuedNode.apx", definition_size));
    apx_server_test_connection_run(connection);
    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    CuAssertIntEquals(
      tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
    apx_server_test_connection_clear_log(connection);

    CuAssertIntEquals(tc, APX_NO_ERROR,
      apx_server_test_connection_write_remote_data(
        connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)definitions[i], definition_size));
    apx_server_test_connection_run(connection);

    CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
    assert_nack_packet(
      tc, apx_server_test_connection_get_log_packet(connection, 0), APX_NOT_IMPLEMENTED_ERROR, "QueuedNode");
    apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
    CuAssertPtrEquals(tc, NULL, apx_node_manager_find(node_manager, "QueuedNode"));

    apx_server_test_connection_delete(connection);
  }
}

static void test_mid_definition_provide_file_not_opened_before_definition_parsed(CuTest *tc)
{
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"Out1\"C:=1\n"
                         "R\"In1\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  int const open_request_size = 13;
  uint8_t const provide_port_data[1] = {1u};
  apx_server_test_connection_t *connection = create_greeted_test_connection(tc);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
  apx_server_test_connection_clear_log(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_PORT_DATA_ADDRESS_START, "TestNode1.out", sizeof(provide_port_data)));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(connection));

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);
  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertTrue(tc, !node_instance->server_files_published);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(apx_server_test_connection_get_log_packet(connection, 0)));
  apx_server_test_connection_clear_log(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, sizeof(provide_port_data)));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertTrue(tc, node_instance->server_files_published);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));

  apx_server_test_connection_delete(connection);
}