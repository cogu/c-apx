/*****************************************************************************
 * \file      testsuite_server.c
 * \author    Conny Gustafsson
 * \date      2021-02-04
 * \brief     Unit tests for apx_server
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/crypto.h"
#include "apx/numheader.h"
#include "apx/remotefile.h"
#include "apx/server.h"
#include "apx/server_test_connection.h"
#include "apx/util.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void test_create_destroy(CuTest *tc);
static void test_server_start_time(CuTest *tc);
static void test_server_failed_start_has_no_time(CuTest *tc);
static apx_error_t on_server_extension_init(apx_server_t *server, dtl_dv_t *config);
static apx_error_t on_server_extension_init_failed(apx_server_t *server, dtl_dv_t *config);
static void test_connectors_connect_disconnect_node_with_only_require_ports(CuTest *tc);
static void test_connectors_connect_disconnect_node_with_only_provide_ports(CuTest *tc);
static void test_connectors_node_with_require_port_is_connected_after_node_with_provide_port(CuTest *tc);
static void test_connectors_node_with_provide_port_is_connected_when_multiple_nodes_with_require_ports_are_waiting(
  CuTest *tc);
static void test_connectors_port_count_updates_between_apx13_nodes(CuTest *tc);
static void test_server_require_signed_nodes_rejects_unsigned_node(CuTest *tc);
static void test_server_require_signed_nodes_accepts_valid_signed_node(CuTest *tc);
static void test_server_require_signed_nodes_rejects_tampered_signature(CuTest *tc);
static void test_server_require_signed_nodes_rejects_tampered_payload(CuTest *tc);
static void test_server_rejects_signed_file_cmd_under_rmfp_1_0(CuTest *tc);
static void test_server_rejects_definition_with_mismatched_node_name(CuTest *tc);
static void test_server_log_write_varargs(CuTest *tc);
static void test_multiple_providers_policy_first_apx13(CuTest *tc);
static void test_multiple_providers_policy_last_apx13(CuTest *tc);
static void test_server_max_concurrent_connections(CuTest *tc);
static void test_server_handshake_timeout_evicts_unaccepted_connections(CuTest *tc);
static void test_server_multi_node_intra_client_routing_and_nack_isolation(CuTest *tc);
static void test_definition_memory_budget(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////
static const char *m_provider1_definition = "APX/1.2\n"
                                            "N\"Provider1\"\n"
                                            "P\"VehicleSpeed\"S:=65535\n"
                                            "\n";

static const char *m_requester1_definition = "APX/1.2\n"
                                             "N\"Requester1\"\n"
                                             "R\"VehicleSpeed\"S:=65535\n"
                                             "\n";

static const char *m_requester2_definition = "APX/1.2\n"
                                             "N\"Requester2\"\n"
                                             "R\"EngineSpeed\"S:=65535\n"
                                             "R\"VehicleSpeed\"S:=65535\n"
                                             "\n";

static const char *m_provider13_definition = "APX/1.3\n"
                                             "N\"Provider13\"\n"
                                             "P\"VehicleSpeed\"S:=65535\n"
                                             "\n";

static const char *m_provider13b_definition = "APX/1.3\n"
                                              "N\"Provider13B\"\n"
                                              "P\"VehicleSpeed\"S:=65535\n"
                                              "\n";

static const char *m_requester13_definition = "APX/1.3\n"
                                              "N\"Requester13\"\n"
                                              "R\"VehicleSpeed\"S:=65535\n"
                                              "\n";

//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////


CuSuite *testsuite_apx_server(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_create_destroy);
  SUITE_ADD_TEST(suite, test_server_start_time);
  SUITE_ADD_TEST(suite, test_server_failed_start_has_no_time);
  SUITE_ADD_TEST(suite, test_connectors_connect_disconnect_node_with_only_require_ports);
  SUITE_ADD_TEST(suite, test_connectors_connect_disconnect_node_with_only_provide_ports);
  SUITE_ADD_TEST(suite, test_connectors_node_with_require_port_is_connected_after_node_with_provide_port);
  SUITE_ADD_TEST(
    suite, test_connectors_node_with_provide_port_is_connected_when_multiple_nodes_with_require_ports_are_waiting);
  SUITE_ADD_TEST(suite, test_connectors_port_count_updates_between_apx13_nodes);
  SUITE_ADD_TEST(suite, test_server_require_signed_nodes_rejects_unsigned_node);
  SUITE_ADD_TEST(suite, test_server_require_signed_nodes_accepts_valid_signed_node);
  SUITE_ADD_TEST(suite, test_server_require_signed_nodes_rejects_tampered_signature);
  SUITE_ADD_TEST(suite, test_server_require_signed_nodes_rejects_tampered_payload);
  SUITE_ADD_TEST(suite, test_server_rejects_signed_file_cmd_under_rmfp_1_0);
  SUITE_ADD_TEST(suite, test_server_rejects_definition_with_mismatched_node_name);
  SUITE_ADD_TEST(suite, test_server_log_write_varargs);
  SUITE_ADD_TEST(suite, test_multiple_providers_policy_first_apx13);
  SUITE_ADD_TEST(suite, test_multiple_providers_policy_last_apx13);
  SUITE_ADD_TEST(suite, test_server_max_concurrent_connections);
  SUITE_ADD_TEST(suite, test_server_handshake_timeout_evicts_unaccepted_connections);
  SUITE_ADD_TEST(suite, test_server_multi_node_intra_client_routing_and_nack_isolation);
  SUITE_ADD_TEST(suite, test_definition_memory_budget);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void test_create_destroy(CuTest *tc)
{
  apx_server_t *server;
  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_delete(server);
}

static void test_definition_memory_budget(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertIntEquals(tc, APX_BUSY_ERROR,
    apx_server_reserve_definition_memory(server, (uint64_t)APX_MAX_DEFINITION_TRANSFER_MEMORY + 1u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_reserve_definition_memory(server, APX_MAX_DEFINITION_TRANSFER_MEMORY));
  CuAssertIntEquals(tc, APX_BUSY_ERROR, apx_server_reserve_definition_memory(server, 1u));
  apx_server_release_definition_memory(server, APX_MAX_DEFINITION_TRANSFER_MEMORY);
  CuAssertTrue(tc, server->definition_transfer_memory == 0u);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_reserve_definition_memory(server, 1u));
  apx_server_release_definition_memory(server, 1u);
  apx_server_delete(server);
}

static void test_server_start_time(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  uint64_t start_unix_ns;
  uint64_t uptime_ns;
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_server_get_time_info(NULL, &start_unix_ns, &uptime_ns));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_server_get_time_info(server, NULL, &uptime_ns));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_server_get_time_info(server, &start_unix_ns, NULL));
  CuAssertIntEquals(tc, APX_INVALID_STATE_ERROR, apx_server_get_time_info(server, &start_unix_ns, &uptime_ns));

  apx_server_extension_handler_t handler = {on_server_extension_init, NULL, NULL};
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_add_extension(server, "startup-time-test", &handler, NULL));
  uint64_t const before_unix_ns = apx_get_unix_time_ns();
  uint64_t const before_monotonic_ns = apx_get_monotonic_time_ns();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_start(server));
  uint64_t const after_start_ns = apx_get_monotonic_time_ns();
  uint64_t const after_unix_ns = apx_get_unix_time_ns();
  uint64_t const before_query_ns = apx_get_monotonic_time_ns();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_get_time_info(server, &start_unix_ns, &uptime_ns));
  uint64_t const after_query_ns = apx_get_monotonic_time_ns();
  CuAssertTrue(tc, start_unix_ns >= before_unix_ns && start_unix_ns <= after_unix_ns);
  CuAssertTrue(tc, uptime_ns >= before_query_ns - after_start_ns);
  CuAssertTrue(tc, uptime_ns <= after_query_ns - before_monotonic_ns);

  uint64_t second_start_ns;
  uint64_t second_uptime_ns;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_get_time_info(server, &second_start_ns, &second_uptime_ns));
  CuAssertTrue(tc, second_start_ns == start_unix_ns);
  CuAssertTrue(tc, second_uptime_ns >= uptime_ns);

  apx_server_stop(server);
  CuAssertIntEquals(tc, APX_INVALID_STATE_ERROR, apx_server_get_time_info(server, &second_start_ns, &second_uptime_ns));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_start(server));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_get_time_info(server, &second_start_ns, &second_uptime_ns));
  CuAssertTrue(tc, second_start_ns >= start_unix_ns);
  apx_server_delete(server);
}

static void test_server_failed_start_has_no_time(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_extension_handler_t handler = {on_server_extension_init_failed, NULL, NULL};
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_add_extension(server, "failed-startup-test", &handler, NULL));
  CuAssertIntEquals(tc, APX_GENERIC_ERROR, apx_server_start(server));
  uint64_t start_unix_ns;
  uint64_t uptime_ns;
  CuAssertIntEquals(tc, APX_INVALID_STATE_ERROR, apx_server_get_time_info(server, &start_unix_ns, &uptime_ns));
  apx_server_delete(server);
}

static apx_error_t on_server_extension_init(apx_server_t *server, dtl_dv_t *config)
{
  (void)config;
  uint64_t start_unix_ns;
  uint64_t uptime_ns;
  return apx_server_get_time_info(server, &start_unix_ns, &uptime_ns) == APX_INVALID_STATE_ERROR ? APX_NO_ERROR :
                                                                                                   APX_INTERNAL_ERROR;
}

static apx_error_t on_server_extension_init_failed(apx_server_t *server, dtl_dv_t *config)
{
  (void)server;
  (void)config;
  return APX_GENERIC_ERROR;
}

static void test_connectors_connect_disconnect_node_with_only_require_ports(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet = NULL;
  apx_node_manager_t *node_manager;
  apx_port_signature_map_t *port_signature_map = NULL;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const file_info_publish_size = 66;
  int const data_write_size = 4;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";

  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);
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
  CuAssertIntEquals(tc, 1, apx_port_signature_map_length(port_signature_map));
  apx_port_signature_map_entry_t *map_entry =
    apx_port_signature_map_find(port_signature_map, "\"BreakAlertStatus\"C(0,3)");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_require_port_data_state(node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(connection));
  packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, data_write_size, adt_bytearray_length(packet)); // port data
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)connection));
  CuAssertIntEquals(tc, 0, apx_port_signature_map_length(port_signature_map));
  apx_server_delete(server);
}

static void test_connectors_connect_disconnect_node_with_only_provide_ports(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  adt_bytearray_t *packet = NULL;
  apx_node_manager_t *node_manager;
  apx_port_signature_map_t *port_signature_map = NULL;
  int const provide_port_data_size = 1;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  uint8_t provide_port_data[1] = {0u};
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "P\"BreakAlertStatus\"C(0,3):=3\n";

  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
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
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.apx)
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
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.out)
  apx_server_test_connection_clear_log(connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(node_instance));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, provide_port_data_size));
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(node_instance));
  apx_server_test_connection_run(connection);
  CuAssertIntEquals(tc, 1, apx_port_signature_map_length(port_signature_map));
  apx_port_signature_map_entry_t *map_entry =
    apx_port_signature_map_find(port_signature_map, "\"BreakAlertStatus\"C(0,3)");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)connection));
  CuAssertIntEquals(tc, 0, apx_port_signature_map_length(port_signature_map));
  apx_server_delete(server);
}

static void test_connectors_node_with_require_port_is_connected_after_node_with_provide_port(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *provider_connection = NULL;
  apx_server_test_connection_t *requester_connection = NULL;
  adt_bytearray_t *packet = NULL;
  apx_node_manager_t *node_manager;
  apx_port_signature_map_t *port_signature_map = NULL;
  int const provide_port_data_size = UINT16_SIZE;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const file_info_publish_size = 67;
  int const requester1_data_size = 5;
  uint8_t provide_port_data[UINT16_SIZE] = {0x34u, 0x12u};
  uint8_t data_message[5];
  apx_size_t const provider_definition_size = (apx_size_t)strlen(m_provider1_definition);
  apx_size_t const requester_definition_size = (apx_size_t)strlen(m_requester1_definition);

  memset(data_message, 0, sizeof(data_message));
  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
  provider_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, provider_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(provider_connection));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_PORT_DATA_ADDRESS_START, "Provider1.out", provide_port_data_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_DEFINITION_ADDRESS_START, "Provider1.apx", provider_definition_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.apx)
  apx_server_test_connection_clear_log(provider_connection);
  node_manager = apx_server_test_connection_get_node_manager(provider_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *provider_node_instance = apx_node_manager_find(node_manager, "Provider1");
  apx_node_data_t *provider_node_data = apx_node_instance_get_node_data(provider_node_instance);
  CuAssertPtrNotNull(tc, provider_node_data);
  CuAssertUIntEquals(tc, provider_definition_size, apx_node_data_definition_data_size(provider_node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(provider_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(provider_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_provider1_definition, provider_definition_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(provider_node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.out)
  apx_server_test_connection_clear_log(provider_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(provider_node_instance));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      provider_connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, provide_port_data_size));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(provider_node_instance));
  apx_server_test_connection_run(provider_connection);
  apx_port_signature_map_entry_t *map_entry = apx_port_signature_map_find(port_signature_map, "\"VehicleSpeed\"S");
  CuAssertPtrNotNull(tc, map_entry);
  uint8_t *snapshot = apx_node_data_take_provide_port_data_snapshot(provider_node_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12, snapshot[1]);
  free(snapshot);

  requester_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, requester_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)requester_connection);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester_connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(requester_connection));
  apx_server_test_connection_run(requester_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester_connection));
  packet = apx_server_test_connection_get_log_packet(requester_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(requester_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      requester_connection, APX_DEFINITION_ADDRESS_START, "Requester1.apx", requester_definition_size));
  apx_server_test_connection_run(requester_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester_connection));
  packet = apx_server_test_connection_get_log_packet(requester_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(requester_connection);
  node_manager = apx_server_test_connection_get_node_manager(requester_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *requester_node_instance = apx_node_manager_find(node_manager, "Requester1");
  apx_node_data_t *requester_node_data = apx_node_instance_get_node_data(requester_node_instance);
  CuAssertPtrNotNull(tc, requester_node_data);
  CuAssertUIntEquals(tc, requester_definition_size, apx_node_data_definition_data_size(requester_node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(requester_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(requester_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_requester1_definition, requester_definition_size));
  apx_server_test_connection_run(requester_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(requester_node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester_connection));
  packet = apx_server_test_connection_get_log_packet(requester_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, file_info_publish_size, adt_bytearray_length(packet)); // Should be a file info struct
  apx_server_test_connection_clear_log(requester_connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST,
    apx_node_instance_get_require_port_data_state(requester_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester_connection));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(requester_connection, "Requester1.in"));
  apx_server_test_connection_run(requester_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_require_port_data_state(requester_node_instance));
  snapshot = apx_node_data_take_require_port_data_snapshot(requester_node_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12, snapshot[1]);
  free(snapshot);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester_connection));
  packet = apx_server_test_connection_get_log_packet(requester_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, requester1_data_size, adt_bytearray_length(packet)); // Should be contents of "Requester1.in"
  memcpy(data_message, adt_bytearray_data(packet), requester1_data_size);
  CuAssertUIntEquals(tc, 4u, data_message[0]);
  CuAssertUIntEquals(tc, 0u, data_message[1]);
  CuAssertUIntEquals(tc, 0u, data_message[2]);
  CuAssertUIntEquals(tc, 0x34, data_message[3]);
  CuAssertUIntEquals(tc, 0x12, data_message[4]);
  CuAssertIntEquals(tc, 1, apx_port_signature_map_length(port_signature_map));
  map_entry = apx_port_signature_map_find(port_signature_map, "\"VehicleSpeed\"S");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, 1, apx_port_signature_map_entry_get_num_providers(map_entry));
  CuAssertIntEquals(tc, 1, apx_port_signature_map_entry_get_num_requesters(map_entry));
  apx_server_delete(server);
}

static void test_connectors_node_with_provide_port_is_connected_when_multiple_nodes_with_require_ports_are_waiting(
  CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *provider_connection = NULL;
  apx_server_test_connection_t *requester1_connection = NULL;
  apx_server_test_connection_t *requester2_connection = NULL;
  adt_bytearray_t *packet = NULL;
  apx_node_manager_t *node_manager;
  apx_port_signature_map_t *port_signature_map = NULL;
  apx_port_signature_map_entry_t *map_entry = NULL;
  int const provide_port_data_size = UINT16_SIZE;
  int const acknowledge_size = 13;
  int const open_request_size = 13;
  int const file_info_publish_size = 67;
  int const requester1_data_size = 5;
  int const requester2_data_size = 7;
  int const single_port_update_size = 5;
  uint8_t provide_port_data[UINT16_SIZE] = {0x34u, 0x12u};
  uint8_t data_message[7];
  uint8_t *snapshot;
  apx_size_t const provider_definition_size = (apx_size_t)strlen(m_provider1_definition);
  apx_size_t const requester1_definition_size = (apx_size_t)strlen(m_requester1_definition);
  apx_size_t const requester2_definition_size = (apx_size_t)strlen(m_requester2_definition);

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  port_signature_map = apx_server_get_port_signature_map(server);
  CuAssertPtrNotNull(tc, port_signature_map);
   // First connection
  requester1_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, requester1_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)requester1_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester1_connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(requester1_connection));
  apx_server_test_connection_run(requester1_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester1_connection));
  packet = apx_server_test_connection_get_log_packet(requester1_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(requester1_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester1_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      requester1_connection, APX_DEFINITION_ADDRESS_START, "Requester1.apx", requester1_definition_size));
  apx_server_test_connection_run(requester1_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester1_connection));
  packet = apx_server_test_connection_get_log_packet(requester1_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(requester1_connection);
  node_manager = apx_server_test_connection_get_node_manager(requester1_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *requester1_node_instance = apx_node_manager_find(node_manager, "Requester1");
  apx_node_data_t *requester1_node_data = apx_node_instance_get_node_data(requester1_node_instance);
  CuAssertPtrNotNull(tc, requester1_node_data);
  CuAssertUIntEquals(tc, requester1_definition_size, apx_node_data_definition_data_size(requester1_node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(requester1_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester1_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(requester1_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_requester1_definition, requester1_definition_size));
  apx_server_test_connection_run(requester1_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(requester1_node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester1_connection));
  packet = apx_server_test_connection_get_log_packet(requester1_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, file_info_publish_size, adt_bytearray_length(packet)); // Should be a file info struct
  apx_server_test_connection_clear_log(requester1_connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST,
    apx_node_instance_get_require_port_data_state(requester1_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester1_connection));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(requester1_connection, "Requester1.in"));
  apx_server_test_connection_run(requester1_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_require_port_data_state(requester1_node_instance));
   // Verify that Requester1.in has default init values since no provider is available yet
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester1_connection));
  packet = apx_server_test_connection_get_log_packet(requester1_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, requester1_data_size, adt_bytearray_length(packet)); // Should be contents of "Requester1.in"
  memcpy(data_message, adt_bytearray_data(packet), requester1_data_size);
  CuAssertUIntEquals(tc, 4u, data_message[0]);
  CuAssertUIntEquals(tc, 0u, data_message[1]);
  CuAssertUIntEquals(tc, 0u, data_message[2]);
  CuAssertUIntEquals(tc, 0xFF, data_message[3]);
  CuAssertUIntEquals(tc, 0xFF, data_message[4]);
  apx_server_test_connection_clear_log(requester1_connection);
   // Analyze port map changes
  CuAssertIntEquals(tc, 1, apx_port_signature_map_length(port_signature_map));
  map_entry = apx_port_signature_map_find(port_signature_map, "\"VehicleSpeed\"S");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, 0, apx_port_signature_map_entry_get_num_providers(map_entry));
  CuAssertIntEquals(tc, 1, apx_port_signature_map_entry_get_num_requesters(map_entry));

   // Second connection
  requester2_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, requester2_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)requester2_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester2_connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(requester2_connection));
  apx_server_test_connection_run(requester2_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester2_connection));
  packet = apx_server_test_connection_get_log_packet(requester2_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(requester2_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester2_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      requester2_connection, APX_DEFINITION_ADDRESS_START, "Requester2.apx", requester2_definition_size));
  apx_server_test_connection_run(requester2_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester2_connection));
  packet = apx_server_test_connection_get_log_packet(requester2_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message
  apx_server_test_connection_clear_log(requester2_connection);
  node_manager = apx_server_test_connection_get_node_manager(requester2_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *requester2_node_instance = apx_node_manager_find(node_manager, "Requester2");
  apx_node_data_t *requester2_node_data = apx_node_instance_get_node_data(requester2_node_instance);
  CuAssertPtrNotNull(tc, requester2_node_data);
  CuAssertUIntEquals(tc, requester2_definition_size, apx_node_data_definition_data_size(requester2_node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(requester2_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester2_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(requester2_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_requester2_definition, requester2_definition_size));
  apx_server_test_connection_run(requester2_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(requester2_node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester2_connection));
  packet = apx_server_test_connection_get_log_packet(requester2_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, file_info_publish_size, adt_bytearray_length(packet)); // Should be a file info struct
  apx_server_test_connection_clear_log(requester2_connection);
  CuAssertIntEquals(tc, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST,
    apx_node_instance_get_require_port_data_state(requester2_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(requester2_connection));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(requester2_connection, "Requester2.in"));
  apx_server_test_connection_run(requester2_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_require_port_data_state(requester1_node_instance));
   // Verify that Requester1.in has default init values since no provider is available yet
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester2_connection));
  packet = apx_server_test_connection_get_log_packet(requester2_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, requester2_data_size, adt_bytearray_length(packet)); // Should be contents of "Requester2.in"
  memcpy(data_message, adt_bytearray_data(packet), requester2_data_size);
  CuAssertUIntEquals(tc, 6u, data_message[0]);
  CuAssertUIntEquals(tc, 0u, data_message[1]);
  CuAssertUIntEquals(tc, 0u, data_message[2]);
  CuAssertUIntEquals(tc, 0xFF, data_message[3]);
  CuAssertUIntEquals(tc, 0xFF, data_message[4]);
  CuAssertUIntEquals(tc, 0xFF, data_message[5]);
  CuAssertUIntEquals(tc, 0xFF, data_message[6]);
  apx_server_test_connection_clear_log(requester2_connection);
   // Analyze port map changes
  CuAssertIntEquals(tc, 2, apx_port_signature_map_length(port_signature_map));
  map_entry = apx_port_signature_map_find(port_signature_map, "\"VehicleSpeed\"S");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, 0, apx_port_signature_map_entry_get_num_providers(map_entry));
  CuAssertIntEquals(tc, 2, apx_port_signature_map_entry_get_num_requesters(map_entry));

   // Third connection
  provider_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, provider_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(provider_connection));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, acknowledge_size, adt_bytearray_length(packet)); // This is the acknowledge message
  apx_server_test_connection_clear_log(provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_PORT_DATA_ADDRESS_START, "Provider1.out", provide_port_data_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_DEFINITION_ADDRESS_START, "Provider1.apx", provider_definition_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.apx)
  apx_server_test_connection_clear_log(provider_connection);
  node_manager = apx_server_test_connection_get_node_manager(provider_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *provider_node_instance = apx_node_manager_find(node_manager, "Provider1");
  apx_node_data_t *provider_node_data = apx_node_instance_get_node_data(provider_node_instance);
  CuAssertPtrNotNull(tc, provider_node_data);
  CuAssertUIntEquals(tc, provider_definition_size, apx_node_data_definition_data_size(provider_node_data));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_definition_data_state(provider_node_instance));
  CuAssertIntEquals(tc, 0u, apx_server_test_connection_log_length(provider_connection));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(provider_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_provider1_definition, provider_definition_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(provider_node_instance));
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  packet = apx_server_test_connection_get_log_packet(provider_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(
    tc, open_request_size, adt_bytearray_length(packet)); // Should be a file open request message (TestNode1.out)
  apx_server_test_connection_clear_log(provider_connection);
  CuAssertIntEquals(
    tc, APX_DATA_STATE_WAITING_FOR_FILE_DATA, apx_node_instance_get_provide_port_data_state(provider_node_instance));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      provider_connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, provide_port_data_size));
  CuAssertIntEquals(
    tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_provide_port_data_state(provider_node_instance));
  apx_server_test_connection_run(provider_connection);

   // Analyze port map changes
  CuAssertIntEquals(tc, 2, apx_port_signature_map_length(port_signature_map));
  map_entry = apx_port_signature_map_find(port_signature_map, "\"VehicleSpeed\"S");
  CuAssertPtrNotNull(tc, map_entry);
  CuAssertIntEquals(tc, 1, apx_port_signature_map_entry_get_num_providers(map_entry));
  CuAssertIntEquals(tc, 2, apx_port_signature_map_entry_get_num_requesters(map_entry));

   // Verify that require ports have been locally updated in server
  snapshot = apx_node_data_take_require_port_data_snapshot(requester1_node_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12, snapshot[1]);
  free(snapshot);
  snapshot = apx_node_data_take_require_port_data_snapshot(requester2_node_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0xff, snapshot[0]);
  CuAssertUIntEquals(tc, 0xff, snapshot[1]);
  CuAssertUIntEquals(tc, 0x34, snapshot[2]);
  CuAssertUIntEquals(tc, 0x12, snapshot[3]);
  free(snapshot);

   // Check for data updates in each connections
  apx_server_test_connection_run(provider_connection);
  apx_server_test_connection_run(requester1_connection);
  apx_server_test_connection_run(requester2_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester1_connection));
  packet = apx_server_test_connection_get_log_packet(requester1_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, single_port_update_size, adt_bytearray_length(packet));
  memcpy(data_message, adt_bytearray_data(packet), single_port_update_size);
  CuAssertUIntEquals(tc, 4u, data_message[0]);
  CuAssertUIntEquals(tc, 0u, data_message[1]);
  CuAssertUIntEquals(tc, 0u, data_message[2]); // offset: 0
  CuAssertUIntEquals(tc, 0x34, data_message[3]);
  CuAssertUIntEquals(tc, 0x12, data_message[4]);
  apx_server_test_connection_clear_log(requester1_connection);

  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester2_connection));
  packet = apx_server_test_connection_get_log_packet(requester2_connection, 0);
  CuAssertPtrNotNull(tc, packet);
  CuAssertIntEquals(tc, single_port_update_size, adt_bytearray_length(packet));
  memcpy(data_message, adt_bytearray_data(packet), single_port_update_size);
  CuAssertUIntEquals(tc, 4u, data_message[0]);
  CuAssertUIntEquals(tc, 0u, data_message[1]);
  CuAssertUIntEquals(tc, 2u, data_message[2]); // offset: 2
  CuAssertUIntEquals(tc, 0x34, data_message[3]);
  CuAssertUIntEquals(tc, 0x12, data_message[4]);
  apx_server_test_connection_clear_log(requester2_connection);

  apx_server_delete(server);
}

static void test_connectors_port_count_updates_between_apx13_nodes(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *provider_connection = NULL;
  apx_server_test_connection_t *requester_connection = NULL;
  adt_bytearray_t *packet = NULL;
  apx_node_manager_t *node_manager;
  int const provide_port_data_size = UINT16_SIZE;
  uint8_t provide_port_data[UINT16_SIZE] = {0x34u, 0x12u};
  apx_size_t const provider_definition_size = (apx_size_t)strlen(m_provider13_definition);
  apx_size_t const requester_definition_size = (apx_size_t)strlen(m_requester13_definition);

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);

   // 1. Setup Provider13
  provider_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, provider_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)provider_connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(provider_connection));
  apx_server_test_connection_run(provider_connection);
  apx_server_test_connection_clear_log(provider_connection);

   // Provider publishes Provider13.out and Provider13.apx
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_PORT_DATA_ADDRESS_START, "Provider13.out", provide_port_data_size));
  apx_server_test_connection_run(provider_connection);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      provider_connection, APX_DEFINITION_ADDRESS_START, "Provider13.apx", provider_definition_size));
  apx_server_test_connection_run(provider_connection);
   // Receive open request for Provider13.apx
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(provider_connection));
  apx_server_test_connection_clear_log(provider_connection);

   // Provider writes definition data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(provider_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_provider13_definition, provider_definition_size));
  apx_server_test_connection_run(provider_connection);
   // Server publishes Provider13.cout and requests open of Provider13.out (batched into transmit log)
  CuAssertTrue(tc, apx_server_test_connection_log_length(provider_connection) > 0);
  apx_server_test_connection_clear_log(provider_connection);

  node_manager = apx_server_test_connection_get_node_manager(provider_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *provider_node_instance = apx_node_manager_find(node_manager, "Provider13");
  CuAssertPtrNotNull(tc, provider_node_instance);
  apx_node_data_t *provider_node_data = apx_node_instance_get_node_data(provider_node_instance);
  CuAssertPtrNotNull(tc, provider_node_data);

   // Verify Provider13.cout file exists and is 2 bytes
  apx_file_t *cout_file = apx_node_instance_get_provide_port_count_file(provider_node_instance);
  CuAssertPtrNotNull(tc, cout_file);
  CuAssertUIntEquals(tc, 2u, apx_file_get_size(cout_file));

   // Provider writes port data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      provider_connection, APX_PORT_DATA_ADDRESS_START, provide_port_data, provide_port_data_size));
   // Provider opens Provider13.cout
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(provider_connection, "Provider13.cout"));
  apx_server_test_connection_run(provider_connection);
  apx_server_test_connection_clear_log(provider_connection);

   // Initially port count is 0
  CuAssertUIntEquals(tc, 0, apx_node_data_get_provide_port_connection_count(provider_node_data, 0));

   // 2. Setup Requester13
  requester_connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, requester_connection);
  apx_server_accept_connection(server, (apx_server_connection_t *)requester_connection);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(requester_connection));
  apx_server_test_connection_run(requester_connection);
  apx_server_test_connection_clear_log(requester_connection);

   // Requester publishes Requester13.apx
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      requester_connection, APX_DEFINITION_ADDRESS_START, "Requester13.apx", requester_definition_size));
  apx_server_test_connection_run(requester_connection);
  CuAssertIntEquals(tc, 1u, apx_server_test_connection_log_length(requester_connection));
  apx_server_test_connection_clear_log(requester_connection);

   // Requester writes definition data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(requester_connection, APX_DEFINITION_ADDRESS_START,
      (uint8_t const *)m_requester13_definition, requester_definition_size));
  apx_server_test_connection_run(requester_connection);

  node_manager = apx_server_test_connection_get_node_manager(requester_connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *requester_node_instance = apx_node_manager_find(node_manager, "Requester13");
  CuAssertPtrNotNull(tc, requester_node_instance);
  apx_node_data_t *requester_node_data = apx_node_instance_get_node_data(requester_node_instance);
  CuAssertPtrNotNull(tc, requester_node_data);

   // Verify Requester13.cin file exists and is 2 bytes
  apx_file_t *cin_file = apx_node_instance_get_require_port_count_file(requester_node_instance);
  CuAssertPtrNotNull(tc, cin_file);
  CuAssertUIntEquals(tc, 2u, apx_file_get_size(cin_file));

   // Requester opens Requester13.cin and Requester13.in
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(requester_connection, "Requester13.cin"));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(requester_connection, "Requester13.in"));
  apx_server_test_connection_run(requester_connection);
  apx_server_test_connection_run(provider_connection);

   // Connection established:
   // Provider13 port 0 count should be 1
  CuAssertUIntEquals(tc, 1, apx_node_data_get_provide_port_connection_count(provider_node_data, 0));
   // Requester13 port 0 count should be 1
  CuAssertUIntEquals(tc, 1, apx_node_data_get_require_port_connection_count(requester_node_data, 0));

   // Provider connection should have received write to Provider13.cout with count 1
  CuAssertTrue(tc, apx_server_test_connection_log_length(provider_connection) > 0);
  packet = apx_server_test_connection_get_log_packet(
    provider_connection, apx_server_test_connection_log_length(provider_connection) - 1);
  CuAssertPtrNotNull(tc, packet);
  uint32_t decoded_address = 0;
  bool more_bit = false;
  uint8_t const *p_data = (uint8_t const *)adt_bytearray_data(packet);
  int p_len = (int)adt_bytearray_length(packet);
  CuAssertTrue(tc, p_len >= (int)NUMHEADER32_SHORT_SIZE);
  p_data += NUMHEADER32_SHORT_SIZE;
  p_len -= (int)NUMHEADER32_SHORT_SIZE;
  apx_size_t h_size = rmf_address_decode(p_data, p_data + p_len, &decoded_address, &more_bit);
  CuAssertUIntEquals(tc, apx_file_get_address_without_flags(cout_file), decoded_address);
  CuAssertIntEquals(tc, 2, p_len - (int)h_size);
  uint16_t count_val = (uint16_t)p_data[h_size] | ((uint16_t)p_data[h_size + 1] << 8);
  CuAssertUIntEquals(tc, 1, count_val);

   // Requester connection should have received write to Requester13.cin with count 1
  bool found_cin_write = false;
  uint16_t last_cin_count = 0;
  for (int32_t i = 0; i < apx_server_test_connection_log_length(requester_connection); ++i)
  {
    packet = apx_server_test_connection_get_log_packet(requester_connection, i);
    p_data = (uint8_t const *)adt_bytearray_data(packet);
    p_len = (int)adt_bytearray_length(packet);
    while (p_len > 0)
    {
      uint32_t msg_len = 0;
      uint8_t const *next = numheader_decode32(p_data, p_data + p_len, &msg_len);
      CuAssertPtrNotNull(tc, next);
      p_len -= (int)(next - p_data);
      p_data = next;
      CuAssertTrue(tc, p_len >= (int)msg_len);
      h_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_address, &more_bit);
      if (decoded_address == apx_file_get_address_without_flags(cin_file))
      {
        last_cin_count = (uint16_t)p_data[h_size] | ((uint16_t)p_data[h_size + 1] << 8);
        if (last_cin_count == 1)
        {
          found_cin_write = true;
        }
      }
      p_data += msg_len;
      p_len -= (int)msg_len;
    }
  }
  CuAssertTrue(tc, found_cin_write);
  CuAssertUIntEquals(tc, 1, last_cin_count);

   // 3. Disconnect Requester13 connection and verify count drops back to 0 on Provider13
  apx_server_test_connection_clear_log(provider_connection);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)requester_connection));
  apx_server_test_connection_run(provider_connection);

  CuAssertUIntEquals(tc, 0, apx_node_data_get_provide_port_connection_count(provider_node_data, 0));
  CuAssertTrue(tc, apx_server_test_connection_log_length(provider_connection) > 0);
  packet = apx_server_test_connection_get_log_packet(
    provider_connection, apx_server_test_connection_log_length(provider_connection) - 1);
  CuAssertPtrNotNull(tc, packet);
  p_data = (uint8_t const *)adt_bytearray_data(packet);
  p_len = (int)adt_bytearray_length(packet);
  CuAssertTrue(tc, p_len >= (int)NUMHEADER32_SHORT_SIZE);
  p_data += NUMHEADER32_SHORT_SIZE;
  p_len -= (int)NUMHEADER32_SHORT_SIZE;
  h_size = rmf_address_decode(p_data, p_data + p_len, &decoded_address, &more_bit);
  CuAssertUIntEquals(tc, apx_file_get_address_without_flags(cout_file), decoded_address);
  count_val = (uint16_t)p_data[h_size] | ((uint16_t)p_data[h_size + 1] << 8);
  CuAssertUIntEquals(tc, 0, count_val);

  apx_server_detach_connection(server, (apx_server_connection_t *)provider_connection);
  apx_server_delete(server);
}

static void test_server_require_signed_nodes_rejects_unsigned_node(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_set_require_signed_nodes(server, true);
  CuAssertTrue(tc, apx_server_get_require_signed_nodes(server));

  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

   // Publish unsigned remote file
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx", definition_size));
  apx_server_test_connection_run(connection);

   // Write definition data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);

   // Because signature is missing and require_signed_nodes is true, node should be rejected
  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrEquals(tc, NULL, node_instance);

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
}

static void test_server_require_signed_nodes_accepts_valid_signed_node(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  char *priv_pem = NULL;
  char *pub_pem = NULL;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t signature[RMF_SIGNATURE_SIZE_ECDSA_P256];
  size_t signature_len = 0;

  apx_error_t rc = apx_crypto_generate_keypair_pem(&priv_pem, &pub_pem);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

  rc = apx_crypto_sha256((const uint8_t *)apx_text, definition_size, digest);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  rc = apx_crypto_sign_data(RMF_SIGNATURE_TYPE_ECDSA_P256, (const uint8_t *)priv_pem, strlen(priv_pem) + 1,
    (const uint8_t *)apx_text, definition_size, signature, sizeof(signature), &signature_len);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  CuAssertUIntEquals(tc, RMF_SIGNATURE_SIZE_ECDSA_P256, (uint32_t)signature_len);

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_set_require_signed_nodes(server, true);
  rc = apx_server_add_trusted_public_key(server, (const uint8_t *)pub_pem, strlen(pub_pem) + 1);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  CuAssertIntEquals(tc, 1, apx_server_get_num_trusted_public_keys(server));

  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

   // Publish signed remote file
  rc = apx_server_test_connection_publish_remote_signed_file(connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx",
    definition_size, digest, RMF_SIGNATURE_TYPE_ECDSA_P256, signature);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  apx_server_test_connection_run(connection);

   // Write definition data
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);

   // Node should be built and synchronized
  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrNotNull(tc, node_instance);
  CuAssertIntEquals(tc, APX_DATA_STATE_SYNCHRONIZED, apx_node_instance_get_definition_data_state(node_instance));

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
  free(priv_pem);
  free(pub_pem);
}

static void test_server_require_signed_nodes_rejects_tampered_signature(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  char *priv_pem = NULL;
  char *pub_pem = NULL;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t signature[RMF_SIGNATURE_SIZE_ECDSA_P256];
  size_t signature_len = 0;

  apx_error_t rc = apx_crypto_generate_keypair_pem(&priv_pem, &pub_pem);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

  rc = apx_crypto_sha256((const uint8_t *)apx_text, definition_size, digest);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  rc = apx_crypto_sign_data(RMF_SIGNATURE_TYPE_ECDSA_P256, (const uint8_t *)priv_pem, strlen(priv_pem) + 1,
    (const uint8_t *)apx_text, definition_size, signature, sizeof(signature), &signature_len);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

   // Tamper signature
  signature[0] ^= 0xFF;

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_set_require_signed_nodes(server, true);
  rc = apx_server_add_trusted_public_key(server, (const uint8_t *)pub_pem, strlen(pub_pem) + 1);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);
  apx_server_test_connection_clear_log(connection);

  // Publish with tampered signature -> rejected pre-transfer with immediate NACK (no FILE_OPEN)
  rc = apx_server_test_connection_publish_remote_signed_file(connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx",
    definition_size, digest, RMF_SIGNATURE_TYPE_ECDSA_P256, signature);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  apx_server_test_connection_run(connection);

   // Node should not be created
  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  apx_node_instance_t *node_instance = apx_node_manager_find(node_manager, "TestNode1");
  CuAssertPtrEquals(tc, NULL, node_instance);

   // Verify NACK packet was transmitted immediately without opening the file
  CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
  adt_bytearray_t *nack_packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, nack_packet);
  uint8_t const *p_data = (uint8_t const *)adt_bytearray_data(nack_packet);
  uint32_t p_len = adt_bytearray_length(nack_packet);
  uint32_t msg_len = 0;
  uint8_t const *next = numheader_decode32(p_data, p_data + p_len, &msg_len);
  CuAssertPtrNotNull(tc, next);
  p_data = next;
  uint32_t decoded_addr = 0;
  bool more_bit = false;
  apx_size_t addr_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_addr, &more_bit);
  uint32_t nack_error = 0;
  char const *nack_name = NULL;
  apx_size_t decoded_nack_size = rmf_decode_nack_cmd(p_data + addr_size, p_data + msg_len, &nack_error, &nack_name);
  CuAssertTrue(tc, decoded_nack_size >= RMF_CMD_NACK_SIZE);
  CuAssertUIntEquals(tc, (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, nack_error);
  CuAssertPtrNotNull(tc, nack_name);
  CuAssertStrEquals(tc, "TestNode1", nack_name);

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
  free(priv_pem);
  free(pub_pem);
}

static void test_server_require_signed_nodes_rejects_tampered_payload(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  char *priv_pem = NULL;
  char *pub_pem = NULL;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";
  char const *tampered_text = "APX/1.2\n"
                              "N\"TestNode1\"\n"
                              "R\"BreakAlertStatus\"C(0,3):=2\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t signature[RMF_SIGNATURE_SIZE_ECDSA_P256];
  size_t signature_len = 0;

  apx_error_t rc = apx_crypto_generate_keypair_pem(&priv_pem, &pub_pem);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  rc = apx_crypto_sha256((const uint8_t *)apx_text, definition_size, digest);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  rc = apx_crypto_sign_data(RMF_SIGNATURE_TYPE_ECDSA_P256, (const uint8_t *)priv_pem, strlen(priv_pem) + 1,
    (const uint8_t *)apx_text, definition_size, signature, sizeof(signature), &signature_len);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_set_require_signed_nodes(server, true);
  rc = apx_server_add_trusted_public_key(server, (const uint8_t *)pub_pem, strlen(pub_pem) + 1);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);

  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

  // Publish with valid (digest, signature) -> server opens file
  rc = apx_server_test_connection_publish_remote_signed_file(connection, APX_DEFINITION_ADDRESS_START, "TestNode1.apx",
    definition_size, digest, RMF_SIGNATURE_TYPE_ECDSA_P256, signature);
  CuAssertIntEquals(tc, APX_NO_ERROR, rc);
  apx_server_test_connection_run(connection);
  apx_server_test_connection_clear_log(connection);

  // Write tampered payload whose SHA-256 does not match the signed digest -> rejected with NACK(80)
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)tampered_text, definition_size));
  apx_server_test_connection_run(connection);

  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(node_manager, "TestNode1"));

  CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
  adt_bytearray_t *nack_packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, nack_packet);
  uint8_t const *p_data = (uint8_t const *)adt_bytearray_data(nack_packet);
  uint32_t p_len = adt_bytearray_length(nack_packet);
  uint32_t msg_len = 0;
  uint8_t const *next = numheader_decode32(p_data, p_data + p_len, &msg_len);
  CuAssertPtrNotNull(tc, next);
  p_data = next;
  uint32_t decoded_addr = 0;
  bool more_bit = false;
  apx_size_t addr_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_addr, &more_bit);
  uint32_t nack_error = 0;
  char const *nack_name = NULL;
  apx_size_t decoded_nack_size = rmf_decode_nack_cmd(p_data + addr_size, p_data + msg_len, &nack_error, &nack_name);
  CuAssertTrue(tc, decoded_nack_size >= RMF_CMD_NACK_SIZE);
  CuAssertUIntEquals(tc, (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, nack_error);
  CuAssertPtrNotNull(tc, nack_name);
  CuAssertStrEquals(tc, "TestNode1", nack_name);

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
  free(priv_pem);
  free(pub_pem);
}

static void test_server_rejects_signed_file_cmd_under_rmfp_1_0(CuTest *tc)
{
  apx_server_t *server;
  apx_server_test_connection_t *connection;
  char const *apx_text = "APX/1.2\n"
                         "N\"TestNode1\"\n"
                         "R\"BreakAlertStatus\"C(0,3):=3\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);
  uint8_t dummy_digest[RMF_SHA256_SIZE] = {0};
  uint8_t dummy_sig[RMF_SIGNATURE_SIZE_ECDSA_P256] = {0};

  server = apx_server_new();
  CuAssertPtrNotNull(tc, server);

  connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_0);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

   // Attempting to publish signed file under RMFP 1.0 must return APX_UNSUPPORTED_ERROR
  apx_error_t rc = apx_server_test_connection_publish_remote_signed_file(connection, APX_DEFINITION_ADDRESS_START,
    "TestNode1.apx", definition_size, dummy_digest, RMF_SIGNATURE_TYPE_ECDSA_P256, dummy_sig);
  CuAssertIntEquals(tc, APX_UNSUPPORTED_ERROR, rc);

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
}

typedef struct server_log_spy_tag
{
  apx_log_level_t level;
  char label[64];
  char msg[256];
  int call_count;
} server_log_spy_t;

static void spy_on_log_write(void *arg, apx_log_level_t level, const char *label, const char *msg)
{
  server_log_spy_t *spy = (server_log_spy_t *)arg;
  if (spy != NULL)
  {
    spy->level = level;
    if (label != NULL)
    {
      strncpy(spy->label, label, sizeof(spy->label) - 1);
      spy->label[sizeof(spy->label) - 1] = '\0';
    }
    if (msg != NULL)
    {
      strncpy(spy->msg, msg, sizeof(spy->msg) - 1);
      spy->msg[sizeof(spy->msg) - 1] = '\0';
    }
    spy->call_count++;
  }
}

static void test_server_log_write_varargs(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);

  server_log_spy_t spy;
  memset(&spy, 0, sizeof(spy));

  apx_server_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.server_write_log = spy_on_log_write;

  void *handle = apx_server_register_event_listener(server, &listener);
  CuAssertPtrNotNull(tc, handle);

  apx_server_log_write(server, APX_LOG_LEVEL_WARNING, "NODE_MGR", "Node '%s' rejected: error code %d", "TestNode", 42);
  CuAssertIntEquals(tc, 0, spy.call_count);

  apx_server_run(server);
  CuAssertIntEquals(tc, 1, spy.call_count);
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)spy.level);
  CuAssertStrEquals(tc, "NODE_MGR", spy.label);
  CuAssertStrEquals(tc, "Node 'TestNode' rejected: error code 42", spy.msg);

  apx_server_unregister_event_listener(server, handle);
  apx_server_delete(server);
}

typedef struct provider_change_spy_tag
{
  uint32_t old_conn_id;
  char old_node[64];
  char old_port[64];
  uint32_t new_conn_id;
  char new_node[64];
  char new_port[64];
  apx_provider_change_reason_t reason;
  int call_count;
} provider_change_spy_t;

static void spy_on_provider_changed(void *arg, uint32_t old_conn_id, apx_port_instance_t *old_provider,
  uint32_t new_conn_id, apx_port_instance_t *new_provider, apx_provider_change_reason_t reason)
{
  provider_change_spy_t *spy = (provider_change_spy_t *)arg;
  if (spy != NULL)
  {
    spy->old_conn_id = old_conn_id;
    spy->new_conn_id = new_conn_id;
    spy->reason = reason;
    spy->old_node[0] = '\0';
    spy->old_port[0] = '\0';
    spy->new_node[0] = '\0';
    spy->new_port[0] = '\0';
    if (old_provider != NULL)
    {
      apx_node_instance_t *node = apx_port_instance_parent(old_provider);
      if (node != NULL && apx_node_instance_get_name(node) != NULL)
      {
        strncpy(spy->old_node, apx_node_instance_get_name(node), sizeof(spy->old_node) - 1);
      }
      if (apx_port_instance_name(old_provider) != NULL)
      {
        strncpy(spy->old_port, apx_port_instance_name(old_provider), sizeof(spy->old_port) - 1);
      }
    }
    if (new_provider != NULL)
    {
      apx_node_instance_t *node = apx_port_instance_parent(new_provider);
      if (node != NULL && apx_node_instance_get_name(node) != NULL)
      {
        strncpy(spy->new_node, apx_node_instance_get_name(node), sizeof(spy->new_node) - 1);
      }
      if (apx_port_instance_name(new_provider) != NULL)
      {
        strncpy(spy->new_port, apx_port_instance_name(new_provider), sizeof(spy->new_port) - 1);
      }
    }
    spy->call_count++;
  }
}

static apx_server_test_connection_t *setup_apx13_provider_conn(apx_server_t *server, CuTest *tc, const char *node_name,
  const char *def_text, const uint8_t *initial_data, apx_size_t data_size, apx_node_instance_t **out_node_instance)
{
  char out_file_name[64];
  char apx_file_name[64];
  char cout_file_name[64];
  snprintf(out_file_name, sizeof(out_file_name), "%s.out", node_name);
  snprintf(apx_file_name, sizeof(apx_file_name), "%s.apx", node_name);
  snprintf(cout_file_name, sizeof(cout_file_name), "%s.cout", node_name);
  apx_size_t const def_size = (apx_size_t)strlen(def_text);

  apx_server_test_connection_t *conn = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_server_accept_connection(server, (apx_server_connection_t *)conn);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(conn));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, APX_PORT_DATA_ADDRESS_START, out_file_name, data_size));
  apx_server_test_connection_run(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, APX_DEFINITION_ADDRESS_START, apx_file_name, def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      conn, APX_DEFINITION_ADDRESS_START, (const uint8_t *)def_text, def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  apx_node_manager_t *nm = apx_server_test_connection_get_node_manager(conn);
  CuAssertPtrNotNull(tc, nm);
  apx_node_instance_t *ni = apx_node_manager_find(nm, node_name);
  CuAssertPtrNotNull(tc, ni);
  if (out_node_instance != NULL)
  {
    *out_node_instance = ni;
  }

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, cout_file_name));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(conn, APX_PORT_DATA_ADDRESS_START, initial_data, data_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);
  return conn;
}

static apx_server_test_connection_t *setup_apx13_requester_conn(apx_server_t *server, CuTest *tc, const char *node_name,
  const char *def_text, apx_node_instance_t **out_node_instance)
{
  char apx_file_name[64];
  char cin_file_name[64];
  char in_file_name[64];
  snprintf(apx_file_name, sizeof(apx_file_name), "%s.apx", node_name);
  snprintf(cin_file_name, sizeof(cin_file_name), "%s.cin", node_name);
  snprintf(in_file_name, sizeof(in_file_name), "%s.in", node_name);
  apx_size_t const def_size = (apx_size_t)strlen(def_text);

  apx_server_test_connection_t *conn = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_server_accept_connection(server, (apx_server_connection_t *)conn);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(conn));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, APX_DEFINITION_ADDRESS_START, apx_file_name, def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      conn, APX_DEFINITION_ADDRESS_START, (const uint8_t *)def_text, def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  apx_node_manager_t *nm = apx_server_test_connection_get_node_manager(conn);
  CuAssertPtrNotNull(tc, nm);
  apx_node_instance_t *ni = apx_node_manager_find(nm, node_name);
  CuAssertPtrNotNull(tc, ni);
  if (out_node_instance != NULL)
  {
    *out_node_instance = ni;
  }

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, cin_file_name));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, in_file_name));
  apx_server_test_connection_run(conn);
  return conn;
}

static void test_multiple_providers_policy_first_apx13(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  CuAssertIntEquals(tc, (int)APX_MULTIPLE_PROVIDER_POLICY_FIRST, (int)apx_server_get_multiple_provider_policy(server));

  provider_change_spy_t spy;
  memset(&spy, 0, sizeof(spy));
  apx_server_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.provider_changed = spy_on_provider_changed;
  void *listener_handle = apx_server_register_event_listener(server, &listener);
  CuAssertPtrNotNull(tc, listener_handle);

  uint8_t const data_a[UINT16_SIZE] = {0x34u, 0x12u};
  uint8_t const data_b[UINT16_SIZE] = {0x78u, 0x56u};
  apx_node_instance_t *prov_a_ni = NULL;
  apx_node_instance_t *prov_b_ni = NULL;
  apx_node_instance_t *req_ni = NULL;

  apx_server_test_connection_t *conn_a =
    setup_apx13_provider_conn(server, tc, "Provider13", m_provider13_definition, data_a, UINT16_SIZE, &prov_a_ni);
  apx_server_test_connection_t *conn_b =
    setup_apx13_provider_conn(server, tc, "Provider13B", m_provider13b_definition, data_b, UINT16_SIZE, &prov_b_ni);
  apx_server_test_connection_t *conn_req =
    setup_apx13_requester_conn(server, tc, "Requester13", m_requester13_definition, &req_ni);

  apx_server_test_connection_run(conn_a);
  apx_server_test_connection_run(conn_b);
  apx_server_test_connection_run(conn_req);
  apx_server_run(server);

  apx_node_data_t *prov_a_data = apx_node_instance_get_node_data(prov_a_ni);
  apx_node_data_t *prov_b_data = apx_node_instance_get_node_data(prov_b_ni);
  apx_node_data_t *req_data = apx_node_instance_get_node_data(req_ni);

  // Under "first" policy: Provider13 is active (cout=1), Provider13B is shadowed (cout=0), Requester13 cin=1
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_a_data, 0));
  CuAssertUIntEquals(tc, 0u, apx_node_data_get_provide_port_connection_count(prov_b_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));
  CuAssertIntEquals(tc, 0, spy.call_count);

  // Requester13 should have Provider13's data (0x1234)
  uint8_t *snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12u, snapshot[1]);
  free(snapshot);

  // Shadowed Provider13B writes new data (0x9988) -> stored in Provider13B.node_data, NOT routed to Requester13
  uint8_t const data_b2[UINT16_SIZE] = {0x88u, 0x99u};
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(conn_b, APX_PORT_DATA_ADDRESS_START, data_b2, UINT16_SIZE));
  apx_server_test_connection_run(conn_b);
  apx_server_test_connection_run(conn_req);
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12u, snapshot[1]);
  free(snapshot);

  // Now disconnect active Provider13 -> Provider13B takes over seamlessly!
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)conn_a));
  apx_server_test_connection_run(conn_b);
  apx_server_test_connection_run(conn_req);
  apx_server_run(server);

  CuAssertIntEquals(tc, 1, spy.call_count);
  CuAssertStrEquals(tc, "Provider13", spy.old_node);
  CuAssertStrEquals(tc, "VehicleSpeed", spy.old_port);
  CuAssertStrEquals(tc, "Provider13B", spy.new_node);
  CuAssertStrEquals(tc, "VehicleSpeed", spy.new_port);
  CuAssertIntEquals(tc, (int)APX_PROVIDER_CHANGE_DISCONNECT, (int)spy.reason);

  // Provider13B cout is now 1, Requester13 cin remains 1, and Requester13 has Provider13B's latest data (0x9988)
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_b_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x88u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x99u, snapshot[1]);
  free(snapshot);

  apx_server_unregister_event_listener(server, listener_handle);
  apx_server_detach_connection(server, (apx_server_connection_t *)conn_b);
  apx_server_detach_connection(server, (apx_server_connection_t *)conn_req);
  apx_server_delete(server);
}

static void test_multiple_providers_policy_last_apx13(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  apx_server_set_multiple_provider_policy(server, APX_MULTIPLE_PROVIDER_POLICY_LAST);
  CuAssertIntEquals(tc, (int)APX_MULTIPLE_PROVIDER_POLICY_LAST, (int)apx_server_get_multiple_provider_policy(server));

  provider_change_spy_t spy;
  memset(&spy, 0, sizeof(spy));
  apx_server_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &spy;
  listener.provider_changed = spy_on_provider_changed;
  void *listener_handle = apx_server_register_event_listener(server, &listener);
  CuAssertPtrNotNull(tc, listener_handle);

  uint8_t const data_a[UINT16_SIZE] = {0x34u, 0x12u};
  uint8_t const data_b[UINT16_SIZE] = {0x78u, 0x56u};
  apx_node_instance_t *prov_a_ni = NULL;
  apx_node_instance_t *prov_b_ni = NULL;
  apx_node_instance_t *req_ni = NULL;

  // Connect Provider13 and Requester13 first
  apx_server_test_connection_t *conn_a =
    setup_apx13_provider_conn(server, tc, "Provider13", m_provider13_definition, data_a, UINT16_SIZE, &prov_a_ni);
  apx_server_test_connection_t *conn_req =
    setup_apx13_requester_conn(server, tc, "Requester13", m_requester13_definition, &req_ni);

  apx_server_test_connection_run(conn_a);
  apx_server_test_connection_run(conn_req);
  apx_server_run(server);

  apx_node_data_t *prov_a_data = apx_node_instance_get_node_data(prov_a_ni);
  apx_node_data_t *req_data = apx_node_instance_get_node_data(req_ni);
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_a_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));

  // Now connect Provider13B under "last" policy -> Provider13B takes over immediately!
  apx_server_test_connection_t *conn_b =
    setup_apx13_provider_conn(server, tc, "Provider13B", m_provider13b_definition, data_b, UINT16_SIZE, &prov_b_ni);
  apx_server_test_connection_run(conn_a);
  apx_server_test_connection_run(conn_b);
  apx_server_test_connection_run(conn_req);
  apx_server_run(server);

  apx_node_data_t *prov_b_data = apx_node_instance_get_node_data(prov_b_ni);

  // Provider13 cout dropped to 0, Provider13B cout is 1, Requester13 cin stays 1!
  CuAssertUIntEquals(tc, 0u, apx_node_data_get_provide_port_connection_count(prov_a_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_b_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));

  CuAssertIntEquals(tc, 1, spy.call_count);
  CuAssertStrEquals(tc, "Provider13", spy.old_node);
  CuAssertStrEquals(tc, "Provider13B", spy.new_node);
  CuAssertIntEquals(tc, (int)APX_PROVIDER_CHANGE_TAKEOVER, (int)spy.reason);

  // Requester13 now has Provider13B's data (0x5678)
  uint8_t *snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x78u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x56u, snapshot[1]);
  free(snapshot);

  // Demoted Provider13 writes new data (0x2211) -> not routed while shadowed
  uint8_t const data_a2[UINT16_SIZE] = {0x11u, 0x22u};
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(conn_a, APX_PORT_DATA_ADDRESS_START, data_a2, UINT16_SIZE));
  apx_server_test_connection_run(conn_a);
  apx_server_test_connection_run(conn_req);
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x78u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x56u, snapshot[1]);
  free(snapshot);

  // Disconnect Provider13B -> Provider13 resumes as preferred provider!
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)conn_b));
  apx_server_test_connection_run(conn_a);
  apx_server_test_connection_run(conn_req);
  apx_server_run(server);

  CuAssertIntEquals(tc, 2, spy.call_count);
  CuAssertStrEquals(tc, "Provider13B", spy.old_node);
  CuAssertStrEquals(tc, "Provider13", spy.new_node);
  CuAssertIntEquals(tc, (int)APX_PROVIDER_CHANGE_DISCONNECT, (int)spy.reason);

  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_a_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x11u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x22u, snapshot[1]);
  free(snapshot);

  apx_server_unregister_event_listener(server, listener_handle);
  apx_server_detach_connection(server, (apx_server_connection_t *)conn_a);
  apx_server_detach_connection(server, (apx_server_connection_t *)conn_req);
  apx_server_delete(server);
}

static void test_server_max_concurrent_connections(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  CuAssertUIntEquals(
    tc, APX_SERVER_DEFAULT_MAX_CONCURRENT_CONNECTIONS, apx_server_get_max_concurrent_connections(server));

  apx_server_set_max_concurrent_connections(server, 2u);
  CuAssertUIntEquals(tc, 2u, apx_server_get_max_concurrent_connections(server));

  // Exceeding upper limit clamps to APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT
  apx_server_set_max_concurrent_connections(server, 100000u);
  CuAssertUIntEquals(
    tc, APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT, apx_server_get_max_concurrent_connections(server));

  apx_server_set_max_concurrent_connections(server, 2u);

  apx_server_test_connection_t *conn1 = apx_server_test_connection_new();
  apx_server_test_connection_t *conn2 = apx_server_test_connection_new();
  apx_server_test_connection_t *conn3 = apx_server_test_connection_new();

  apx_server_accept_connection(server, (apx_server_connection_t *)conn1);
  CuAssertUIntEquals(tc, 1u, apx_connection_manager_get_num_connections(&server->connection_manager));

  apx_server_accept_connection(server, (apx_server_connection_t *)conn2);
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  // Third connection exceeds max_concurrent_connections (2) and should not be attached
  apx_server_accept_connection(server, (apx_server_connection_t *)conn3);
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  // conn3 was rejected and not attached, so delete it
  apx_server_test_connection_delete(conn3);

  // Detach accepted connections
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)conn1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)conn2));

  apx_server_delete(server);
}

static void test_server_rejects_definition_with_mismatched_node_name(CuTest *tc)
{
  char const *apx_text = "APX/1.3\n"
                         "N\"DifferentName\"\n"
                         "R\"Value\"C:=0\n";
  apx_size_t const definition_size = (apx_size_t)strlen(apx_text);

  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);

  apx_server_test_connection_t *connection = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, connection);
  apx_server_test_connection_set_tester_protocol_version(connection, RMF_PROTOCOL_VERSION_ID_1_1);
  apx_server_accept_connection(server, (apx_server_connection_t *)connection);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(connection));
  apx_server_test_connection_run(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(
      connection, APX_DEFINITION_ADDRESS_START, "FileName.apx", definition_size));
  apx_server_test_connection_run(connection);
  apx_server_test_connection_clear_log(connection);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      connection, APX_DEFINITION_ADDRESS_START, (uint8_t const *)apx_text, definition_size));
  apx_server_test_connection_run(connection);

  apx_node_manager_t *node_manager = apx_server_test_connection_get_node_manager(connection);
  CuAssertPtrNotNull(tc, node_manager);
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(node_manager, "FileName"));
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(node_manager, "DifferentName"));

  CuAssertIntEquals(tc, 1, apx_server_test_connection_log_length(connection));
  adt_bytearray_t *nack_packet = apx_server_test_connection_get_log_packet(connection, 0);
  CuAssertPtrNotNull(tc, nack_packet);
  uint8_t const *p_data = (uint8_t const *)adt_bytearray_data(nack_packet);
  uint32_t const p_len = adt_bytearray_length(nack_packet);
  uint32_t msg_len = 0u;
  uint8_t const *next = numheader_decode32(p_data, p_data + p_len, &msg_len);
  CuAssertPtrNotNull(tc, next);
  p_data = next;
  uint32_t decoded_addr = 0u;
  bool more_bit = false;
  apx_size_t const addr_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_addr, &more_bit);
  uint32_t nack_error = 0u;
  char const *nack_name = NULL;
  apx_size_t const decoded_nack_size =
    rmf_decode_nack_cmd(p_data + addr_size, p_data + msg_len, &nack_error, &nack_name);
  CuAssertTrue(tc, decoded_nack_size >= RMF_CMD_NACK_SIZE);
  CuAssertUIntEquals(tc, (uint32_t)APX_INVALID_NAME_ERROR, nack_error);
  CuAssertPtrNotNull(tc, nack_name);
  CuAssertStrEquals(tc, "FileName", nack_name);

  apx_server_detach_connection(server, (apx_server_connection_t *)connection);
  apx_server_delete(server);
}

static void test_server_handshake_timeout_evicts_unaccepted_connections(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);
  CuAssertUIntEquals(tc, APX_SERVER_DEFAULT_HANDSHAKE_TIMEOUT_MS, apx_server_get_handshake_timeout_ms(server));

  server_log_spy_t log_spy;
  memset(&log_spy, 0, sizeof(log_spy));
  apx_server_event_listener_t listener;
  memset(&listener, 0, sizeof(listener));
  listener.arg = &log_spy;
  listener.server_write_log = spy_on_log_write;
  void *handle = apx_server_register_event_listener(server, &listener);
  CuAssertPtrNotNull(tc, handle);

  apx_server_set_max_concurrent_connections(server, 2u);
  apx_server_set_handshake_timeout_ms(server, 500u);
  CuAssertUIntEquals(tc, 500u, apx_server_get_handshake_timeout_ms(server));

  uint64_t const base_ns = UINT64_C(10000000000);
  apx_server_test_connection_t *silent = apx_server_test_connection_new();
  apx_server_test_connection_t *greeted = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, silent);
  CuAssertPtrNotNull(tc, greeted);

  apx_server_accept_connection(server, (apx_server_connection_t *)silent);
  apx_server_connection_set_connect_monotonic_time_ns((apx_server_connection_t *)silent, base_ns);
  apx_server_accept_connection(server, (apx_server_connection_t *)greeted);
  apx_server_connection_set_connect_monotonic_time_ns((apx_server_connection_t *)greeted, base_ns);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(greeted));
  apx_server_test_connection_run(greeted);
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  // Before timeout (400 ms elapsed): neither connection is evicted
  apx_connection_manager_audit_handshake_timeouts(&server->connection_manager, base_ns + UINT64_C(400000000));
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  // Past timeout (600 ms elapsed): silent connection is evicted, greeted connection remains active
  apx_connection_manager_audit_handshake_timeouts(&server->connection_manager, base_ns + UINT64_C(600000000));
  apx_server_flush_events(server);
  CuAssertUIntEquals(tc, 1u, apx_connection_manager_get_num_connections(&server->connection_manager));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)log_spy.level);
  CuAssertPtrNotNull(tc, strstr(log_spy.msg, "Handshake timeout: closing inactive connection"));
  apx_server_run(server);

  // Reclaimed slot allows a new connection to be accepted
  apx_server_test_connection_t *replacement = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, replacement);
  apx_server_accept_connection(server, (apx_server_connection_t *)replacement);
  apx_server_connection_set_connect_monotonic_time_ns((apx_server_connection_t *)replacement, base_ns);
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  // Disabling timeout (0 ms) prevents eviction of unaccepted connections
  apx_server_set_handshake_timeout_ms(server, 0u);
  apx_connection_manager_audit_handshake_timeouts(&server->connection_manager, base_ns + UINT64_C(60000000000));
  CuAssertUIntEquals(tc, 2u, apx_connection_manager_get_num_connections(&server->connection_manager));

  apx_server_detach_connection(server, (apx_server_connection_t *)greeted);
  apx_server_detach_connection(server, (apx_server_connection_t *)replacement);
  apx_server_run(server);
  apx_server_unregister_event_listener(server, handle);
  apx_server_delete(server);
}

static void test_server_multi_node_intra_client_routing_and_nack_isolation(CuTest *tc)
{
  apx_server_t *server = apx_server_new();
  CuAssertPtrNotNull(tc, server);

  apx_server_test_connection_t *conn = apx_server_test_connection_new();
  CuAssertPtrNotNull(tc, conn);
  apx_server_accept_connection(server, (apx_server_connection_t *)conn);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_send_greeting_header(conn));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  /* Publish Provider13 and Requester13 on the SAME client connection */
  uint32_t const prov_out_addr = APX_PORT_DATA_ADDRESS_START;
  uint32_t const prov_apx_addr = APX_DEFINITION_ADDRESS_START;
  uint32_t const req_apx_addr = APX_DEFINITION_ADDRESS_START + APX_DEFINITION_ADDRESS_ALIGNMENT;
  uint32_t const bad_apx_addr = APX_DEFINITION_ADDRESS_START + (2u * APX_DEFINITION_ADDRESS_ALIGNMENT);
  uint32_t const dup_apx_addr = APX_DEFINITION_ADDRESS_START + (3u * APX_DEFINITION_ADDRESS_ALIGNMENT);

  apx_size_t const prov_def_size = (apx_size_t)strlen(m_provider13_definition);
  apx_size_t const req_def_size = (apx_size_t)strlen(m_requester13_definition);
  uint8_t const init_val[UINT16_SIZE] = {0x34u, 0x12u};

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, prov_out_addr, "Provider13.out", UINT16_SIZE));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, prov_apx_addr, "Provider13.apx", prov_def_size));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, req_apx_addr, "Requester13.apx", req_def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      conn, prov_apx_addr, (uint8_t const *)m_provider13_definition, prov_def_size));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(
      conn, req_apx_addr, (uint8_t const *)m_requester13_definition, req_def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);

  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_write_remote_data(conn, prov_out_addr, init_val, UINT16_SIZE));
  apx_server_test_connection_run(conn);

  apx_node_manager_t *nm = apx_server_test_connection_get_node_manager(conn);
  CuAssertPtrNotNull(tc, nm);
  apx_node_instance_t *prov_ni = apx_node_manager_find(nm, "Provider13");
  apx_node_instance_t *req_ni = apx_node_manager_find(nm, "Requester13");
  CuAssertPtrNotNull(tc, prov_ni);
  CuAssertPtrNotNull(tc, req_ni);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, "Provider13.cout"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, "Requester13.cin"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_test_connection_request_open_local_file(conn, "Requester13.in"));
  apx_server_test_connection_run(conn);
  apx_server_run(server);

  apx_node_data_t *prov_data = apx_node_instance_get_node_data(prov_ni);
  apx_node_data_t *req_data = apx_node_instance_get_node_data(req_ni);
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_provide_port_connection_count(prov_data, 0));
  CuAssertUIntEquals(tc, 1u, apx_node_data_get_require_port_connection_count(req_data, 0));
  uint8_t *snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x34u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x12u, snapshot[1]);
  free(snapshot);

  /* Live intra-client update: Provider13 -> Requester13 on the same connection */
  uint8_t const live_val1[UINT16_SIZE] = {0x78u, 0x56u};
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_write_remote_data(conn, prov_out_addr, live_val1, UINT16_SIZE));
  apx_server_test_connection_run(conn);
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0x78u, snapshot[0]);
  CuAssertUIntEquals(tc, 0x56u, snapshot[1]);
  free(snapshot);

  /* Publish an invalid third node AND a duplicate Provider13: both must NACK without harming sibling nodes */
  char const *bad_def = "APX/1.3\nN\"BadNode\"\nP\"Broken\"???\n";
  apx_size_t const bad_def_size = (apx_size_t)strlen(bad_def);
  apx_server_test_connection_clear_log(conn);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_publish_remote_file(conn, bad_apx_addr, "BadNode.apx", bad_def_size));
  apx_server_test_connection_run(conn);
  apx_server_test_connection_clear_log(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_write_remote_data(conn, bad_apx_addr, (uint8_t const *)bad_def, bad_def_size));
  apx_server_test_connection_run(conn);
  CuAssertPtrEquals(tc, NULL, apx_node_manager_find(nm, "BadNode"));

  /* Verify NACK emitted for BadNode */
  CuAssertTrue(tc, apx_server_test_connection_log_length(conn) >= 1);
  adt_bytearray_t *nack_pkt = apx_server_test_connection_get_log_packet(conn, 0);
  uint8_t const *p_data = adt_bytearray_const_data(nack_pkt);
  apx_size_t p_len = adt_bytearray_length(nack_pkt);
  uint32_t msg_len = 0u;
  p_data = numheader_decode32(p_data, p_data + p_len, &msg_len);
  CuAssertPtrNotNull(tc, p_data);
  uint32_t decoded_addr = 0u;
  bool more_bit = false;
  apx_size_t addr_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_addr, &more_bit);
  uint32_t nack_error = 0u;
  char const *nack_name = NULL;
  CuAssertTrue(
    tc, rmf_decode_nack_cmd(p_data + addr_size, p_data + msg_len, &nack_error, &nack_name) >= RMF_CMD_NACK_SIZE);
  CuAssertStrEquals(tc, "BadNode", nack_name);

  /* Duplicate node name on the same connection must NACK with APX_NODE_ALREADY_EXISTS_ERROR */
  apx_server_test_connection_clear_log(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_server_test_connection_publish_remote_file(conn, dup_apx_addr, "Provider13.apx", prov_def_size));
  apx_server_test_connection_run(conn);
  CuAssertTrue(tc, apx_server_test_connection_log_length(conn) >= 1);
  nack_pkt = apx_server_test_connection_get_log_packet(conn, 0);
  p_data = adt_bytearray_const_data(nack_pkt);
  p_len = adt_bytearray_length(nack_pkt);
  p_data = numheader_decode32(p_data, p_data + p_len, &msg_len);
  CuAssertPtrNotNull(tc, p_data);
  addr_size = rmf_address_decode(p_data, p_data + msg_len, &decoded_addr, &more_bit);
  nack_error = 0u;
  nack_name = NULL;
  CuAssertTrue(
    tc, rmf_decode_nack_cmd(p_data + addr_size, p_data + msg_len, &nack_error, &nack_name) >= RMF_CMD_NACK_SIZE);
  CuAssertUIntEquals(tc, (uint32_t)APX_NODE_ALREADY_EXISTS_ERROR, nack_error);
  CuAssertStrEquals(tc, "Provider13", nack_name);

  /* Sibling nodes must still be intact and route live updates */
  uint8_t const live_val2[UINT16_SIZE] = {0xbcu, 0x9au};
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_server_test_connection_write_remote_data(conn, prov_out_addr, live_val2, UINT16_SIZE));
  apx_server_test_connection_run(conn);
  snapshot = apx_node_data_take_require_port_data_snapshot(req_data);
  CuAssertPtrNotNull(tc, snapshot);
  CuAssertUIntEquals(tc, 0xbcu, snapshot[0]);
  CuAssertUIntEquals(tc, 0x9au, snapshot[1]);
  free(snapshot);

  /* Clean teardown of intra-connected nodes on the same connection */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_server_detach_connection(server, (apx_server_connection_t *)conn));
  apx_server_run(server);
  apx_server_delete(server);
}
