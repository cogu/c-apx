/*****************************************************************************
 * \file      ApxNode_RefConsumer.c
 * \brief     Hand-written reference static APX node implementation (RefConsumer)
 *
 * Golden reference for py-apx static C99 node generation:
 *   - Uncompressed .rodata definition + precomputed SHA-256 + ECDSA P-256 signature
 *   - O(log N) ROM partition offset table + function-pointer dispatch table
 *     (mixing 18 callback ports with 2 NULL/polled ports in the middle)
 *   - Symmetric Read & callback validation across scalars, strings, arrays,
 *     and records (invoking RefConsumer_OnReadError_Cbk on invalid wire bytes)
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
#include "adt_utf8.h"
#include "apx/static_node.h"
#include "bstr.h"
#include "pack.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_OUT_PORT_DATA_LEN 4u
#define APX_IN_PORT_DATA_LEN 222u

#define APX_NUM_PROVIDE_PORTS 1u
#define APX_NUM_REQUIRE_PORTS 23u

#define APX_TX_OFFSET_CONSUMERACK 0u
#define APX_TX_LEN_CONSUMERACK 4u

#define APX_RX_OFFSET_AMBIENTTEMP 0u
#define APX_RX_LEN_AMBIENTTEMP 1u

#define APX_RX_OFFSET_GEARMODE 1u
#define APX_RX_LEN_GEARMODE 1u

#define APX_RX_OFFSET_STEERINGANGLE 2u
#define APX_RX_LEN_STEERINGANGLE 2u

#define APX_RX_OFFSET_ENGINERPM 4u
#define APX_RX_LEN_ENGINERPM 2u

#define APX_RX_OFFSET_TORQUENM 6u
#define APX_RX_LEN_TORQUENM 4u

#define APX_RX_OFFSET_ODOMETERKM 10u
#define APX_RX_LEN_ODOMETERKM 4u

#define APX_RX_OFFSET_ENERGYDELTA 14u
#define APX_RX_LEN_ENERGYDELTA 8u

#define APX_RX_OFFSET_TIMESTAMPNS 22u
#define APX_RX_LEN_TIMESTAMPNS 8u

#define APX_RX_OFFSET_FAULTACTIVE 30u
#define APX_RX_LEN_FAULTACTIVE 1u

#define APX_RX_OFFSET_CONTROLBYTE 31u
#define APX_RX_LEN_CONTROLBYTE 1u

#define APX_RX_OFFSET_CANFRAMEIDBYTES 32u
#define APX_RX_LEN_CANFRAMEIDBYTES 4u

#define APX_RX_OFFSET_PAYLOADBLOB 36u
#define APX_RX_LEN_PAYLOADBLOB 9u

#define APX_RX_OFFSET_VINPREFIX 45u
#define APX_RX_LEN_VINPREFIX 8u

#define APX_RX_OFFSET_STATIONNAME 53u
#define APX_RX_LEN_STATIONNAME 12u

#define APX_RX_OFFSET_DRIVERTAG 65u
#define APX_RX_LEN_DRIVERTAG 11u

#define APX_RX_OFFSET_STATUSTEXT 76u
#define APX_RX_LEN_STATUSTEXT 17u

#define APX_RX_OFFSET_WHEELSPEEDS 93u
#define APX_RX_LEN_WHEELSPEEDS 8u

#define APX_RX_OFFSET_SAMPLEHISTORY 101u
#define APX_RX_LEN_SAMPLEHISTORY 13u

#define APX_RX_OFFSET_DIAGEVENT 114u
#define APX_RX_LEN_DIAGEVENT 13u

#define APX_RX_OFFSET_VEHICLEPOSITION 127u
#define APX_RX_LEN_VEHICLEPOSITION 6u

#define APX_RX_OFFSET_SENSORFRAME 133u
#define APX_RX_LEN_SENSORFRAME 20u

#define APX_RX_OFFSET_WAYPOINTS 153u
#define APX_RX_LEN_WAYPOINTS 16u

#define APX_RX_OFFSET_DIAGLOG 169u
#define APX_RX_LEN_DIAGLOG 53u

#define APX_WIRE_SIZE_PAYLOADBLOB_T 9u
#define APX_WIRE_SIZE_DIAGEVENT_T 13u
#define APX_WIRE_SIZE_COORD2D_T 4u
#define APX_WIRE_SIZE_VEHICLEPOSITION_T 6u
#define APX_WIRE_SIZE_SENSORFRAME_T 20u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t unpack_AmbientTemp(uint8_t const *buf, apx_size_t size, AmbientTemp_t *val);
static apx_error_t unpack_GearMode(uint8_t const *buf, apx_size_t size, GearMode_t *val);
static apx_error_t unpack_SteeringAngle(uint8_t const *buf, apx_size_t size, SteeringAngle_t *val);
static apx_error_t unpack_EngineRpm(uint8_t const *buf, apx_size_t size, EngineRpm_t *val);
static apx_error_t unpack_TorqueNm(uint8_t const *buf, apx_size_t size, TorqueNm_t *val);
static apx_error_t unpack_OdometerKm(uint8_t const *buf, apx_size_t size, OdometerKm_t *val);
static apx_error_t unpack_EnergyDelta(uint8_t const *buf, apx_size_t size, EnergyDelta_t *val);
static apx_error_t unpack_TimestampNs(uint8_t const *buf, apx_size_t size, TimestampNs_t *val);
static apx_error_t unpack_FaultActive(uint8_t const *buf, apx_size_t size, FaultActive_t *val);
static apx_error_t unpack_ControlByte(uint8_t const *buf, apx_size_t size, ControlByte_t *val);
static apx_error_t unpack_CanFrameIdBytes(uint8_t const *buf, apx_size_t size, uint8_t *val);
static apx_error_t unpack_PayloadBlob_t(uint8_t const *buf, apx_size_t size, PayloadBlob_t *val);
static apx_error_t unpack_PayloadBlob(uint8_t const *buf, apx_size_t size, PayloadBlob_t *val);
static apx_error_t unpack_VinPrefix(uint8_t const *buf, apx_size_t size, char *val);
static apx_error_t unpack_StationName(uint8_t const *buf, apx_size_t size, char *val);
static apx_error_t unpack_DriverTag(uint8_t const *buf, apx_size_t size, char *val);
static apx_error_t unpack_StatusText(uint8_t const *buf, apx_size_t size, char *val);
static apx_error_t unpack_WheelSpeeds(uint8_t const *buf, apx_size_t size, WheelSpeedElem_t *val);
static apx_error_t unpack_SampleHistory(uint8_t const *buf, apx_size_t size, SampleHistory_t *val);
static apx_error_t unpack_DiagEvent_t(uint8_t const *buf, apx_size_t size, DiagEvent_t *val);
static apx_error_t unpack_DiagEvent(uint8_t const *buf, apx_size_t size, DiagEvent_t *val);
static apx_error_t unpack_Coord2D_t(uint8_t const *buf, apx_size_t size, Coord2D_t *val);
static apx_error_t unpack_VehiclePosition_t(uint8_t const *buf, apx_size_t size, VehiclePosition_t *val);
static apx_error_t unpack_VehiclePosition(uint8_t const *buf, apx_size_t size, VehiclePosition_t *val);
static apx_error_t unpack_SensorFrame_t(uint8_t const *buf, apx_size_t size, SensorFrame_t *val);
static apx_error_t unpack_SensorFrame(uint8_t const *buf, apx_size_t size, SensorFrame_t *val);
static apx_error_t unpack_Waypoints(uint8_t const *buf, apx_size_t size, Coord2D_t *val);
static apx_error_t unpack_DiagLog(uint8_t const *buf, apx_size_t size, DiagLog_t *val);

static void on_require_port_AmbientTemp_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_GearMode_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_SteeringAngle_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_EngineRpm_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_TorqueNm_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_EnergyDelta_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_TimestampNs_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_FaultActive_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_ControlByte_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_PayloadBlob_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_VinPrefix_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_StationName_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_DriverTag_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_StatusText_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_WheelSpeeds_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_SampleHistory_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_DiagEvent_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_VehiclePosition_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_SensorFrame_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_Waypoints_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_DiagLog_written(void *arg, uint8_t const *data, apx_size_t size);

static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static char const m_definition_text[] =
  "APX/1.3\n"
  "N\"RefConsumer\"\n"
  "T\"AmbientTemp_t\"c(-40,125)\n"
  "T\"GearMode_t\"C(0,3):VT(\"Park\",\"Reverse\",\"Neutral\",\"Drive\")\n"
  "T\"SteeringAngle_t\"s(-1000,1000)\n"
  "T\"EngineRpm_t\"S(0,20000)\n"
  "T\"TorqueNm_t\"l(-100000,100000)\n"
  "T\"OdometerKm_t\"L(0,1000000)\n"
  "T\"EnergyDelta_t\"q(-5000000000,5000000000)\n"
  "T\"TimestampNs_t\"Q\n"
  "T\"FaultActive_t\"b\n"
  "T\"ControlByte_t\"B\n"
  "T\"CanFrameIdBytes_t\"B[4]\n"
  "T\"PayloadBlob_t\"B[8*]\n"
  "T\"VinPrefix_t\"a[8]\n"
  "T\"StationName_t\"A[12]\n"
  "T\"DriverTag_t\"a[10*]\n"
  "T\"StatusText_t\"A[16*]\n"
  "T\"WheelSpeeds_t\"S(0,5000)[4]\n"
  "T\"SampleHistory_t\"s(-500,500)[6*]\n"
  "T\"DiagEvent_t\"{\"Code\"S(0,9999)\"Label\"A[8*]\"Severity\"C(0,3)\"Active\"b}\n"
  "T\"Coord2D_t\"{\"X\"s(-1000,1000)\"Y\"s(-1000,1000)}\n"
  "T\"VehiclePosition_t\"{\"Coord\"T[\"Coord2D_t\"]\"Heading\"S(0,3599)}\n"
  "T\"SensorFrame_t\"{\"Header\"B[4]\"Readings\"s(-500,500)[3]\"Payload\"T[\"PayloadBlob_t\"]\"Seq\"C}\n"
  "T\"WaypointList_t\"T[\"Coord2D_t\"][4]\n"
  "T\"DiagLog_t\"T[\"DiagEvent_t\"][4*]\n"
  "P\"ConsumerAck\"L:=0\n"
  "R\"AmbientTemp\"T[\"AmbientTemp_t\"]:=20\n"
  "R\"GearMode\"T[\"GearMode_t\"]:=0\n"
  "R\"SteeringAngle\"T[\"SteeringAngle_t\"]:=0\n"
  "R\"EngineRpm\"T[\"EngineRpm_t\"]:=800\n"
  "R\"TorqueNm\"T[\"TorqueNm_t\"]:=0\n"
  "R\"OdometerKm\"T[\"OdometerKm_t\"]:=0\n"
  "R\"EnergyDelta\"T[\"EnergyDelta_t\"]:=0\n"
  "R\"TimestampNs\"T[\"TimestampNs_t\"]:=0\n"
  "R\"FaultActive\"T[\"FaultActive_t\"]:=0\n"
  "R\"ControlByte\"T[\"ControlByte_t\"]\n"
  "R\"CanFrameIdBytes\"T[\"CanFrameIdBytes_t\"]\n"
  "R\"PayloadBlob\"T[\"PayloadBlob_t\"]:={}\n"
  "R\"VinPrefix\"T[\"VinPrefix_t\"]:=\"YV100000\"\n"
  "R\"StationName\"T[\"StationName_t\"]:=\"Idle\"\n"
  "R\"DriverTag\"T[\"DriverTag_t\"]:=\"\"\n"
  "R\"StatusText\"T[\"StatusText_t\"]:=\"\"\n"
  "R\"WheelSpeeds\"T[\"WheelSpeeds_t\"]:={0,0,0,0}\n"
  "R\"SampleHistory\"T[\"SampleHistory_t\"]:={}\n"
  "R\"DiagEvent\"T[\"DiagEvent_t\"]:={0,\"\",0,0}\n"
  "R\"VehiclePosition\"T[\"VehiclePosition_t\"]:={{0,0},0}\n"
  "R\"SensorFrame\"T[\"SensorFrame_t\"]\n"
  "R\"Waypoints\"T[\"WaypointList_t\"]:={{0,0},{0,0},{0,0},{0,0}}\n"
  "R\"DiagLog\"T[\"DiagLog_t\"]:={}\n";

static uint8_t const m_provide_init_data[APX_OUT_PORT_DATA_LEN] = {
  0x00u, 0x00u, 0x00u, 0x00u, // ConsumerAck := 0
};

static uint8_t const m_require_init_data[APX_IN_PORT_DATA_LEN] = {
  0x14u,                                                 // [0] AmbientTemp := 20
  0x00u,                                                 // [1] GearMode := 0
  0x00u, 0x00u,                                          // [2..3] SteeringAngle := 0
  0x20u, 0x03u,                                          // [4..5] EngineRpm := 800
  0x00u, 0x00u, 0x00u, 0x00u,                            // [6..9] TorqueNm := 0
  0x00u, 0x00u, 0x00u, 0x00u,                            // [10..13] OdometerKm := 0
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [14..21] EnergyDelta := 0
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [22..29] TimestampNs := 0
  0x00u,                                                 // [30] FaultActive := false
  0x00u,                                                 // [31] ControlByte := 0
  0x00u, 0x00u, 0x00u, 0x00u,                            // [32..35] CanFrameIdBytes
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [36..44] PayloadBlob := {}
  0x59u, 0x56u, 0x31u, 0x30u, 0x30u, 0x30u, 0x30u, 0x30u, // [45..52] VinPrefix := "YV100000"
  0x49u, 0x64u, 0x6Cu, 0x65u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [53..64] StationName := "Idle"
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [65..75] DriverTag := ""
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, // [76..92] StatusText := ""
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [93..100] WheelSpeeds := {0,0,0,0}
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, // [101..113] SampleHistory := {}
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, // [114..126] DiagEvent := {0,"",0,0}
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, // [127..132] VehiclePosition := {{0,0},0}
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, 0x00u, 0x00u, // [133..152] SensorFrame (20 bytes zero-init)
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, // [153..168] Waypoints := {{0,0},{0,0},{0,0},{0,0}}
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
  0x00u, 0x00u // [169..221] DiagLog := {}
};

// Contiguous ROM partition boundaries (23 require ports + end sentinel = 24 entries)
static uint16_t const m_require_port_offsets[APX_NUM_REQUIRE_PORTS + 1u] = {
  APX_RX_OFFSET_AMBIENTTEMP, // 0
  APX_RX_OFFSET_GEARMODE, // 1
  APX_RX_OFFSET_STEERINGANGLE, // 2
  APX_RX_OFFSET_ENGINERPM, // 4
  APX_RX_OFFSET_TORQUENM, // 6
  APX_RX_OFFSET_ODOMETERKM, // 10
  APX_RX_OFFSET_ENERGYDELTA, // 14
  APX_RX_OFFSET_TIMESTAMPNS, // 22
  APX_RX_OFFSET_FAULTACTIVE, // 30
  APX_RX_OFFSET_CONTROLBYTE, // 31
  APX_RX_OFFSET_CANFRAMEIDBYTES, // 32
  APX_RX_OFFSET_PAYLOADBLOB, // 36
  APX_RX_OFFSET_VINPREFIX, // 45
  APX_RX_OFFSET_STATIONNAME, // 53
  APX_RX_OFFSET_DRIVERTAG, // 65
  APX_RX_OFFSET_STATUSTEXT, // 76
  APX_RX_OFFSET_WHEELSPEEDS, // 93
  APX_RX_OFFSET_SAMPLEHISTORY, // 101
  APX_RX_OFFSET_DIAGEVENT, // 114
  APX_RX_OFFSET_VEHICLEPOSITION, // 127
  APX_RX_OFFSET_SENSORFRAME, // 133
  APX_RX_OFFSET_WAYPOINTS, // 153
  APX_RX_OFFSET_DIAGLOG, // 169
  APX_IN_PORT_DATA_LEN, // 222
};

// Per-port dispatch table (ports 5 and 10 are NULL / polled)
static apx_static_require_port_dispatch_func_t *const m_require_port_dispatch[APX_NUM_REQUIRE_PORTS] = {
  on_require_port_AmbientTemp_written, // 0
  on_require_port_GearMode_written, // 1
  on_require_port_SteeringAngle_written, // 2
  on_require_port_EngineRpm_written, // 3
  on_require_port_TorqueNm_written, // 4
  NULL, // 5: OdometerKm (polled)
  on_require_port_EnergyDelta_written, // 6
  on_require_port_TimestampNs_written, // 7
  on_require_port_FaultActive_written, // 8
  on_require_port_ControlByte_written, // 9
  NULL, // 10: CanFrameIdBytes (polled)
  on_require_port_PayloadBlob_written, // 11
  on_require_port_VinPrefix_written, // 12
  on_require_port_StationName_written, // 13
  on_require_port_DriverTag_written, // 14
  on_require_port_StatusText_written, // 15
  on_require_port_WheelSpeeds_written, // 16
  on_require_port_SampleHistory_written, // 17
  on_require_port_DiagEvent_written, // 18
  on_require_port_VehiclePosition_written, // 19
  on_require_port_SensorFrame_written, // 20
  on_require_port_Waypoints_written, // 21
  on_require_port_DiagLog_written, // 22
};

static apx_static_node_desc_t const m_node_desc = {
  "RefConsumer",
  1,
  3,
  (uint8_t const *)&m_definition_text[0],
  (apx_size_t)(sizeof(m_definition_text) - 1u),
  NULL,
  0u,
  0u,
  true,
  {0x80u, 0x04u, 0xF1u, 0xB2u, 0x13u, 0x9Cu, 0x1Eu, 0x1Cu, 0x29u, 0x3Du, 0x25u, 0x53u, 0xF4u, 0xAFu, 0xD3u, 0x8Cu,
    0x75u, 0x6Cu, 0xA7u, 0x07u, 0x8Du, 0xC2u, 0x23u, 0xFDu, 0xE4u, 0xAFu, 0x1Bu, 0xBAu, 0x56u, 0x9Bu, 0xFCu, 0xBBu},
  RMF_SIGNATURE_TYPE_ECDSA_P256,
  {0x21u, 0xDEu, 0xF4u, 0x72u, 0xC5u, 0xFEu, 0x93u, 0x5Du, 0x91u, 0xB1u, 0x80u, 0x06u, 0xD5u, 0x19u, 0x54u, 0x22u,
    0x21u, 0x82u, 0x10u, 0xD1u, 0x0Eu, 0x5Cu, 0x8Au, 0x84u, 0x68u, 0x58u, 0x73u, 0xCBu, 0xEAu, 0xEDu, 0x34u, 0x28u,
    0x17u, 0x88u, 0x57u, 0x16u, 0x44u, 0xEFu, 0x34u, 0x3Fu, 0xA3u, 0x4Bu, 0xDBu, 0x8Eu, 0xFDu, 0x08u, 0x8Bu, 0x22u,
    0x41u, 0x56u, 0x45u, 0x67u, 0x2Bu, 0x40u, 0x78u, 0x4Au, 0xEFu, 0x6Au, 0x97u, 0xA0u, 0x04u, 0xA7u, 0xDEu, 0x88u},
  APX_NUM_PROVIDE_PORTS,
  &m_provide_init_data[0],
  APX_OUT_PORT_DATA_LEN,
  APX_NUM_REQUIRE_PORTS,
  &m_require_init_data[0],
  APX_IN_PORT_DATA_LEN,
  &m_require_port_offsets[0],
  NULL,
};

static struct apx_node_instance_tag *m_node = NULL;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_RefConsumer(struct apx_client_tag *client)
{
  if (client == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.require_port_dispatch = &m_require_port_dispatch[0];
  handlers.on_provide_port_count_written = on_provide_port_count_written;
  handlers.on_require_port_count_written = on_require_port_count_written;
  return apx_client_attach_static_node(client, &m_node_desc, &handlers, &m_node);
}

void ApxNode_Detach_RefConsumer(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_RefConsumer(void) { return m_node; }

bool ApxNode_IsConnected_RefConsumer(void) { return apx_static_node_is_connected(m_node); }

apx_port_count_t ApxNode_GetRequirePortConnectionCount_RefConsumer(apx_port_id_t port_id)
{
  return apx_static_node_get_require_port_connection_count(m_node, port_id);
}

bool ApxNode_IsConnected_RefConsumer_AmbientTemp(void)
{
  return ApxNode_GetConnectionCount_RefConsumer_AmbientTemp() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_AmbientTemp(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP);
}

bool ApxNode_IsConnected_RefConsumer_OdometerKm(void)
{
  return ApxNode_GetConnectionCount_RefConsumer_OdometerKm() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_OdometerKm(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_REFCONSUMER_REQUIRE_PORT_ODOMETERKM);
}

bool ApxNode_IsConnected_RefConsumer_DiagEvent(void) { return ApxNode_GetConnectionCount_RefConsumer_DiagEvent() > 0u; }

apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_DiagEvent(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT);
}

bool ApxNode_IsConnected_RefConsumer_ConsumerAck(void)
{
  return ApxNode_GetConnectionCount_RefConsumer_ConsumerAck() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_ConsumerAck(void)
{
  return apx_static_node_get_provide_port_connection_count(m_node, APX_REFCONSUMER_PROVIDE_PORT_CONSUMERACK);
}

apx_error_t ApxNode_Write_RefConsumer_ConsumerAck(ConsumerAck_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_CONSUMERACK];
  cutil_pack_u32_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_CONSUMERACK, &buf[0], sizeof(buf));
}

#define DEFINE_STATIC_READ_PORT(FuncSuffix, TypeName, OffsetMacro, LenMacro, UnpackFunc)                               \
  apx_error_t ApxNode_Read_RefConsumer_##FuncSuffix(TypeName *val)                                                     \
  {                                                                                                                    \
    if (val == NULL)                                                                                                   \
    {                                                                                                                  \
      return APX_INVALID_ARGUMENT_ERROR;                                                                               \
    }                                                                                                                  \
    if (m_node == NULL)                                                                                                \
    {                                                                                                                  \
      return APX_NULL_PTR_ERROR;                                                                                       \
    }                                                                                                                  \
    uint8_t buf[LenMacro];                                                                                             \
    apx_error_t const rc = apx_static_node_read_require_data(m_node, OffsetMacro, &buf[0], sizeof(buf));               \
    if (rc != APX_NO_ERROR)                                                                                            \
    {                                                                                                                  \
      return rc;                                                                                                       \
    }                                                                                                                  \
    return UnpackFunc(&buf[0], sizeof(buf), val);                                                                      \
  }

DEFINE_STATIC_READ_PORT(
  AmbientTemp, AmbientTemp_t, APX_RX_OFFSET_AMBIENTTEMP, APX_RX_LEN_AMBIENTTEMP, unpack_AmbientTemp)
DEFINE_STATIC_READ_PORT(GearMode, GearMode_t, APX_RX_OFFSET_GEARMODE, APX_RX_LEN_GEARMODE, unpack_GearMode)
DEFINE_STATIC_READ_PORT(
  SteeringAngle, SteeringAngle_t, APX_RX_OFFSET_STEERINGANGLE, APX_RX_LEN_STEERINGANGLE, unpack_SteeringAngle)
DEFINE_STATIC_READ_PORT(EngineRpm, EngineRpm_t, APX_RX_OFFSET_ENGINERPM, APX_RX_LEN_ENGINERPM, unpack_EngineRpm)
DEFINE_STATIC_READ_PORT(TorqueNm, TorqueNm_t, APX_RX_OFFSET_TORQUENM, APX_RX_LEN_TORQUENM, unpack_TorqueNm)
DEFINE_STATIC_READ_PORT(OdometerKm, OdometerKm_t, APX_RX_OFFSET_ODOMETERKM, APX_RX_LEN_ODOMETERKM, unpack_OdometerKm)
DEFINE_STATIC_READ_PORT(
  EnergyDelta, EnergyDelta_t, APX_RX_OFFSET_ENERGYDELTA, APX_RX_LEN_ENERGYDELTA, unpack_EnergyDelta)
DEFINE_STATIC_READ_PORT(
  TimestampNs, TimestampNs_t, APX_RX_OFFSET_TIMESTAMPNS, APX_RX_LEN_TIMESTAMPNS, unpack_TimestampNs)
DEFINE_STATIC_READ_PORT(
  FaultActive, FaultActive_t, APX_RX_OFFSET_FAULTACTIVE, APX_RX_LEN_FAULTACTIVE, unpack_FaultActive)
DEFINE_STATIC_READ_PORT(
  ControlByte, ControlByte_t, APX_RX_OFFSET_CONTROLBYTE, APX_RX_LEN_CONTROLBYTE, unpack_ControlByte)
DEFINE_STATIC_READ_PORT(
  CanFrameIdBytes, uint8_t, APX_RX_OFFSET_CANFRAMEIDBYTES, APX_RX_LEN_CANFRAMEIDBYTES, unpack_CanFrameIdBytes)
DEFINE_STATIC_READ_PORT(
  PayloadBlob, PayloadBlob_t, APX_RX_OFFSET_PAYLOADBLOB, APX_RX_LEN_PAYLOADBLOB, unpack_PayloadBlob)
DEFINE_STATIC_READ_PORT(VinPrefix, char, APX_RX_OFFSET_VINPREFIX, APX_RX_LEN_VINPREFIX, unpack_VinPrefix)
DEFINE_STATIC_READ_PORT(StationName, char, APX_RX_OFFSET_STATIONNAME, APX_RX_LEN_STATIONNAME, unpack_StationName)
DEFINE_STATIC_READ_PORT(DriverTag, char, APX_RX_OFFSET_DRIVERTAG, APX_RX_LEN_DRIVERTAG, unpack_DriverTag)
DEFINE_STATIC_READ_PORT(StatusText, char, APX_RX_OFFSET_STATUSTEXT, APX_RX_LEN_STATUSTEXT, unpack_StatusText)
DEFINE_STATIC_READ_PORT(
  WheelSpeeds, WheelSpeedElem_t, APX_RX_OFFSET_WHEELSPEEDS, APX_RX_LEN_WHEELSPEEDS, unpack_WheelSpeeds)
DEFINE_STATIC_READ_PORT(
  SampleHistory, SampleHistory_t, APX_RX_OFFSET_SAMPLEHISTORY, APX_RX_LEN_SAMPLEHISTORY, unpack_SampleHistory)
DEFINE_STATIC_READ_PORT(DiagEvent, DiagEvent_t, APX_RX_OFFSET_DIAGEVENT, APX_RX_LEN_DIAGEVENT, unpack_DiagEvent)
DEFINE_STATIC_READ_PORT(
  VehiclePosition, VehiclePosition_t, APX_RX_OFFSET_VEHICLEPOSITION, APX_RX_LEN_VEHICLEPOSITION, unpack_VehiclePosition)
DEFINE_STATIC_READ_PORT(
  SensorFrame, SensorFrame_t, APX_RX_OFFSET_SENSORFRAME, APX_RX_LEN_SENSORFRAME, unpack_SensorFrame)
DEFINE_STATIC_READ_PORT(Waypoints, Coord2D_t, APX_RX_OFFSET_WAYPOINTS, APX_RX_LEN_WAYPOINTS, unpack_Waypoints)
DEFINE_STATIC_READ_PORT(DiagLog, DiagLog_t, APX_RX_OFFSET_DIAGLOG, APX_RX_LEN_DIAGLOG, unpack_DiagLog)

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t unpack_AmbientTemp(uint8_t const *buf, apx_size_t size, AmbientTemp_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_AMBIENTTEMP))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  AmbientTemp_t const parsed = cutil_unpack_i8(&buf[0]);
  if ((parsed < AmbientTemp_t_LOWER_LIMIT) || (parsed > AmbientTemp_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_GearMode(uint8_t const *buf, apx_size_t size, GearMode_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_GEARMODE))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (buf[0] > GearMode_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = buf[0];
  return APX_NO_ERROR;
}

static apx_error_t unpack_SteeringAngle(uint8_t const *buf, apx_size_t size, SteeringAngle_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_STEERINGANGLE))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  SteeringAngle_t const parsed = cutil_unpack_i16_le(&buf[0]);
  if ((parsed < SteeringAngle_t_LOWER_LIMIT) || (parsed > SteeringAngle_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_EngineRpm(uint8_t const *buf, apx_size_t size, EngineRpm_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_ENGINERPM))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  EngineRpm_t const parsed = cutil_unpack_u16_le(&buf[0]);
  if (parsed > EngineRpm_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_TorqueNm(uint8_t const *buf, apx_size_t size, TorqueNm_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_TORQUENM))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  TorqueNm_t const parsed = cutil_unpack_i32_le(&buf[0]);
  if ((parsed < TorqueNm_t_LOWER_LIMIT) || (parsed > TorqueNm_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_OdometerKm(uint8_t const *buf, apx_size_t size, OdometerKm_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_ODOMETERKM))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  OdometerKm_t const parsed = cutil_unpack_u32_le(&buf[0]);
  if (parsed > OdometerKm_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_EnergyDelta(uint8_t const *buf, apx_size_t size, EnergyDelta_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_ENERGYDELTA))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  EnergyDelta_t const parsed = cutil_unpack_i64_le(&buf[0]);
  if ((parsed < EnergyDelta_t_LOWER_LIMIT) || (parsed > EnergyDelta_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}

static apx_error_t unpack_TimestampNs(uint8_t const *buf, apx_size_t size, TimestampNs_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_TIMESTAMPNS))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *val = cutil_unpack_u64_le(&buf[0]);
  return APX_NO_ERROR;
}

static apx_error_t unpack_FaultActive(uint8_t const *buf, apx_size_t size, FaultActive_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_FAULTACTIVE))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *val = (buf[0] != 0u);
  return APX_NO_ERROR;
}

static apx_error_t unpack_ControlByte(uint8_t const *buf, apx_size_t size, ControlByte_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_CONTROLBYTE))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *val = buf[0];
  return APX_NO_ERROR;
}

static apx_error_t unpack_CanFrameIdBytes(uint8_t const *buf, apx_size_t size, uint8_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_CANFRAMEIDBYTES))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  memcpy(val, &buf[0], CAN_FRAME_ID_BYTES_LEN);
  return APX_NO_ERROR;
}

static apx_error_t unpack_PayloadBlob_t(uint8_t const *buf, apx_size_t size, PayloadBlob_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_PAYLOADBLOB_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t const len = buf[0];
  if (len > PAYLOAD_BLOB_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  PayloadBlob_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  tmp.length = len;
  if (len > 0u)
  {
    memcpy(&tmp.data[0], &buf[1], len);
  }
  *val = tmp;
  return APX_NO_ERROR;
}

static apx_error_t unpack_PayloadBlob(uint8_t const *buf, apx_size_t size, PayloadBlob_t *val)
{
  return unpack_PayloadBlob_t(buf, size, val);
}

static apx_error_t unpack_VinPrefix(uint8_t const *buf, apx_size_t size, char *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_VINPREFIX))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  size_t const len = bstr_strlen((char const *)&buf[0], VIN_PREFIX_LEN);
  if (len > 0u)
  {
    memcpy(val, &buf[0], len);
  }
  val[len] = '\0';
  return APX_NO_ERROR;
}

static apx_error_t unpack_StationName(uint8_t const *buf, apx_size_t size, char *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_STATIONNAME))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  size_t const len = bstr_strlen((char const *)&buf[0], STATION_NAME_LEN);
  if (!adt_utf8_is_valid(&buf[0], len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  if (len > 0u)
  {
    memcpy(val, &buf[0], len);
  }
  val[len] = '\0';
  return APX_NO_ERROR;
}

static apx_error_t unpack_DriverTag(uint8_t const *buf, apx_size_t size, char *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_DRIVERTAG))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t const len = buf[0];
  if (len > DRIVER_TAG_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (len > 0u)
  {
    memcpy(val, &buf[1], len);
  }
  val[len] = '\0';
  return APX_NO_ERROR;
}

static apx_error_t unpack_StatusText(uint8_t const *buf, apx_size_t size, char *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_STATUSTEXT))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t const len = buf[0];
  if (len > STATUS_TEXT_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (!adt_utf8_is_valid(&buf[1], len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  if (len > 0u)
  {
    memcpy(val, &buf[1], len);
  }
  val[len] = '\0';
  return APX_NO_ERROR;
}

static apx_error_t unpack_WheelSpeeds(uint8_t const *buf, apx_size_t size, WheelSpeedElem_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_WHEELSPEEDS))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  WheelSpeedElem_t tmp[WHEEL_SPEEDS_LEN];
  for (size_t i = 0u; i < WHEEL_SPEEDS_LEN; ++i)
  {
    tmp[i] = cutil_unpack_u16_le(&buf[i * 2u]);
    if (tmp[i] > WheelSpeedElem_t_UPPER_LIMIT)
    {
      return APX_VALUE_RANGE_ERROR;
    }
  }
  memcpy(val, &tmp[0], sizeof(tmp));
  return APX_NO_ERROR;
}

static apx_error_t unpack_SampleHistory(uint8_t const *buf, apx_size_t size, SampleHistory_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_SAMPLEHISTORY))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t const len = buf[0];
  if (len > SAMPLE_HISTORY_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  SampleHistory_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  tmp.length = len;
  for (uint8_t i = 0u; i < len; ++i)
  {
    tmp.elements[i] = cutil_unpack_i16_le(&buf[1u + ((size_t)i * 2u)]);
    if ((tmp.elements[i] < SampleHistoryElem_t_LOWER_LIMIT) || (tmp.elements[i] > SampleHistoryElem_t_UPPER_LIMIT))
    {
      return APX_VALUE_RANGE_ERROR;
    }
  }
  *val = tmp;
  return APX_NO_ERROR;
}

static apx_error_t unpack_DiagEvent_t(uint8_t const *buf, apx_size_t size, DiagEvent_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_DIAGEVENT_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint16_t const code = cutil_unpack_u16_le(&buf[0]);
  if (code > DIAG_EVENT_CODE_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t const label_len = buf[2];
  if (label_len > DIAG_EVENT_LABEL_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (!adt_utf8_is_valid(&buf[3], label_len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  uint8_t const severity = buf[11];
  if (severity > DIAG_EVENT_SEVERITY_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }

  DiagEvent_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  tmp.Code = code;
  if (label_len > 0u)
  {
    memcpy(&tmp.Label[0], &buf[3], label_len);
  }
  tmp.Label[label_len] = '\0';
  tmp.Severity = severity;
  tmp.Active = (buf[12] != 0u);
  *val = tmp;
  return APX_NO_ERROR;
}

static apx_error_t unpack_DiagEvent(uint8_t const *buf, apx_size_t size, DiagEvent_t *val)
{
  return unpack_DiagEvent_t(buf, size, val);
}

static apx_error_t unpack_Coord2D_t(uint8_t const *buf, apx_size_t size, Coord2D_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_COORD2D_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  int16_t const x = cutil_unpack_i16_le(&buf[0]);
  if ((x < COORD2D_X_LOWER_LIMIT) || (x > COORD2D_X_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  int16_t const y = cutil_unpack_i16_le(&buf[2]);
  if ((y < COORD2D_Y_LOWER_LIMIT) || (y > COORD2D_Y_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  val->X = x;
  val->Y = y;
  return APX_NO_ERROR;
}

static apx_error_t unpack_VehiclePosition_t(uint8_t const *buf, apx_size_t size, VehiclePosition_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_VEHICLEPOSITION_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  VehiclePosition_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  apx_error_t const rc = unpack_Coord2D_t(&buf[0], APX_WIRE_SIZE_COORD2D_T, &tmp.Coord);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  uint16_t const heading = cutil_unpack_u16_le(&buf[4]);
  if (heading > VEHICLE_POSITION_HEADING_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  tmp.Heading = heading;
  *val = tmp;
  return APX_NO_ERROR;
}

static apx_error_t unpack_VehiclePosition(uint8_t const *buf, apx_size_t size, VehiclePosition_t *val)
{
  return unpack_VehiclePosition_t(buf, size, val);
}

static apx_error_t unpack_SensorFrame_t(uint8_t const *buf, apx_size_t size, SensorFrame_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_SENSORFRAME_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  SensorFrame_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  memcpy(&tmp.Header[0], &buf[0], SENSOR_FRAME_HEADER_LEN);
  for (size_t i = 0u; i < SENSOR_FRAME_READINGS_LEN; ++i)
  {
    int16_t const r = cutil_unpack_i16_le(&buf[4u + (i * 2u)]);
    if ((r < SENSOR_FRAME_READINGS_LOWER_LIMIT) || (r > SENSOR_FRAME_READINGS_UPPER_LIMIT))
    {
      return APX_VALUE_RANGE_ERROR;
    }
    tmp.Readings[i] = r;
  }
  apx_error_t const rc = unpack_PayloadBlob_t(&buf[10], APX_WIRE_SIZE_PAYLOADBLOB_T, &tmp.Payload);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  tmp.Seq = buf[19];
  *val = tmp;
  return APX_NO_ERROR;
}

static apx_error_t unpack_SensorFrame(uint8_t const *buf, apx_size_t size, SensorFrame_t *val)
{
  return unpack_SensorFrame_t(buf, size, val);
}

static apx_error_t unpack_Waypoints(uint8_t const *buf, apx_size_t size, Coord2D_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_WAYPOINTS))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  Coord2D_t tmp[WAYPOINT_LIST_LEN];
  for (size_t i = 0u; i < WAYPOINT_LIST_LEN; ++i)
  {
    apx_error_t const rc = unpack_Coord2D_t(&buf[i * APX_WIRE_SIZE_COORD2D_T], APX_WIRE_SIZE_COORD2D_T, &tmp[i]);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  memcpy(val, &tmp[0], sizeof(tmp));
  return APX_NO_ERROR;
}

static apx_error_t unpack_DiagLog(uint8_t const *buf, apx_size_t size, DiagLog_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_DIAGLOG))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t const len = buf[0];
  if (len > DIAG_LOG_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  DiagLog_t tmp;
  memset(&tmp, 0, sizeof(tmp));
  tmp.length = len;
  for (uint8_t i = 0u; i < len; ++i)
  {
    apx_error_t const rc = unpack_DiagEvent_t(
      &buf[1u + ((size_t)i * APX_WIRE_SIZE_DIAGEVENT_T)], APX_WIRE_SIZE_DIAGEVENT_T, &tmp.elements[i]);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  *val = tmp;
  return APX_NO_ERROR;
}

#define DEFINE_SCALAR_DISPATCH(PortName, TypeName, PortIdMacro)                                                        \
  static void on_require_port_##PortName##_written(void *arg, uint8_t const *data, apx_size_t size)                    \
  {                                                                                                                    \
    (void)arg;                                                                                                         \
    TypeName val = (TypeName)0;                                                                                        \
    apx_error_t const rc = unpack_##PortName(data, size, &val);                                                        \
    if (rc == APX_NO_ERROR)                                                                                            \
    {                                                                                                                  \
      RefConsumer_##PortName##_Cbk(val);                                                                               \
    }                                                                                                                  \
    else                                                                                                               \
    {                                                                                                                  \
      RefConsumer_OnReadError_Cbk(PortIdMacro, rc);                                                                    \
    }                                                                                                                  \
  }

DEFINE_SCALAR_DISPATCH(AmbientTemp, AmbientTemp_t, APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP)
DEFINE_SCALAR_DISPATCH(GearMode, GearMode_t, APX_REFCONSUMER_REQUIRE_PORT_GEARMODE)
DEFINE_SCALAR_DISPATCH(SteeringAngle, SteeringAngle_t, APX_REFCONSUMER_REQUIRE_PORT_STEERINGANGLE)
DEFINE_SCALAR_DISPATCH(EngineRpm, EngineRpm_t, APX_REFCONSUMER_REQUIRE_PORT_ENGINERPM)
DEFINE_SCALAR_DISPATCH(TorqueNm, TorqueNm_t, APX_REFCONSUMER_REQUIRE_PORT_TORQUENM)
DEFINE_SCALAR_DISPATCH(EnergyDelta, EnergyDelta_t, APX_REFCONSUMER_REQUIRE_PORT_ENERGYDELTA)
DEFINE_SCALAR_DISPATCH(TimestampNs, TimestampNs_t, APX_REFCONSUMER_REQUIRE_PORT_TIMESTAMPNS)
DEFINE_SCALAR_DISPATCH(FaultActive, FaultActive_t, APX_REFCONSUMER_REQUIRE_PORT_FAULTACTIVE)
DEFINE_SCALAR_DISPATCH(ControlByte, ControlByte_t, APX_REFCONSUMER_REQUIRE_PORT_CONTROLBYTE)

static void on_require_port_PayloadBlob_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  PayloadBlob_t val;
  apx_error_t const rc = unpack_PayloadBlob(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_PayloadBlob_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_PAYLOADBLOB, rc);
  }
}

static void on_require_port_VinPrefix_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  VinPrefix_t val;
  apx_error_t const rc = unpack_VinPrefix(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_VinPrefix_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_VINPREFIX, rc);
  }
}

static void on_require_port_StationName_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  StationName_t val;
  apx_error_t const rc = unpack_StationName(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_StationName_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_STATIONNAME, rc);
  }
}

static void on_require_port_DriverTag_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  DriverTag_t val;
  apx_error_t const rc = unpack_DriverTag(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_DriverTag_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_DRIVERTAG, rc);
  }
}

static void on_require_port_StatusText_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  StatusText_t val;
  apx_error_t const rc = unpack_StatusText(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_StatusText_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_STATUSTEXT, rc);
  }
}

static void on_require_port_WheelSpeeds_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  WheelSpeedElem_t val[WHEEL_SPEEDS_LEN];
  apx_error_t const rc = unpack_WheelSpeeds(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_WheelSpeeds_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_WHEELSPEEDS, rc);
  }
}

static void on_require_port_SampleHistory_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  SampleHistory_t val;
  apx_error_t const rc = unpack_SampleHistory(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_SampleHistory_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_SAMPLEHISTORY, rc);
  }
}

static void on_require_port_DiagEvent_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  DiagEvent_t val;
  apx_error_t const rc = unpack_DiagEvent(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_DiagEvent_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT, rc);
  }
}

static void on_require_port_VehiclePosition_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  VehiclePosition_t val;
  apx_error_t const rc = unpack_VehiclePosition(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_VehiclePosition_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_VEHICLEPOSITION, rc);
  }
}

static void on_require_port_SensorFrame_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  SensorFrame_t val;
  apx_error_t const rc = unpack_SensorFrame(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_SensorFrame_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_SENSORFRAME, rc);
  }
}

static void on_require_port_Waypoints_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  Coord2D_t val[WAYPOINT_LIST_LEN];
  apx_error_t const rc = unpack_Waypoints(data, size, &val[0]);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_Waypoints_Cbk(&val[0]);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_WAYPOINTS, rc);
  }
}

static void on_require_port_DiagLog_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  DiagLog_t val;
  apx_error_t const rc = unpack_DiagLog(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefConsumer_DiagLog_Cbk(&val);
  }
  else
  {
    RefConsumer_OnReadError_Cbk(APX_REFCONSUMER_REQUIRE_PORT_DIAGLOG, rc);
  }
}

static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    if (port_id == APX_REFCONSUMER_PROVIDE_PORT_CONSUMERACK)
    {
      RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_static_node_get_provide_port_connection_count(m_node, port_id));
    }
  }
}

static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    apx_port_count_t const count = apx_static_node_get_require_port_connection_count(m_node, port_id);
    RefConsumer_RequirePortConnectionCount_Cbk(port_id, count);
  }
}
