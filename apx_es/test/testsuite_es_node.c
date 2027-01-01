/*****************************************************************************
 * \file      testsuite_es_node.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Unit tests for zero-heap apx_es_node_t and facade/apx/static_node.h
 *
 * Compiles and exercises unmodified golden static nodes (SimpleClient,
 * TempSensor, TempDisplay, RefProvider, RefConsumer) against libapx_es.a.
 *
 * Copyright (c) 2027 Conny Gustafsson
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
#include "ApxNode_TempDisplay.h"
#include "ApxNode_TempSensor.h"
#include "CuTest.h"
#include "apx_es/client.h"
#include "apx_es/node.h"
#include "mock_transport.h"
#include "pack.h"
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE TYPES & SHARED CALLBACK TRACKERS (used by testsuite_es_client too)
//////////////////////////////////////////////////////////////////////////////
typedef struct test_lock_state_tag
{
  int depth;
  uint32_t lock_calls;
  uint32_t unlock_calls;
  uint32_t cbk_called_while_locked;
} test_lock_state_t;

static test_lock_state_t m_lock_state;

static void test_lock_acquire(void *arg)
{
  test_lock_state_t *st = (test_lock_state_t *)arg;
  st->depth++;
  st->lock_calls++;
}

static void test_lock_release(void *arg)
{
  test_lock_state_t *st = (test_lock_state_t *)arg;
  st->depth--;
  st->unlock_calls++;
}

static apx_es_lock_t make_test_lock(void)
{
  apx_es_lock_t lock;
  memset(&m_lock_state, 0, sizeof(m_lock_state));
  lock.arg = &m_lock_state;
  lock.lock = test_lock_acquire;
  lock.unlock = test_lock_release;
  return lock;
}

static void note_callback_lock_check(void)
{
  if (m_lock_state.depth != 0)
  {
    m_lock_state.cbk_called_while_locked++;
  }
}

/* SimpleClient callback state */
static uint32_t m_sc_speed_cbk_count = 0u;
static VehicleSpeed_t m_sc_last_speed = 0u;
static uint32_t m_sc_provide_count_cbk = 0u;
static apx_port_count_t m_sc_last_provide_count = 0u;
static uint32_t m_sc_require_count_cbk = 0u;
static apx_port_count_t m_sc_last_require_count = 0u;
static uint32_t m_sc_read_err_cbk = 0u;

/* RefProvider callback state */
static uint32_t m_rp_ack_cbk_count = 0u;
static ConsumerAck_t m_rp_last_ack = 0u;
static uint32_t m_rp_provide_count_cbk = 0u;
static uint32_t m_rp_require_count_cbk = 0u;
static uint32_t m_rp_read_err_cbk = 0u;

/* RefConsumer callback state */
static uint32_t m_rc_cbk_mask = 0u;
static AmbientTemp_t m_rc_last_ambient = 0;
static GearMode_t m_rc_last_gear = 0u;
static uint32_t m_rc_require_count_cbk = 0u;
static uint32_t m_rc_provide_count_cbk = 0u;
static uint32_t m_rc_read_err_cbk = 0u;
static apx_port_id_t m_rc_last_err_port = 0u;
static apx_error_t m_rc_last_err_code = APX_NO_ERROR;

static void reset_cbk_trackers(void)
{
  m_sc_speed_cbk_count = 0u;
  m_sc_last_speed = 0u;
  m_sc_provide_count_cbk = 0u;
  m_sc_last_provide_count = 0u;
  m_sc_require_count_cbk = 0u;
  m_sc_last_require_count = 0u;
  m_sc_read_err_cbk = 0u;

  m_rp_ack_cbk_count = 0u;
  m_rp_last_ack = 0u;
  m_rp_provide_count_cbk = 0u;
  m_rp_require_count_cbk = 0u;
  m_rp_read_err_cbk = 0u;

  m_rc_cbk_mask = 0u;
  m_rc_last_ambient = 0;
  m_rc_last_gear = 0u;
  m_rc_require_count_cbk = 0u;
  m_rc_provide_count_cbk = 0u;
  m_rc_read_err_cbk = 0u;
  m_rc_last_err_port = 0u;
  m_rc_last_err_code = APX_NO_ERROR;
}

//////////////////////////////////////////////////////////////////////////////
// GOLDEN STATIC NODE CALLBACK IMPLEMENTATIONS
//////////////////////////////////////////////////////////////////////////////
void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val)
{
  note_callback_lock_check();
  m_sc_speed_cbk_count++;
  m_sc_last_speed = val;
}

void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count)
{
  note_callback_lock_check();
  m_sc_provide_count_cbk++;
  m_sc_last_provide_count = count;
}

void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count)
{
  note_callback_lock_check();
  m_sc_require_count_cbk++;
  m_sc_last_require_count = count;
}

void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  (void)port_id;
  (void)error;
  note_callback_lock_check();
  m_sc_read_err_cbk++;
}

void RefProvider_ConsumerAck_Cbk(ConsumerAck_t val)
{
  note_callback_lock_check();
  m_rp_ack_cbk_count++;
  m_rp_last_ack = val;
}

void RefProvider_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  (void)port_id;
  (void)count;
  note_callback_lock_check();
  m_rp_provide_count_cbk++;
}

void RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  (void)count;
  note_callback_lock_check();
  m_rp_require_count_cbk++;
}

void RefProvider_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  (void)port_id;
  (void)error;
  note_callback_lock_check();
  m_rp_read_err_cbk++;
}

void RefConsumer_AmbientTemp_Cbk(AmbientTemp_t val)
{
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 0u);
  m_rc_last_ambient = val;
}

void RefConsumer_GearMode_Cbk(GearMode_t val)
{
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 1u);
  m_rc_last_gear = val;
}

void RefConsumer_SteeringAngle_Cbk(SteeringAngle_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 2u);
}

void RefConsumer_EngineRpm_Cbk(EngineRpm_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 3u);
}

void RefConsumer_TorqueNm_Cbk(TorqueNm_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 4u);
}

void RefConsumer_EnergyDelta_Cbk(EnergyDelta_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 6u);
}

void RefConsumer_TimestampNs_Cbk(TimestampNs_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 7u);
}

void RefConsumer_FaultActive_Cbk(FaultActive_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 8u);
}

void RefConsumer_ControlByte_Cbk(ControlByte_t val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 9u);
}

void RefConsumer_PayloadBlob_Cbk(PayloadBlob_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 11u);
}

void RefConsumer_VinPrefix_Cbk(char const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 12u);
}

void RefConsumer_StationName_Cbk(char const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 13u);
}

void RefConsumer_DriverTag_Cbk(char const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 14u);
}

void RefConsumer_StatusText_Cbk(char const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 15u);
}

void RefConsumer_WheelSpeeds_Cbk(WheelSpeedElem_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 16u);
}

void RefConsumer_SampleHistory_Cbk(SampleHistory_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 17u);
}

void RefConsumer_DiagEvent_Cbk(DiagEvent_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 18u);
}

void RefConsumer_VehiclePosition_Cbk(VehiclePosition_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 19u);
}

void RefConsumer_SensorFrame_Cbk(SensorFrame_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 20u);
}

void RefConsumer_Waypoints_Cbk(Coord2D_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 21u);
}

void RefConsumer_DiagLog_Cbk(DiagLog_t const *val)
{
  (void)val;
  note_callback_lock_check();
  m_rc_cbk_mask |= (1u << 22u);
}

void RefConsumer_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count)
{
  (void)port_id;
  (void)count;
  note_callback_lock_check();
  m_rc_require_count_cbk++;
}

void RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count)
{
  (void)count;
  note_callback_lock_check();
  m_rc_provide_count_cbk++;
}

void RefConsumer_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error)
{
  note_callback_lock_check();
  m_rc_read_err_cbk++;
  m_rc_last_err_port = port_id;
  m_rc_last_err_code = error;
}

/* Shared helpers exposed to testsuite_es_client.c */
void es_test_reset_callbacks(void) { reset_cbk_trackers(); }
uint32_t es_test_get_sc_speed_cbk_count(void) { return m_sc_speed_cbk_count; }
VehicleSpeed_t es_test_get_sc_last_speed(void) { return m_sc_last_speed; }
uint32_t es_test_get_sc_provide_count_cbk(void) { return m_sc_provide_count_cbk; }
apx_port_count_t es_test_get_sc_last_provide_count(void) { return m_sc_last_provide_count; }
uint32_t es_test_get_sc_require_count_cbk(void) { return m_sc_require_count_cbk; }
apx_port_count_t es_test_get_sc_last_require_count(void) { return m_sc_last_require_count; }
uint32_t es_test_get_lock_cbk_violations(void) { return m_lock_state.cbk_called_while_locked; }
apx_es_lock_t es_test_make_lock(void) { return make_test_lock(); }

//////////////////////////////////////////////////////////////////////////////
// TEST CASES
//////////////////////////////////////////////////////////////////////////////

static void test_node_init_validation(CuTest *tc)
{
  static char const def_txt[] = "APX/1.3\nN\"T\"\nP\"A\"C:=0\nR\"B\"S:=0\n";
  apx_static_node_desc_t desc;
  apx_es_node_buffers_t bufs;
  apx_es_node_t node;
  uint8_t out_buf[1];
  uint8_t in_buf[2];
  apx_port_count_t cout_buf[1];

  memset(&desc, 0, sizeof(desc));
  desc.name = "T";
  desc.major_version = 1;
  desc.minor_version = 3;
  desc.definition_data = (uint8_t const *)def_txt;
  desc.definition_size = (apx_size_t)(sizeof(def_txt) - 1u);
  desc.num_provide_ports = 1u;
  desc.provide_data_size = 1u;
  desc.num_require_ports = 1u;
  desc.require_data_size = 2u;

  memset(&bufs, 0, sizeof(bufs));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, apx_es_node_init(NULL, &desc, NULL, &bufs, NULL, NULL));
  CuAssertIntEquals(tc, APX_MISSING_BUFFER_ERROR, apx_es_node_init(&node, &desc, NULL, &bufs, NULL, NULL));

  bufs.provide_data = out_buf;
  bufs.provide_data_cap = 1u;
  CuAssertIntEquals(tc, APX_MISSING_BUFFER_ERROR, apx_es_node_init(&node, &desc, NULL, &bufs, NULL, NULL));

  bufs.require_data = in_buf;
  bufs.require_data_cap = 1u; /* Undersized! */
  CuAssertIntEquals(tc, APX_BUFFER_BOUNDARY_ERROR, apx_es_node_init(&node, &desc, NULL, &bufs, NULL, NULL));

  bufs.require_data_cap = 2u;
  bufs.provide_counts = cout_buf;
  bufs.provide_counts_cap = 0u; /* Undersized count buffer */
  CuAssertIntEquals(tc, APX_BUFFER_BOUNDARY_ERROR, apx_es_node_init(&node, &desc, NULL, &bufs, NULL, NULL));

  bufs.provide_counts_cap = 1u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_node_init(&node, &desc, NULL, &bufs, NULL, NULL));
  CuAssertTrue(tc, node.has_out_file);
  CuAssertTrue(tc, node.has_in_file);
  CuAssertTrue(tc, node.has_cout_file);
  CuAssertTrue(tc, !node.has_cin_file);
}

static void test_node_two_phase_init_and_lock_discipline(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t sc_node;
  apx_es_node_buffers_t sc_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[256];
  uint8_t out_buf[1];
  uint8_t in_buf[2];
  apx_port_count_t cout_buf[1];
  apx_port_count_t cin_buf[1];
  VehicleSpeed_t speed = 999u;
  uint8_t wire_speed[2];

  reset_cbk_trackers();
  mock_transport_init(&mt, 256u);

  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.lock = make_test_lock();
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&sc_bufs, 0, sizeof(sc_bufs));
  sc_bufs.provide_data = out_buf;
  sc_bufs.provide_data_cap = (uint32_t)sizeof(out_buf);
  sc_bufs.require_data = in_buf;
  sc_bufs.require_data_cap = (uint32_t)sizeof(in_buf);
  sc_bufs.provide_counts = cout_buf;
  sc_bufs.provide_counts_cap = 1u;
  sc_bufs.require_counts = cin_buf;
  sc_bufs.require_counts_cap = 1u;

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &sc_node, &sc_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_SimpleClient((struct apx_client_tag *)&client));

  /* Phase 1 (before transport open): reads return init values, writes stage .out safely */
  CuAssertTrue(tc, !ApxNode_IsConnected_SimpleClient());
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_SimpleClient_VehicleSpeed(&speed));
  CuAssertIntEquals(tc, 0, (int)speed);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_SimpleClient_IsVehicleMoving(true));
  CuAssertIntEquals(tc, 1, (int)out_buf[0]);

  /* Simulate remote .in write directly to node's in_file handler */
  cutil_pack_u16_le(wire_speed, 1234u);
  CuAssertIntEquals(
    tc, APX_NO_ERROR, sc_node.in_file.on_write(sc_node.in_file.cb_arg, &sc_node.in_file, 0u, wire_speed, 2u));
  CuAssertIntEquals(tc, 1, (int)m_sc_speed_cbk_count);
  CuAssertIntEquals(tc, 1234, (int)m_sc_last_speed);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_SimpleClient_VehicleSpeed(&speed));
  CuAssertIntEquals(tc, 1234, (int)speed);

  /* Verify lock was acquired/released cleanly and NEVER held during callbacks */
  CuAssertTrue(tc, m_lock_state.lock_calls > 0u);
  CuAssertIntEquals(tc, (int)m_lock_state.lock_calls, (int)m_lock_state.unlock_calls);
  CuAssertIntEquals(tc, 0, m_lock_state.depth);
  CuAssertIntEquals(tc, 0, (int)m_lock_state.cbk_called_while_locked);

  ApxNode_Detach_SimpleClient();
}

static void test_node_one_way_polled_temp_sensor_and_display(CuTest *tc)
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
  TempDisplay_Temperature_t read_val = 0;

  mock_transport_init(&mt, 256u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&sensor_bufs, 0, sizeof(sensor_bufs));
  sensor_bufs.provide_data = sensor_out;
  sensor_bufs.provide_data_cap = (uint32_t)sizeof(sensor_out);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &sensor_node, &sensor_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempSensor((struct apx_client_tag *)&client));

  memset(&display_bufs, 0, sizeof(display_bufs));
  display_bufs.require_data = display_in;
  display_bufs.require_data_cap = (uint32_t)sizeof(display_in);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &display_node, &display_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_TempDisplay((struct apx_client_tag *)&client));

  /* Write on TempSensor, copy .out bytes into TempDisplay .in, read back */
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_TempSensor_Temperature(-255));
  CuAssertIntEquals(tc, APX_NO_ERROR,
    display_node.in_file.on_write(display_node.in_file.cb_arg, &display_node.in_file, 0u, sensor_out, 2u));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_TempDisplay_Temperature(&read_val));
  CuAssertIntEquals(tc, -255, (int)read_val);

  /* Range check still enforced by generated TempSensor code */
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, ApxNode_Write_TempSensor_Temperature(2000));

  ApxNode_Detach_TempSensor();
  ApxNode_Detach_TempDisplay();
}

static void test_node_count_tracking_and_disconnect_reset(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t sc_node;
  apx_es_node_buffers_t sc_bufs;
  uint8_t cmd_buf[16u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[256];
  uint8_t out_buf[1];
  uint8_t in_buf[2];
  apx_port_count_t cout_buf[1];
  apx_port_count_t cin_buf[1];

  reset_cbk_trackers();
  mock_transport_init(&mt, 256u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 16u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.lock = make_test_lock();
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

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
  apx_es_node_on_connected(&sc_node);
  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient());

  /* Simulate server writing count = 2 to .cout and count = 1 to .cin (2-byte LE per port) */
  {
    uint8_t c_wire[sizeof(apx_port_count_t)];
    cutil_pack_u16_le(c_wire, 2u);
    CuAssertIntEquals(tc, APX_NO_ERROR,
      sc_node.cout_file.on_write(sc_node.cout_file.cb_arg, &sc_node.cout_file, 0u, c_wire, (uint32_t)sizeof(c_wire)));
    cutil_pack_u16_le(c_wire, 1u);
    CuAssertIntEquals(tc, APX_NO_ERROR,
      sc_node.cin_file.on_write(sc_node.cin_file.cb_arg, &sc_node.cin_file, 0u, c_wire, (uint32_t)sizeof(c_wire)));
  }

  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient_IsVehicleMoving());
  CuAssertIntEquals(tc, 2, (int)ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving());
  CuAssertTrue(tc, ApxNode_IsConnected_SimpleClient_VehicleSpeed());
  CuAssertIntEquals(tc, 1, (int)ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed());
  CuAssertIntEquals(tc, 1, (int)m_sc_provide_count_cbk);
  CuAssertIntEquals(tc, 2, (int)m_sc_last_provide_count);
  CuAssertIntEquals(tc, 1, (int)m_sc_require_count_cbk);
  CuAssertIntEquals(tc, 1, (int)m_sc_last_require_count);

  /* Disconnect must zero counts and invoke callbacks with 0 outside the lock */
  apx_es_node_on_disconnected(&sc_node);
  CuAssertTrue(tc, !ApxNode_IsConnected_SimpleClient());
  CuAssertIntEquals(tc, 0, (int)ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving());
  CuAssertIntEquals(tc, 0, (int)ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed());
  CuAssertIntEquals(tc, 2, (int)m_sc_provide_count_cbk);
  CuAssertIntEquals(tc, 0, (int)m_sc_last_provide_count);
  CuAssertIntEquals(tc, 2, (int)m_sc_require_count_cbk);
  CuAssertIntEquals(tc, 0, (int)m_sc_last_require_count);
  CuAssertIntEquals(tc, 0, (int)m_lock_state.cbk_called_while_locked);
  CuAssertIntEquals(tc, 0, m_lock_state.depth);

  ApxNode_Detach_SimpleClient();
}

static void test_node_ref_consumer_partition_dispatch_and_read_error(CuTest *tc)
{
  mock_transport_t mt;
  apx_es_client_t client;
  apx_es_client_config_t cfg;
  apx_es_node_t prov_node;
  apx_es_node_t cons_node;
  apx_es_node_buffers_t prov_bufs;
  apx_es_node_buffers_t cons_bufs;
  uint8_t cmd_buf[32u * sizeof(apx_es_cmd_t)];
  uint8_t tx_buf[512];
  uint8_t prov_out[222];
  uint8_t prov_in[4];
  uint8_t cons_out[4];
  uint8_t cons_in[222];
  OdometerKm_t odo = 0u;
  uint8_t can_id[4];
  uint8_t bad_temp;
  uint32_t expected_mask;

  reset_cbk_trackers();
  mock_transport_init(&mt, 512u);
  memset(&cfg, 0, sizeof(cfg));
  cfg.cmd_queue_buf = cmd_buf;
  cfg.cmd_queue_capacity = 32u;
  cfg.tx_buf = tx_buf;
  cfg.tx_buf_size = (uint32_t)sizeof(tx_buf);
  cfg.transport = mock_transport_interface(&mt);
  cfg.lock = make_test_lock();
  cfg.framing_mode = APX_ES_FRAMING_MESSAGE;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_create(&client, &cfg));

  memset(&prov_bufs, 0, sizeof(prov_bufs));
  prov_bufs.provide_data = prov_out;
  prov_bufs.provide_data_cap = (uint32_t)sizeof(prov_out);
  prov_bufs.require_data = prov_in;
  prov_bufs.require_data_cap = (uint32_t)sizeof(prov_in);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &prov_node, &prov_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefProvider((struct apx_client_tag *)&client));

  memset(&cons_bufs, 0, sizeof(cons_bufs));
  cons_bufs.provide_data = cons_out;
  cons_bufs.provide_data_cap = (uint32_t)sizeof(cons_out);
  cons_bufs.require_data = cons_in;
  cons_bufs.require_data_cap = (uint32_t)sizeof(cons_in);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_client_bind_node_storage(&client, &cons_node, &cons_bufs));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Attach_RefConsumer((struct apx_client_tag *)&client));

  /* Populate RefProvider ports including both callback and polled ports */
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_AmbientTemp(23));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_GearMode(GEARMODE_DRIVE));
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_OdometerKm(42195u));
  {
    uint8_t const id_bytes[4] = {0x12u, 0x34u, 0x56u, 0x78u};
    CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Write_RefProvider_CanFrameIdBytes(id_bytes));
  }

  /* Feed entire 222-byte RefProvider .out buffer into RefConsumer .in in one batched write */
  CuAssertIntEquals(
    tc, APX_NO_ERROR, cons_node.in_file.on_write(cons_node.in_file.cb_arg, &cons_node.in_file, 0u, prov_out, 222u));

  /* All 21 callback ports must fire; polled ports 5 (OdometerKm) and 10 (CanFrameIdBytes) skipped */
  expected_mask = ((1u << 23u) - 1u) & ~(1u << 5u) & ~(1u << 10u);
  CuAssertIntEquals(tc, (int)expected_mask, (int)m_rc_cbk_mask);
  CuAssertIntEquals(tc, 23, (int)m_rc_last_ambient);
  CuAssertIntEquals(tc, (int)GEARMODE_DRIVE, (int)m_rc_last_gear);
  CuAssertIntEquals(tc, 0, (int)m_rc_read_err_cbk);

  /* Polled ports readable via generated Read functions */
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_RefConsumer_OdometerKm(&odo));
  CuAssertIntEquals(tc, 42195, (int)odo);
  CuAssertIntEquals(tc, APX_NO_ERROR, ApxNode_Read_RefConsumer_CanFrameIdBytes(can_id));
  CuAssertIntEquals(tc, 0x12, (int)can_id[0]);
  CuAssertIntEquals(tc, 0x78, (int)can_id[3]);

  /* Feed out-of-range AmbientTemp (-100, outside -40..125) -> OnReadError_Cbk fires outside lock */
  bad_temp = (uint8_t)(int8_t)-100;
  CuAssertIntEquals(
    tc, APX_NO_ERROR, cons_node.in_file.on_write(cons_node.in_file.cb_arg, &cons_node.in_file, 0u, &bad_temp, 1u));
  CuAssertIntEquals(tc, 1, (int)m_rc_read_err_cbk);
  CuAssertIntEquals(tc, (int)APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP, (int)m_rc_last_err_port);
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, m_rc_last_err_code);
  CuAssertIntEquals(tc, 0, (int)m_lock_state.cbk_called_while_locked);
  CuAssertIntEquals(tc, 0, m_lock_state.depth);

  ApxNode_Detach_RefProvider();
  ApxNode_Detach_RefConsumer();
}

//////////////////////////////////////////////////////////////////////////////
// SUITE EXPORT
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_es_node(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_node_init_validation);
  SUITE_ADD_TEST(suite, test_node_two_phase_init_and_lock_discipline);
  SUITE_ADD_TEST(suite, test_node_one_way_polled_temp_sensor_and_display);
  SUITE_ADD_TEST(suite, test_node_count_tracking_and_disconnect_reset);
  SUITE_ADD_TEST(suite, test_node_ref_consumer_partition_dispatch_and_read_error);
  return suite;
}
