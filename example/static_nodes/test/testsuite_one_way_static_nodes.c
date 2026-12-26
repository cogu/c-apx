/*****************************************************************************
 * \file      testsuite_one_way_static_nodes.c
 * \author    Conny Gustafsson
 * \date      2026-12-26
 * \brief     Unit tests for one-directional, purely polled static APX nodes
 *
 * Verifies:
 *   - TempSensor (provide-only: num_provide_ports == 1, num_require_ports == 0,
 *     handlers == NULL, NULL provide_init_data)
 *   - TempDisplay (require-only: num_provide_ports == 0, num_require_ports == 1,
 *     handlers == NULL, NULL require_port_offsets_u16/u32, NULL require_init_data)
 *   - Symmetric range validation on both Write and polled Read
 *   - .cout / .cin connection-count polling without callbacks
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_TempDisplay.h"
#include "ApxNode_TempSensor.h"
#include "CuTest.h"
#include "apx/cfg.h"
#include "apx/client.h"
#include "apx/client_test_connection.h"
#include "apx/node_data.h"
#include "apx/node_instance.h"
#include "pack.h"
#include <stdlib.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void test_temp_sensor_provide_only_polled(CuTest *tc);
static void test_temp_display_require_only_polled(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_one_way_static_nodes(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_temp_sensor_provide_only_polled);
  SUITE_ADD_TEST(suite, test_temp_display_require_only_polled);
  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void test_temp_sensor_provide_only_polled(CuTest *tc)
{
  ApxNode_Detach_TempSensor();
  CuAssertIntEquals(tc, APX_NULL_PTR_ERROR, ApxNode_Write_TempSensor_Temperature(0));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Attach_TempSensor(NULL));

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempSensor(client));
  CuAssertPtrNotNull(tc, ApxNode_GetNodeInstance_TempSensor());
  CuAssertFalse(tc, ApxNode_IsConnected_TempSensor());
  CuAssertFalse(tc, ApxNode_IsConnected_TempSensor_Temperature());

  // Range bounds
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_TempSensor_Temperature(-401));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_TempSensor_Temperature(1251));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_TempSensor_Temperature(-400));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_TempSensor_Temperature(1250));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_TempSensor_Temperature(-125));

  uint8_t *wire = apx_node_data_take_provide_port_data_snapshot(
    apx_node_instance_get_node_data(ApxNode_GetNodeInstance_TempSensor()));
  CuAssertPtrNotNull(tc, wire);
  CuAssertIntEquals(tc, -125, cutil_unpack_i16_le(wire));
  free(wire);

  // Connect and observe .cout polling with handlers == NULL
  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "TempSensor.apx"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "TempSensor.out"));

  uint32_t const cout_addr = APX_PORT_COUNT_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cout_addr, "TempSensor.cout", 2u));
  apx_client_test_connection_run(conn);

  uint8_t const count_one[2] = {0x01u, 0x00u};
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cout_addr, count_one, 2u));
  CuAssertTrue(tc, ApxNode_IsConnected_TempSensor());
  CuAssertTrue(tc, ApxNode_IsConnected_TempSensor_Temperature());
  CuAssertUIntEquals(tc, 1u, ApxNode_GetConnectionCount_TempSensor_Temperature());

  ApxNode_Detach_TempSensor();
  apx_client_delete(client);
}

static void test_temp_display_require_only_polled(CuTest *tc)
{
  ApxNode_Detach_TempDisplay();
  TempDisplay_Temperature_t temp = 99;
  CuAssertIntEquals(tc, APX_NULL_PTR_ERROR, ApxNode_Read_TempDisplay_Temperature(&temp));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Read_TempDisplay_Temperature(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Attach_TempDisplay(NULL));

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempDisplay(client));
  CuAssertPtrNotNull(tc, ApxNode_GetNodeInstance_TempDisplay());
  CuAssertFalse(tc, ApxNode_IsConnected_TempDisplay());

  // Initial zero-filled buffer reads as 0
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_TempDisplay_Temperature(&temp));
  CuAssertIntEquals(tc, 0, temp);

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "TempDisplay.apx"));

  uint32_t const cin_addr = APX_PORT_COUNT_ADDRESS_START;
  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cin_addr, "TempDisplay.cin", 2u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, in_addr, "TempDisplay.in", 2u));
  apx_client_test_connection_run(conn);

  uint8_t const count_one[2] = {0x01u, 0x00u};
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cin_addr, count_one, 2u));
  CuAssertFalse(tc, ApxNode_IsConnected_TempDisplay()); // Still waiting for initial TempDisplay.in write
  CuAssertTrue(tc, ApxNode_IsConnected_TempDisplay_Temperature());

  // Valid wire value (-125) synchronizes TempDisplay.in and is polled cleanly without callbacks or offset table
  uint8_t wire[2];
  cutil_pack_i16_le(&wire[0], -125);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr, wire, 2u));
  CuAssertTrue(tc, ApxNode_IsConnected_TempDisplay());
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_TempDisplay_Temperature(&temp));
  CuAssertIntEquals(tc, -125, temp);

  // Out-of-range wire value (1251) rejected on Read without modifying output
  cutil_pack_i16_le(&wire[0], 1251);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr, wire, 2u));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_TempDisplay_Temperature(&temp));
  CuAssertIntEquals(tc, -125, temp);

  ApxNode_Detach_TempDisplay();
  apx_client_delete(client);
}
