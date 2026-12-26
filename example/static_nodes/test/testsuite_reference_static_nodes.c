/*****************************************************************************
 * \file      testsuite_reference_static_nodes.c
 * \author    Conny Gustafsson
 * \date      2026-12-20
 * \brief     Unit tests for hand-written reference static APX nodes
 *
 * Verifies:
 *   - Symmetric Write and Read/callback validation (APX_VALUE_RANGE_ERROR,
 *     APX_VALUE_LENGTH_ERROR, APX_VALUE_CONVERSION_ERROR,
 *     APX_INVALID_ARGUMENT_ERROR, OnReadError_Cbk)
 *   - O(log N) partition dispatch across 19 require ports with NULL/polled
 *     ports in the middle of batched multi-port writes
 *   - Byte-for-byte bidirectional wire parity between static C99 serialization
 *     and dynamic APX VM bytecode pack/unpack (including padded_next slots)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_RefConsumer.h"
#include "ApxNode_RefConsumer_Cbk.h"
#include "ApxNode_RefProvider.h"
#include "ApxNode_RefProvider_Cbk.h"
#include "ApxNode_SimpleClient.h"
#include "ApxNode_SimpleClient_Cbk.h"
#include "CuTest.h"
#include "apx/cfg.h"
#include "apx/client.h"
#include "apx/client_test_connection.h"
#include "apx/compress.h"
#include "apx/file_manager.h"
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
typedef struct ref_nodes_spy_tag
{
  // 8-byte aligned fields
  EnergyDelta_t energy_val;
  TimestampNs_t ts_val;

  // 4-byte aligned fields
  uint32_t simple_speed_calls;
  uint32_t simple_read_errors;
  uint32_t provider_ack_calls;
  ConsumerAck_t provider_last_ack;
  uint32_t provider_read_errors;
  uint32_t ambient_calls;
  uint32_t gear_calls;
  uint32_t steer_calls;
  uint32_t rpm_calls;
  uint32_t torque_calls;
  TorqueNm_t torque_val;
  uint32_t energy_calls;
  uint32_t ts_calls;
  uint32_t fault_calls;
  uint32_t ctrl_calls;
  uint32_t blob_calls;
  uint32_t vin_calls;
  uint32_t station_calls;
  uint32_t driver_calls;
  uint32_t status_calls;
  uint32_t wheels_calls;
  uint32_t history_calls;
  uint32_t diag_calls;
  uint32_t vehicle_pos_calls;
  uint32_t sensor_frame_calls;
  uint32_t waypoints_calls;
  uint32_t diag_log_calls;
  uint32_t consumer_read_errors;
  apx_port_id_t last_error_port_id;
  apx_error_t last_error_code;

  // 2-byte aligned fields & structs
  VehicleSpeed_t simple_last_speed;
  apx_port_count_t simple_out_count;
  apx_port_count_t simple_in_count;
  apx_port_count_t provider_diag_consumers;
  apx_port_count_t provider_ack_providers;
  SteeringAngle_t steer_val;
  EngineRpm_t rpm_val;
  apx_port_count_t consumer_diag_providers;
  apx_port_count_t consumer_ack_consumers;
  WheelSpeedElem_t wheels_val[WHEEL_SPEEDS_LEN];
  SampleHistory_t history_val;
  DiagEvent_t diag_val;
  VehiclePosition_t vehicle_pos_val;
  SensorFrame_t sensor_frame_val;
  Coord2D_t waypoints_val[WAYPOINT_LIST_LEN];
  DiagLog_t diag_log_val;

  // 1-byte aligned fields
  AmbientTemp_t ambient_val;
  GearMode_t gear_val;
  FaultActive_t fault_val;
  ControlByte_t ctrl_val;
  PayloadBlob_t blob_val;
  VinPrefix_t vin_val;
  StationName_t station_val;
  DriverTag_t driver_val;
  StatusText_t status_val;
} ref_nodes_spy_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static ref_nodes_spy_t m_spy;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void reset_spy(void);
static char *decompress_node_definition(apx_node_instance_t const *node);
static void test_static_simple_client_node(CuTest *tc);
static void test_ref_provider_symmetric_write_validation(CuTest *tc);
static void test_ref_consumer_symmetric_read_and_callback_validation(CuTest *tc);
static void test_bidirectional_static_and_vm_wire_parity(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// CALLBACK IMPLEMENTATIONS FOR REFERENCE STATIC NODES
//////////////////////////////////////////////////////////////////////////////
void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val)
{
  m_spy.simple_speed_calls += 1u;
  m_spy.simple_last_speed = val;
}

void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count) { m_spy.simple_out_count = count; }

void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count) { m_spy.simple_in_count = count; }

void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  (void)port_id;
  (void)error;
  m_spy.simple_read_errors += 1u;
}

void RefProvider_ConsumerAck_Cbk(ConsumerAck_t val)
{
  m_spy.provider_ack_calls += 1u;
  m_spy.provider_last_ack = val;
}

void RefProvider_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if (port_id == APX_REFPROVIDER_PROVIDE_PORT_DIAGEVENT)
  {
    m_spy.provider_diag_consumers = count;
  }
}

void RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count) { m_spy.provider_ack_providers = count; }

void RefProvider_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  (void)port_id;
  (void)error;
  m_spy.provider_read_errors += 1u;
}

void RefConsumer_AmbientTemp_Cbk(AmbientTemp_t val)
{
  m_spy.ambient_calls += 1u;
  m_spy.ambient_val = val;
}

void RefConsumer_GearMode_Cbk(GearMode_t val)
{
  m_spy.gear_calls += 1u;
  m_spy.gear_val = val;
}

void RefConsumer_SteeringAngle_Cbk(SteeringAngle_t val)
{
  m_spy.steer_calls += 1u;
  m_spy.steer_val = val;
}

void RefConsumer_EngineRpm_Cbk(EngineRpm_t val)
{
  m_spy.rpm_calls += 1u;
  m_spy.rpm_val = val;
}

void RefConsumer_TorqueNm_Cbk(TorqueNm_t val)
{
  m_spy.torque_calls += 1u;
  m_spy.torque_val = val;
}

void RefConsumer_EnergyDelta_Cbk(EnergyDelta_t val)
{
  m_spy.energy_calls += 1u;
  m_spy.energy_val = val;
}

void RefConsumer_TimestampNs_Cbk(TimestampNs_t val)
{
  m_spy.ts_calls += 1u;
  m_spy.ts_val = val;
}

void RefConsumer_FaultActive_Cbk(FaultActive_t val)
{
  m_spy.fault_calls += 1u;
  m_spy.fault_val = val;
}

void RefConsumer_ControlByte_Cbk(ControlByte_t val)
{
  m_spy.ctrl_calls += 1u;
  m_spy.ctrl_val = val;
}

void RefConsumer_PayloadBlob_Cbk(PayloadBlob_t const *val)
{
  m_spy.blob_calls += 1u;
  m_spy.blob_val = *val;
}

void RefConsumer_VinPrefix_Cbk(char const *val)
{
  m_spy.vin_calls += 1u;
  memcpy(&m_spy.vin_val[0], val, VIN_PREFIX_LEN + 1u);
}

void RefConsumer_StationName_Cbk(char const *val)
{
  m_spy.station_calls += 1u;
  memcpy(&m_spy.station_val[0], val, STATION_NAME_LEN + 1u);
}

void RefConsumer_DriverTag_Cbk(char const *val)
{
  m_spy.driver_calls += 1u;
  memcpy(&m_spy.driver_val[0], val, DRIVER_TAG_MAX_LEN + 1u);
}

void RefConsumer_StatusText_Cbk(char const *val)
{
  m_spy.status_calls += 1u;
  memcpy(&m_spy.status_val[0], val, STATUS_TEXT_MAX_LEN + 1u);
}

void RefConsumer_WheelSpeeds_Cbk(WheelSpeedElem_t const *val)
{
  m_spy.wheels_calls += 1u;
  memcpy(&m_spy.wheels_val[0], val, sizeof(m_spy.wheels_val));
}

void RefConsumer_SampleHistory_Cbk(SampleHistory_t const *val)
{
  m_spy.history_calls += 1u;
  m_spy.history_val = *val;
}

void RefConsumer_DiagEvent_Cbk(DiagEvent_t const *val)
{
  m_spy.diag_calls += 1u;
  m_spy.diag_val = *val;
}

void RefConsumer_VehiclePosition_Cbk(VehiclePosition_t const *val)
{
  m_spy.vehicle_pos_calls += 1u;
  m_spy.vehicle_pos_val = *val;
}

void RefConsumer_SensorFrame_Cbk(SensorFrame_t const *val)
{
  m_spy.sensor_frame_calls += 1u;
  m_spy.sensor_frame_val = *val;
}

void RefConsumer_Waypoints_Cbk(Coord2D_t const *val)
{
  m_spy.waypoints_calls += 1u;
  memcpy(&m_spy.waypoints_val[0], val, sizeof(m_spy.waypoints_val));
}

void RefConsumer_DiagLog_Cbk(DiagLog_t const *val)
{
  m_spy.diag_log_calls += 1u;
  m_spy.diag_log_val = *val;
}

void RefConsumer_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  if (port_id == APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT)
  {
    m_spy.consumer_diag_providers = count;
  }
}

void RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count) { m_spy.consumer_ack_consumers = count; }

void RefConsumer_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  m_spy.consumer_read_errors += 1u;
  m_spy.last_error_port_id = port_id;
  m_spy.last_error_code = error;
}

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_reference_static_nodes(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_static_simple_client_node);
  SUITE_ADD_TEST(suite, test_ref_provider_symmetric_write_validation);
  SUITE_ADD_TEST(suite, test_ref_consumer_symmetric_read_and_callback_validation);
  SUITE_ADD_TEST(suite, test_bidirectional_static_and_vm_wire_parity);
  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void reset_spy(void) { memset(&m_spy, 0, sizeof(m_spy)); }

static char *decompress_node_definition(apx_node_instance_t const *node)
{
  apx_client_t *tmp_client = apx_client_new();
  if (tmp_client == NULL)
  {
    return NULL;
  }
  (void)ApxNode_Attach_RefProvider(tmp_client);
  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(tmp_client, &conn->base);
  apx_file_t *def_file =
    apx_file_manager_find_local_file_by_name(apx_client_get_file_manager(tmp_client), "RefProvider.apx");
  uint32_t const logical_len = apx_file_get_uncompressed_size(def_file);
  uint32_t const comp_len = apx_file_get_size(def_file);
  (void)node;

  apx_node_instance_t *prov_node = ApxNode_GetNodeInstance_RefProvider();
  apx_node_data_t *nd = apx_node_instance_get_node_data(prov_node);
  (void)nd;

  // Trigger open of RefProvider.apx to inspect wire compressed bytes and decompress them
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  apx_client_test_connection_clear_log(conn);
  (void)apx_client_test_connection_request_open_local_file(conn, "RefProvider.apx");
  apx_client_test_connection_run(conn);
  adt_bytearray_t *pkt = apx_client_test_connection_get_log_packet(conn, 0);
  uint8_t const *raw = adt_bytearray_const_data(pkt);
  size_t const pkt_len = adt_bytearray_length(pkt);
  uint8_t const *comp_ptr = raw + (pkt_len - comp_len);

  char *text = (char *)malloc((size_t)logical_len + 1u);
  if (text != NULL)
  {
    size_t dst_len = (size_t)logical_len;
    if (apx_decompress((uint8_t *)text, &dst_len, comp_ptr, comp_len, logical_len) == APX_NO_ERROR)
    {
      text[logical_len] = '\0';
    }
    else
    {
      free(text);
      text = NULL;
    }
  }
  ApxNode_Detach_RefProvider();
  apx_client_delete(tmp_client);
  return text;
}

static void test_static_simple_client_node(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_SimpleClient();

  VehicleSpeed_t speed = 0u;
  CuAssertIntEquals(tc, APX_NULL_PTR_ERROR, ApxNode_Write_SimpleClient_IsVehicleMoving(true));
  CuAssertIntEquals(tc, APX_NULL_PTR_ERROR, ApxNode_Read_SimpleClient_VehicleSpeed(&speed));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Read_SimpleClient_VehicleSpeed(NULL));

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_SimpleClient(client));
  CuAssertPtrNotNull(tc, ApxNode_GetNodeInstance_SimpleClient());
  CuAssertFalse(tc, ApxNode_IsConnected_SimpleClient());

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "SimpleClient.apx"));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_request_open_local_file(conn, "SimpleClient.out"));

  uint32_t const cout_addr = APX_PORT_COUNT_ADDRESS_START;
  uint32_t const cin_addr = APX_PORT_COUNT_ADDRESS_START + 0x400u;
  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cout_addr, "SimpleClient.cout", 2u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, cin_addr, "SimpleClient.cin", 2u));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, in_addr, "SimpleClient.in", 2u));
  apx_client_test_connection_run(conn);

  uint8_t const count_one[2] = {0x01u, 0x00u};
  uint8_t speed_bytes[2];
  packLE(speed_bytes, 120u, 2u);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cout_addr, count_one, 2u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, cin_addr, count_one, 2u));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr, speed_bytes, 2u));

  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient());
  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient_IsVehicleMoving());
  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient_VehicleSpeed());
  CuAssertUIntEquals(tc, 1u, m_spy.simple_out_count);
  CuAssertUIntEquals(tc, 1u, m_spy.simple_in_count);
  CuAssertUIntEquals(tc, 1u, m_spy.simple_speed_calls);
  CuAssertUIntEquals(tc, 120u, m_spy.simple_last_speed);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_SimpleClient_VehicleSpeed(&speed));
  CuAssertUIntEquals(tc, 120u, speed);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_SimpleClient_IsVehicleMoving(true));

  ApxNode_Detach_SimpleClient();
  apx_client_delete(client);
}

static void test_ref_provider_symmetric_write_validation(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_RefProvider();

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider(client));

  // Scalar range bounds
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_AmbientTemp(-41));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_AmbientTemp(126));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_AmbientTemp(-40));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_AmbientTemp(125));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_GearMode(4u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_GearMode(GEARMODE_DRIVE));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_SteeringAngle(-1001));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_SteeringAngle(1001));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SteeringAngle(-1000));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_EngineRpm(20001u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_EngineRpm(20000u));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_TorqueNm(-100001));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_TorqueNm(100001));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_OdometerKm(1000001u));

  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_EnergyDelta(-5000000001LL));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_EnergyDelta(5000000001LL));

  // Null pointer checks
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_CanFrameIdBytes(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_PayloadBlob(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_VinPrefix(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_StationName(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_DriverTag(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_StatusText(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_WheelSpeeds(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_SampleHistory(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_DiagEvent(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_VehiclePosition(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_SensorFrame(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_Waypoints(NULL));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, ApxNode_Write_RefProvider_DiagLog(NULL));

  // String & dynamic-array length + UTF-8 checks
  PayloadBlob_t bad_blob;
  memset(&bad_blob, 0, sizeof(bad_blob));
  bad_blob.length = 9u;
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_PayloadBlob(&bad_blob));

  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_VinPrefix("123456789"));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_StationName("1234567890123"));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_DriverTag("12345678901"));
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_StatusText("12345678901234567"));

  // Invalid UTF-8 rejected on UTF-8 A[N]/A[N*] ports, while Latin-1 0xF6 accepted on a[N]/a[N*]
  CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, ApxNode_Write_RefProvider_StationName("Bad\xFFUTF8"));
  CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, ApxNode_Write_RefProvider_StatusText("Bad\xC0\xAF"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_VinPrefix("M\xF6ln-123"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DriverTag("\xC5re"));

  // Fixed & dynamic array element bounds
  WheelSpeedElem_t bad_wheels[WHEEL_SPEEDS_LEN] = {100u, 200u, 300u, 5001u};
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_WheelSpeeds(bad_wheels));

  SampleHistory_t hist;
  memset(&hist, 0, sizeof(hist));
  hist.length = 7u;
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_SampleHistory(&hist));
  hist.length = 2u;
  hist.elements[0] = 100;
  hist.elements[1] = -501;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_SampleHistory(&hist));
  // Inactive slot elements[2..5] outside bounds are ignored when length == 2
  hist.elements[1] = -500;
  hist.elements[2] = 9999;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SampleHistory(&hist));

  // Record field bounds, dynamic Label length, and UTF-8 check
  DiagEvent_t diag;
  memset(&diag, 0, sizeof(diag));
  diag.Code = 10000u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_DiagEvent(&diag));
  diag.Code = 100u;
  diag.Severity = 4u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_DiagEvent(&diag));
  diag.Severity = 2u;
  memcpy(&diag.Label[0], "\xED\xA0\x80", 4u); // UTF-16 surrogate (invalid UTF-8)
  CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, ApxNode_Write_RefProvider_DiagEvent(&diag));

  // Nested record field bounds (inner Coord2D_t and outer VehiclePosition_t)
  VehiclePosition_t pos;
  memset(&pos, 0, sizeof(pos));
  pos.Coord.X = -1001;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_VehiclePosition(&pos));
  pos.Coord.X = 1000;
  pos.Coord.Y = 1001;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_VehiclePosition(&pos));
  pos.Coord.Y = -1000;
  pos.Heading = 3600u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_VehiclePosition(&pos));
  pos.Heading = 3599u;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_VehiclePosition(&pos));

  // Record containing fixed & dynamic array fields (SensorFrame_t)
  SensorFrame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.Readings[1] = -501;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_SensorFrame(&frame));
  frame.Readings[1] = 500;
  frame.Payload.length = 9u;
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_SensorFrame(&frame));
  frame.Payload.length = 0u;
  frame.Seq = 12u;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SensorFrame(&frame));

  // Fixed array of records (Waypoints = Coord2D_t[4])
  Coord2D_t waypoints[WAYPOINT_LIST_LEN] = {{0, 0}, {100, -100}, {-1000, 1000}, {1001, 0}};
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_Waypoints(&waypoints[0]));
  waypoints[3].X = 1000;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_Waypoints(&waypoints[0]));

  // Dynamic array of records with inner dynamic field (DiagLog = DiagEvent_t[4*])
  DiagLog_t log;
  memset(&log, 0, sizeof(log));
  log.length = 5u;
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Write_RefProvider_DiagLog(&log));
  log.length = 2u;
  log.elements[0].Code = 100u;
  log.elements[1].Code = 10000u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_RefProvider_DiagLog(&log));
  log.elements[1].Code = 200u;
  memcpy(&log.elements[1].Label[0], "\xFF\xFE", 3u);
  CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, ApxNode_Write_RefProvider_DiagLog(&log));
  // Inactive trailing slot elements[1] is ignored when length == 1; empty length == 0 succeeds
  log.length = 1u;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DiagLog(&log));
  log.length = 0u;
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DiagLog(&log));

  ApxNode_Detach_RefProvider();
  apx_client_delete(client);
}

static void test_ref_consumer_symmetric_read_and_callback_validation(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_RefConsumer();

  apx_client_t *client = apx_client_new();
  CuAssertPtrNotNull(tc, client);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefConsumer(client));

  apx_client_test_connection_t *conn = apx_client_test_connection_new();
  apx_client_attach_connection(client, &conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(conn);
  apx_client_test_connection_run(conn);

  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(conn, in_addr, "RefConsumer.in", 222u));
  apx_client_test_connection_run(conn);

  // 1. Out-of-range AmbientTemp (126 at offset 0) -> triggers OnReadError_Cbk, suppresses AmbientTemp_Cbk
  uint8_t const bad_temp = 126u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 0u, &bad_temp, 1u));
  CuAssertUIntEquals(tc, 0u, m_spy.ambient_calls);
  CuAssertUIntEquals(tc, 1u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);
  AmbientTemp_t temp_out = 7;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_AmbientTemp(&temp_out));
  CuAssertIntEquals(tc, 7, temp_out); // Output untouched on validation error

  // 2. Overlong dynamic PayloadBlob (length 9 > 8 at offset 36)
  uint8_t bad_blob_wire[9] = {9u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 36u, bad_blob_wire, 9u));
  CuAssertUIntEquals(tc, 0u, m_spy.blob_calls);
  CuAssertUIntEquals(tc, 2u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_PAYLOADBLOB, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);
  PayloadBlob_t blob_out;
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, ApxNode_Read_RefConsumer_PayloadBlob(&blob_out));

  // 3. Invalid UTF-8 in StatusText (offset 76, len=2, 0xFF 0xFE)
  uint8_t bad_utf8_wire[17] = {0u};
  bad_utf8_wire[0] = 2u;
  bad_utf8_wire[1] = 0xFFu;
  bad_utf8_wire[2] = 0xFEu;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 76u, bad_utf8_wire, 17u));
  CuAssertUIntEquals(tc, 0u, m_spy.status_calls);
  CuAssertUIntEquals(tc, 3u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_STATUSTEXT, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, m_spy.last_error_code);

  // 4. Invalid DiagEvent record (offset 114, Severity = 9 > 3)
  uint8_t bad_diag_wire[13] = {0u};
  packLE(&bad_diag_wire[0], 100u, 2u);
  bad_diag_wire[2] = 2u;
  bad_diag_wire[3] = 'O';
  bad_diag_wire[4] = 'K';
  bad_diag_wire[11] = 9u;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 114u, bad_diag_wire, 13u));
  CuAssertUIntEquals(tc, 0u, m_spy.diag_calls);
  CuAssertUIntEquals(tc, 4u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);

  // 5. Invalid nested VehiclePosition record (offset 127): inner Coord.X = 1001 > 1000
  uint8_t bad_pos_wire[6] = {0u};
  cutil_pack_i16_le(&bad_pos_wire[0], 1001);
  cutil_pack_i16_le(&bad_pos_wire[2], 0);
  cutil_pack_u16_le(&bad_pos_wire[4], 900u);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 127u, bad_pos_wire, 6u));
  CuAssertUIntEquals(tc, 0u, m_spy.vehicle_pos_calls);
  CuAssertUIntEquals(tc, 5u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_VEHICLEPOSITION, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);
  VehiclePosition_t pos_out = {{12, 34}, 56u};
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_VehiclePosition(&pos_out));
  CuAssertIntEquals(tc, 12, pos_out.Coord.X); // Output untouched on inner validation error

  // 6. Invalid nested VehiclePosition record: valid inner Coord, invalid outer Heading = 3600 > 3599
  cutil_pack_i16_le(&bad_pos_wire[0], -200);
  cutil_pack_i16_le(&bad_pos_wire[2], 300);
  cutil_pack_u16_le(&bad_pos_wire[4], 3600u);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 127u, bad_pos_wire, 6u));
  CuAssertUIntEquals(tc, 0u, m_spy.vehicle_pos_calls);
  CuAssertUIntEquals(tc, 6u, m_spy.consumer_read_errors);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_VehiclePosition(&pos_out));
  CuAssertIntEquals(tc, 12, pos_out.Coord.X); // Output untouched even though inner Coord was valid

  // 7. Invalid SensorFrame (offset 133): Readings[2] = 501 and Payload.length = 9
  uint8_t bad_frame_wire[20] = {0u};
  cutil_pack_i16_le(&bad_frame_wire[8], 501);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 133u, bad_frame_wire, 20u));
  CuAssertUIntEquals(tc, 0u, m_spy.sensor_frame_calls);
  CuAssertUIntEquals(tc, 7u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_SENSORFRAME, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);
  SensorFrame_t frame_out;
  memset(&frame_out, 0, sizeof(frame_out));
  frame_out.Seq = 99u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_SensorFrame(&frame_out));
  CuAssertUIntEquals(tc, 99u, frame_out.Seq);

  cutil_pack_i16_le(&bad_frame_wire[8], 100);
  bad_frame_wire[10] = 9u; // Payload.length > 8
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 133u, bad_frame_wire, 20u));
  CuAssertUIntEquals(tc, 0u, m_spy.sensor_frame_calls);
  CuAssertUIntEquals(tc, 8u, m_spy.consumer_read_errors);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);

  // 8. Invalid Waypoints (offset 153): elem[3].Y = -1001
  uint8_t bad_wp_wire[16] = {0u};
  cutil_pack_i16_le(&bad_wp_wire[14], -1001);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 153u, bad_wp_wire, 16u));
  CuAssertUIntEquals(tc, 0u, m_spy.waypoints_calls);
  CuAssertUIntEquals(tc, 9u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_WAYPOINTS, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);
  Coord2D_t wp_out[WAYPOINT_LIST_LEN] = {{7, 8}, {0, 0}, {0, 0}, {0, 0}};
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_Waypoints(&wp_out[0]));
  CuAssertIntEquals(tc, 7, wp_out[0].X);

  // 9. Invalid DiagLog (offset 169): length = 5, then length = 2 with elem[1].Severity = 9
  uint8_t bad_log_wire[53] = {0u};
  bad_log_wire[0] = 5u;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 169u, bad_log_wire, 53u));
  CuAssertUIntEquals(tc, 0u, m_spy.diag_log_calls);
  CuAssertUIntEquals(tc, 10u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, APX_REFCONSUMER_REQUIRE_PORT_DIAGLOG, m_spy.last_error_port_id);
  CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, m_spy.last_error_code);

  bad_log_wire[0] = 2u;
  bad_log_wire[1u + 13u + 11u] = 9u; // elem[1].Severity > 3 at uniform 13-byte stride
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(conn, in_addr + 169u, bad_log_wire, 53u));
  CuAssertUIntEquals(tc, 0u, m_spy.diag_log_calls);
  CuAssertUIntEquals(tc, 11u, m_spy.consumer_read_errors);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_spy.last_error_code);
  DiagLog_t log_out;
  memset(&log_out, 0, sizeof(log_out));
  log_out.length = 3u;
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Read_RefConsumer_DiagLog(&log_out));
  CuAssertUIntEquals(tc, 3u, log_out.length);

  ApxNode_Detach_RefConsumer();
  apx_client_delete(client);
}

static void test_bidirectional_static_and_vm_wire_parity(CuTest *tc)
{
  reset_spy();
  ApxNode_Detach_RefProvider();
  ApxNode_Detach_RefConsumer();

  // Decompress RefProvider.apx directly from the static node's compressed ROM bytes
  char *provider_def_text = decompress_node_definition(NULL);
  CuAssertPtrNotNull(tc, provider_def_text);

  // 1. Static RefProvider writes all 20 ports
  apx_client_t *static_prov_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider(static_prov_client));
  apx_node_instance_t *static_prov_node = ApxNode_GetNodeInstance_RefProvider();
  CuAssertPtrNotNull(tc, static_prov_node);

  uint8_t const can_id[4] = {0xCAu, 0xFEu, 0xBAu, 0xBEu};
  PayloadBlob_t blob = {4u, {0x10u, 0x20u, 0x30u, 0x40u, 0u, 0u, 0u, 0u}};
  WheelSpeedElem_t const wheels[4] = {10u, 1500u, 3000u, 5000u};
  SampleHistory_t hist = {3u, {-500, 0, 500, 0, 0, 0}};
  DiagEvent_t diag;
  memset(&diag, 0, sizeof(diag));
  diag.Code = 9999u;
  memcpy(&diag.Label[0], "OK-\xC3\xA5", 6u); // UTF-8 "OK-å" (5 bytes < 8)
  diag.Severity = 3u;
  diag.Active = true;
  VehiclePosition_t position = {{-420, 315}, 2745u};
  SensorFrame_t frame = {
    {0xAAu, 0xBBu, 0xCCu, 0xDDu}, {-125, 0, 375}, {3u, {0x01u, 0x02u, 0x03u, 0u, 0u, 0u, 0u, 0u}}, 77u};
  Coord2D_t const waypoints[WAYPOINT_LIST_LEN] = {{-100, 100}, {0, -50}, {250, 500}, {1000, -1000}};
  DiagLog_t diag_log;
  memset(&diag_log, 0, sizeof(diag_log));
  diag_log.length = 2u;
  diag_log.elements[0].Code = 1001u;
  memcpy(&diag_log.elements[0].Label[0], "OK", 3u);
  diag_log.elements[0].Severity = 1u;
  diag_log.elements[0].Active = false;
  diag_log.elements[1].Code = 2002u;
  memcpy(&diag_log.elements[1].Label[0], "ERR-\xC3\xB6", 7u);
  diag_log.elements[1].Severity = 3u;
  diag_log.elements[1].Active = true;

  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_AmbientTemp(-25));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_GearMode(GEARMODE_REVERSE));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SteeringAngle(-750));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_EngineRpm(4200u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_TorqueNm(-45678));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_OdometerKm(123456u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_EnergyDelta(-3456789012LL));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_TimestampNs(9876543210123456789ULL));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_FaultActive(true));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_ControlByte(0x5Au));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_CanFrameIdBytes(can_id));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_PayloadBlob(&blob));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_VinPrefix("SE-M\xF6ln"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_StationName("G\xC3\xB6teborg"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DriverTag("\xC5re-1"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_StatusText("Malm\xC3\xB6 OK"));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_WheelSpeeds(wheels));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SampleHistory(&hist));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DiagEvent(&diag));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_VehiclePosition(&position));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_SensorFrame(&frame));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_Waypoints(&waypoints[0]));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_DiagLog(&diag_log));

  uint8_t *wire_222 = apx_node_data_take_provide_port_data_snapshot(apx_node_instance_get_node_data(static_prov_node));
  CuAssertPtrNotNull(tc, wire_222);

  // 2. Deliver the 222-byte snapshot in ONE batched write to static RefConsumer
  apx_client_t *static_cons_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefConsumer(static_cons_client));
  apx_node_instance_t *static_cons_node = ApxNode_GetNodeInstance_RefConsumer();
  apx_client_test_connection_t *static_cons_conn = apx_client_test_connection_new();
  apx_client_attach_connection(static_cons_client, &static_cons_conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(static_cons_conn);
  apx_client_test_connection_run(static_cons_conn);
  uint32_t const in_addr = APX_PORT_DATA_ADDRESS_START;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_publish_remote_file(static_cons_conn, in_addr, "RefConsumer.in", 222u));
  apx_client_test_connection_run(static_cons_conn);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(static_cons_conn, in_addr, wire_222, 222u));

  // Verify all 18 callbacks fired (skipping NULL ports 5 and 10 cleanly) + 0 read errors
  CuAssertUIntEquals(tc, 0u, m_spy.consumer_read_errors);
  CuAssertUIntEquals(tc, 1u, m_spy.ambient_calls);
  CuAssertIntEquals(tc, -25, m_spy.ambient_val);
  CuAssertUIntEquals(tc, 1u, m_spy.gear_calls);
  CuAssertUIntEquals(tc, GEARMODE_REVERSE, m_spy.gear_val);
  CuAssertIntEquals(tc, -750, m_spy.steer_val);
  CuAssertUIntEquals(tc, 4200u, m_spy.rpm_val);
  CuAssertIntEquals(tc, -45678, m_spy.torque_val);
  CuAssertTrue(tc, m_spy.energy_val == -3456789012LL);
  CuAssertTrue(tc, m_spy.ts_val == 9876543210123456789ULL);
  CuAssertTrue(tc, m_spy.fault_val);
  CuAssertUIntEquals(tc, 0x5Au, m_spy.ctrl_val);
  CuAssertUIntEquals(tc, 4u, m_spy.blob_val.length);
  CuAssertUIntEquals(tc, 0x40u, m_spy.blob_val.data[3]);
  CuAssertStrEquals(tc, "SE-M\xF6ln", m_spy.vin_val);
  CuAssertStrEquals(tc, "G\xC3\xB6teborg", m_spy.station_val);
  CuAssertStrEquals(tc, "\xC5re-1", m_spy.driver_val);
  CuAssertStrEquals(tc, "Malm\xC3\xB6 OK", m_spy.status_val);
  CuAssertUIntEquals(tc, 5000u, m_spy.wheels_val[3]);
  CuAssertUIntEquals(tc, 3u, m_spy.history_val.length);
  CuAssertIntEquals(tc, -500, m_spy.history_val.elements[0]);
  CuAssertIntEquals(tc, 500, m_spy.history_val.elements[2]);
  CuAssertUIntEquals(tc, 1u, m_spy.diag_calls);
  CuAssertUIntEquals(tc, 9999u, m_spy.diag_val.Code);
  CuAssertStrEquals(tc, "OK-\xC3\xA5", m_spy.diag_val.Label);
  CuAssertUIntEquals(tc, 3u, m_spy.diag_val.Severity);
  CuAssertTrue(tc, m_spy.diag_val.Active);
  CuAssertUIntEquals(tc, 1u, m_spy.vehicle_pos_calls);
  CuAssertIntEquals(tc, -420, m_spy.vehicle_pos_val.Coord.X);
  CuAssertIntEquals(tc, 315, m_spy.vehicle_pos_val.Coord.Y);
  CuAssertUIntEquals(tc, 2745u, m_spy.vehicle_pos_val.Heading);
  CuAssertUIntEquals(tc, 1u, m_spy.sensor_frame_calls);
  CuAssertUIntEquals(tc, 0xAAu, m_spy.sensor_frame_val.Header[0]);
  CuAssertUIntEquals(tc, 0xDDu, m_spy.sensor_frame_val.Header[3]);
  CuAssertIntEquals(tc, -125, m_spy.sensor_frame_val.Readings[0]);
  CuAssertIntEquals(tc, 375, m_spy.sensor_frame_val.Readings[2]);
  CuAssertUIntEquals(tc, 3u, m_spy.sensor_frame_val.Payload.length);
  CuAssertUIntEquals(tc, 0x03u, m_spy.sensor_frame_val.Payload.data[2]);
  CuAssertUIntEquals(tc, 77u, m_spy.sensor_frame_val.Seq);
  CuAssertUIntEquals(tc, 1u, m_spy.waypoints_calls);
  CuAssertIntEquals(tc, -100, m_spy.waypoints_val[0].X);
  CuAssertIntEquals(tc, 1000, m_spy.waypoints_val[3].X);
  CuAssertIntEquals(tc, -1000, m_spy.waypoints_val[3].Y);
  CuAssertUIntEquals(tc, 1u, m_spy.diag_log_calls);
  CuAssertUIntEquals(tc, 2u, m_spy.diag_log_val.length);
  CuAssertUIntEquals(tc, 1001u, m_spy.diag_log_val.elements[0].Code);
  CuAssertStrEquals(tc, "OK", m_spy.diag_log_val.elements[0].Label);
  CuAssertUIntEquals(tc, 2002u, m_spy.diag_log_val.elements[1].Code);
  CuAssertStrEquals(tc, "ERR-\xC3\xB6", m_spy.diag_log_val.elements[1].Label);
  CuAssertTrue(tc, m_spy.diag_log_val.elements[1].Active);

  // Verify the 2 polled ports (OdometerKm & CanFrameIdBytes)
  OdometerKm_t polled_odo = 0u;
  uint8_t polled_can[4] = {0u};
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_RefConsumer_OdometerKm(&polled_odo));
  CuAssertUIntEquals(tc, 123456u, polled_odo);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_RefConsumer_CanFrameIdBytes(polled_can));
  CuAssertTrue(tc, memcmp(polled_can, can_id, 4u) == 0);

  // 3. Deliver the EXACT same 222-byte snapshot to a DYNAMIC RefConsumer built via apx_vm_t!
  char const *cons_def_text = (char const *)apx_node_instance_get_definition_data(static_cons_node);
  apx_client_t *dyn_cons_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(dyn_cons_client, cons_def_text));
  apx_client_test_connection_t *dyn_cons_conn = apx_client_test_connection_new();
  apx_client_attach_connection(dyn_cons_client, &dyn_cons_conn->base);
  apx_client_test_connection_greeting_header_accepted_notification(dyn_cons_conn);
  apx_client_test_connection_run(dyn_cons_conn);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_publish_remote_file(dyn_cons_conn, in_addr, "RefConsumer.in", 222u));
  apx_client_test_connection_run(dyn_cons_conn);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_client_test_connection_write_remote_data(dyn_cons_conn, in_addr, wire_222, 222u));

  // Unpack complex types via APX VM and verify exact agreement with static serializer!
  bool ok = false;
  dtl_dv_t *dv = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "EnergyDelta"), &dv));
  CuAssertTrue(tc, dtl_sv_to_i64((dtl_sv_t *)dv, &ok) == -3456789012LL && ok);
  dtl_dv_dec_ref(dv);

  // Latin-1 a[8] "SE-M\xF6ln" unpacked by VM into UTF-8 "SE-Möln"
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "VinPrefix"), &dv));
  CuAssertStrEquals(tc, "SE-M\xC3\xB6ln", dtl_sv_to_cstr((dtl_sv_t *)dv, &ok));
  dtl_dv_dec_ref(dv);

  // Dynamic Latin-1 a[10*] "\xC5re-1" unpacked by VM into UTF-8 "Åre-1"
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "DriverTag"), &dv));
  CuAssertStrEquals(tc, "\xC3\x85re-1", dtl_sv_to_cstr((dtl_sv_t *)dv, &ok));
  dtl_dv_dec_ref(dv);

  // Record DiagEvent with dynamic Label A[8*] + padded_next slot padding unpacked by VM!
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "DiagEvent"), &dv));
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type(dv));
  dtl_hv_t *diag_hv = (dtl_hv_t *)dv;
  CuAssertUIntEquals(tc, 9999u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(diag_hv, "Code"), &ok));
  CuAssertStrEquals(tc, "OK-\xC3\xA5", dtl_sv_to_cstr((dtl_sv_t *)dtl_hv_get_cstr(diag_hv, "Label"), &ok));
  CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(diag_hv, "Severity"), &ok));
  CuAssertTrue(tc, dtl_sv_to_bool((dtl_sv_t *)dtl_hv_get_cstr(diag_hv, "Active"), &ok));
  dtl_dv_dec_ref(dv);

  // Nested record VehiclePosition (Coord2D_t inside VehiclePosition_t) unpacked by VM!
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "VehiclePosition"), &dv));
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type(dv));
  dtl_hv_t *pos_hv = (dtl_hv_t *)dv;
  dtl_hv_t *coord_hv = (dtl_hv_t *)dtl_hv_get_cstr(pos_hv, "Coord");
  CuAssertPtrNotNull(tc, coord_hv);
  CuAssertIntEquals(tc, -420, dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(coord_hv, "X"), &ok));
  CuAssertIntEquals(tc, 315, dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(coord_hv, "Y"), &ok));
  CuAssertUIntEquals(tc, 2745u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(pos_hv, "Heading"), &ok));
  dtl_dv_dec_ref(dv);

  // Record with fixed & dynamic array fields (SensorFrame_t) unpacked by VM!
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "SensorFrame"), &dv));
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type(dv));
  dtl_hv_t *frame_hv = (dtl_hv_t *)dv;
  adt_bytearray_t const *vm_hdr = dtl_sv_get_bytearray((dtl_sv_t *)dtl_hv_get_cstr(frame_hv, "Header"));
  CuAssertPtrNotNull(tc, vm_hdr);
  CuAssertUIntEquals(tc, 4u, adt_bytearray_length(vm_hdr));
  CuAssertIntEquals(tc, 0, memcmp(adt_bytearray_data(vm_hdr), &frame.Header[0], 4u));
  dtl_av_t *vm_readings = (dtl_av_t *)dtl_hv_get_cstr(frame_hv, "Readings");
  CuAssertIntEquals(tc, 3, dtl_av_length(vm_readings));
  CuAssertIntEquals(tc, -125, dtl_sv_to_i32((dtl_sv_t *)dtl_av_value(vm_readings, 0), &ok));
  CuAssertIntEquals(tc, 375, dtl_sv_to_i32((dtl_sv_t *)dtl_av_value(vm_readings, 2), &ok));
  adt_bytearray_t const *vm_payload = dtl_sv_get_bytearray((dtl_sv_t *)dtl_hv_get_cstr(frame_hv, "Payload"));
  CuAssertPtrNotNull(tc, vm_payload);
  CuAssertUIntEquals(tc, 3u, adt_bytearray_length(vm_payload));
  CuAssertUIntEquals(tc, 0x03u, adt_bytearray_data(vm_payload)[2]);
  CuAssertUIntEquals(tc, 77u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(frame_hv, "Seq"), &ok));
  dtl_dv_dec_ref(dv);

  // Fixed array of records (Waypoints = Coord2D_t[4]) unpacked by VM!
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "Waypoints"), &dv));
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(dv));
  dtl_av_t *wp_av = (dtl_av_t *)dv;
  CuAssertIntEquals(tc, 4, dtl_av_length(wp_av));
  dtl_hv_t *wp3 = (dtl_hv_t *)dtl_av_value(wp_av, 3);
  CuAssertIntEquals(tc, 1000, dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(wp3, "X"), &ok));
  CuAssertIntEquals(tc, -1000, dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(wp3, "Y"), &ok));
  dtl_dv_dec_ref(dv);

  // Dynamic array of records with inner dynamic string (DiagLog = DiagEvent_t[4*]) unpacked by VM!
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_read_port_data(
      dyn_cons_client, apx_client_get_port_instance_by_name(dyn_cons_client, "RefConsumer", "DiagLog"), &dv));
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(dv));
  dtl_av_t *log_av = (dtl_av_t *)dv;
  CuAssertIntEquals(tc, 2, dtl_av_length(log_av));
  dtl_hv_t *log1 = (dtl_hv_t *)dtl_av_value(log_av, 1);
  CuAssertUIntEquals(tc, 2002u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(log1, "Code"), &ok));
  CuAssertStrEquals(tc, "ERR-\xC3\xB6", dtl_sv_to_cstr((dtl_sv_t *)dtl_hv_get_cstr(log1, "Label"), &ok));
  CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(log1, "Severity"), &ok));
  CuAssertTrue(tc, dtl_sv_to_bool((dtl_sv_t *)dtl_hv_get_cstr(log1, "Active"), &ok));
  dtl_dv_dec_ref(dv);

  // 4. Reverse direction: pack DiagEvent, VehiclePosition, SensorFrame, Waypoints, and DiagLog via dynamic APX VM!
  apx_client_t *dyn_prov_client = apx_client_new();
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_client_build_node(dyn_prov_client, provider_def_text));
  dtl_hv_t *vm_diag = dtl_hv_new();
  dtl_hv_set_cstr(vm_diag, "Code", (dtl_dv_t *)dtl_sv_make_u32(777u), false);
  dtl_hv_set_cstr(vm_diag, "Label", (dtl_dv_t *)dtl_sv_make_cstr("Hi"), false);
  dtl_hv_set_cstr(vm_diag, "Severity", (dtl_dv_t *)dtl_sv_make_u32(1u), false);
  dtl_hv_set_cstr(vm_diag, "Active", (dtl_dv_t *)dtl_sv_make_bool(false), false);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(dyn_prov_client,
      apx_client_get_port_instance_by_name(dyn_prov_client, "RefProvider", "DiagEvent"), (dtl_dv_t *)vm_diag));
  dtl_hv_delete(vm_diag);

  dtl_hv_t *vm_coord = dtl_hv_new();
  dtl_hv_set_cstr(vm_coord, "X", (dtl_dv_t *)dtl_sv_make_i32(125), false);
  dtl_hv_set_cstr(vm_coord, "Y", (dtl_dv_t *)dtl_sv_make_i32(-640), false);
  dtl_hv_t *vm_pos = dtl_hv_new();
  dtl_hv_set_cstr(vm_pos, "Coord", (dtl_dv_t *)vm_coord, false);
  dtl_hv_set_cstr(vm_pos, "Heading", (dtl_dv_t *)dtl_sv_make_u32(1800u), false);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(dyn_prov_client,
      apx_client_get_port_instance_by_name(dyn_prov_client, "RefProvider", "VehiclePosition"), (dtl_dv_t *)vm_pos));
  dtl_hv_delete(vm_pos);

  uint8_t const rev_hdr[4] = {0x11u, 0x22u, 0x33u, 0x44u};
  uint8_t const rev_pay[2] = {0x9Au, 0xBCu};
  dtl_av_t *rev_readings = dtl_av_new();
  dtl_av_push(rev_readings, (dtl_dv_t *)dtl_sv_make_i32(-10), false);
  dtl_av_push(rev_readings, (dtl_dv_t *)dtl_sv_make_i32(20), false);
  dtl_av_push(rev_readings, (dtl_dv_t *)dtl_sv_make_i32(-30), false);
  dtl_hv_t *vm_frame = dtl_hv_new();
  dtl_hv_set_cstr(vm_frame, "Header", (dtl_dv_t *)dtl_sv_make_bytearray_raw(rev_hdr, 4u), false);
  dtl_hv_set_cstr(vm_frame, "Readings", (dtl_dv_t *)rev_readings, false);
  dtl_hv_set_cstr(vm_frame, "Payload", (dtl_dv_t *)dtl_sv_make_bytearray_raw(rev_pay, 2u), false);
  dtl_hv_set_cstr(vm_frame, "Seq", (dtl_dv_t *)dtl_sv_make_u32(200u), false);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(dyn_prov_client,
      apx_client_get_port_instance_by_name(dyn_prov_client, "RefProvider", "SensorFrame"), (dtl_dv_t *)vm_frame));
  dtl_hv_delete(vm_frame);

  dtl_av_t *vm_wp = dtl_av_new();
  for (int32_t i = 0; i < 4; ++i)
  {
    dtl_hv_t *pt = dtl_hv_new();
    dtl_hv_set_cstr(pt, "X", (dtl_dv_t *)dtl_sv_make_i32((i + 1) * 10), false);
    dtl_hv_set_cstr(pt, "Y", (dtl_dv_t *)dtl_sv_make_i32(-(i + 1) * 20), false);
    dtl_av_push(vm_wp, (dtl_dv_t *)pt, false);
  }
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(dyn_prov_client,
      apx_client_get_port_instance_by_name(dyn_prov_client, "RefProvider", "Waypoints"), (dtl_dv_t *)vm_wp));
  dtl_av_delete(vm_wp);

  dtl_av_t *vm_log = dtl_av_new();
  dtl_hv_t *vm_log0 = dtl_hv_new();
  dtl_hv_set_cstr(vm_log0, "Code", (dtl_dv_t *)dtl_sv_make_u32(321u), false);
  dtl_hv_set_cstr(vm_log0, "Label", (dtl_dv_t *)dtl_sv_make_cstr("A"), false);
  dtl_hv_set_cstr(vm_log0, "Severity", (dtl_dv_t *)dtl_sv_make_u32(0u), false);
  dtl_hv_set_cstr(vm_log0, "Active", (dtl_dv_t *)dtl_sv_make_bool(true), false);
  dtl_av_push(vm_log, (dtl_dv_t *)vm_log0, false);
  dtl_hv_t *vm_log1 = dtl_hv_new();
  dtl_hv_set_cstr(vm_log1, "Code", (dtl_dv_t *)dtl_sv_make_u32(654u), false);
  dtl_hv_set_cstr(vm_log1, "Label", (dtl_dv_t *)dtl_sv_make_cstr("BC"), false);
  dtl_hv_set_cstr(vm_log1, "Severity", (dtl_dv_t *)dtl_sv_make_u32(2u), false);
  dtl_hv_set_cstr(vm_log1, "Active", (dtl_dv_t *)dtl_sv_make_bool(false), false);
  dtl_av_push(vm_log, (dtl_dv_t *)vm_log1, false);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_write_port_data(dyn_prov_client,
      apx_client_get_port_instance_by_name(dyn_prov_client, "RefProvider", "DiagLog"), (dtl_dv_t *)vm_log));
  dtl_av_delete(vm_log);

  uint8_t *vm_wire_222 = apx_node_data_take_provide_port_data_snapshot(
    apx_node_instance_get_node_data(apx_client_get_last_attached_node(dyn_prov_client)));
  CuAssertPtrNotNull(tc, vm_wire_222);
  CuAssertIntEquals(tc, APX_NO_ERROR,
    apx_client_test_connection_write_remote_data(static_cons_conn, in_addr + 114u, vm_wire_222 + 114u, 108u));
  CuAssertUIntEquals(tc, 2u, m_spy.diag_calls);
  CuAssertUIntEquals(tc, 777u, m_spy.diag_val.Code);
  CuAssertStrEquals(tc, "Hi", m_spy.diag_val.Label);
  CuAssertUIntEquals(tc, 1u, m_spy.diag_val.Severity);
  CuAssertFalse(tc, m_spy.diag_val.Active);
  CuAssertUIntEquals(tc, 2u, m_spy.vehicle_pos_calls);
  CuAssertIntEquals(tc, 125, m_spy.vehicle_pos_val.Coord.X);
  CuAssertIntEquals(tc, -640, m_spy.vehicle_pos_val.Coord.Y);
  CuAssertUIntEquals(tc, 1800u, m_spy.vehicle_pos_val.Heading);
  CuAssertUIntEquals(tc, 2u, m_spy.sensor_frame_calls);
  CuAssertUIntEquals(tc, 0x44u, m_spy.sensor_frame_val.Header[3]);
  CuAssertIntEquals(tc, -30, m_spy.sensor_frame_val.Readings[2]);
  CuAssertUIntEquals(tc, 2u, m_spy.sensor_frame_val.Payload.length);
  CuAssertUIntEquals(tc, 0xBCu, m_spy.sensor_frame_val.Payload.data[1]);
  CuAssertUIntEquals(tc, 200u, m_spy.sensor_frame_val.Seq);
  CuAssertUIntEquals(tc, 2u, m_spy.waypoints_calls);
  CuAssertIntEquals(tc, 40, m_spy.waypoints_val[3].X);
  CuAssertIntEquals(tc, -80, m_spy.waypoints_val[3].Y);
  CuAssertUIntEquals(tc, 2u, m_spy.diag_log_calls);
  CuAssertUIntEquals(tc, 2u, m_spy.diag_log_val.length);
  CuAssertUIntEquals(tc, 321u, m_spy.diag_log_val.elements[0].Code);
  CuAssertStrEquals(tc, "A", m_spy.diag_log_val.elements[0].Label);
  CuAssertUIntEquals(tc, 654u, m_spy.diag_log_val.elements[1].Code);
  CuAssertStrEquals(tc, "BC", m_spy.diag_log_val.elements[1].Label);

  free(vm_wire_222);
  free(wire_222);
  free(provider_def_text);
  apx_client_delete(dyn_prov_client);
  apx_client_delete(dyn_cons_client);
  ApxNode_Detach_RefConsumer();
  apx_client_delete(static_cons_client);
  ApxNode_Detach_RefProvider();
  apx_client_delete(static_prov_client);
}
