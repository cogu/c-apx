/*****************************************************************************
 * \file      RefNodes_Types.h
 * \brief     Pure C99 signal type definitions for reference static APX nodes
 *
 * Covers the v0.5.0 APX IDL v1.3 type subset without any dependency on
 * AUTOSAR Std_Types.h or Platform_Types.h:
 *   - Scalars: c, C, s, S, l, L, q, Q, b, B (with range limits & ValueTable)
 *   - Byte arrays: fixed B[4], dynamic B[8*]
 *   - Strings: fixed Latin-1 a[8], fixed UTF-8 A[12],
 *              dynamic Latin-1 a[10*], dynamic UTF-8 A[16*]
 *   - Arrays: fixed S(0,5000)[4], dynamic s(-500,500)[6*]
 *   - Records: {"Code"S(0,9999)"Label"A[8*]"Severity"C(0,3)"Active"b}
 *   - Nested records: T"Coord2D_t" inside T"VehiclePosition_t"
 *   - Records with array fields: T"SensorFrame_t" (B[4], s[3], B[8*], C)
 *   - Arrays of records: fixed T["Coord2D_t"][4], dynamic T["DiagEvent_t"][4*]
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef REFNODES_TYPES_H
#define REFNODES_TYPES_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

// T"AmbientTemp_t"c(-40,125)
typedef int8_t AmbientTemp_t;
#define AmbientTemp_t_LOWER_LIMIT ((AmbientTemp_t) - 40)
#define AmbientTemp_t_UPPER_LIMIT ((AmbientTemp_t)125)

// T"GearMode_t"C(0,3):VT("Park","Reverse","Neutral","Drive")
typedef uint8_t GearMode_t;
#define GearMode_t_LOWER_LIMIT ((GearMode_t)0u)
#define GearMode_t_UPPER_LIMIT ((GearMode_t)3u)
#define GEARMODE_PARK ((GearMode_t)0u)
#define GEARMODE_REVERSE ((GearMode_t)1u)
#define GEARMODE_NEUTRAL ((GearMode_t)2u)
#define GEARMODE_DRIVE ((GearMode_t)3u)

// T"SteeringAngle_t"s(-1000,1000)
typedef int16_t SteeringAngle_t;
#define SteeringAngle_t_LOWER_LIMIT ((SteeringAngle_t) - 1000)
#define SteeringAngle_t_UPPER_LIMIT ((SteeringAngle_t)1000)

// T"EngineRpm_t"S(0,20000)
typedef uint16_t EngineRpm_t;
#define EngineRpm_t_LOWER_LIMIT ((EngineRpm_t)0u)
#define EngineRpm_t_UPPER_LIMIT ((EngineRpm_t)20000u)

// T"TorqueNm_t"l(-100000,100000)
typedef int32_t TorqueNm_t;
#define TorqueNm_t_LOWER_LIMIT ((TorqueNm_t) - 100000)
#define TorqueNm_t_UPPER_LIMIT ((TorqueNm_t)100000)

// T"OdometerKm_t"L(0,1000000)
typedef uint32_t OdometerKm_t;
#define OdometerKm_t_LOWER_LIMIT ((OdometerKm_t)0u)
#define OdometerKm_t_UPPER_LIMIT ((OdometerKm_t)1000000u)

// T"EnergyDelta_t"q(-5000000000,5000000000)
typedef int64_t EnergyDelta_t;
#define EnergyDelta_t_LOWER_LIMIT ((EnergyDelta_t) - 5000000000LL)
#define EnergyDelta_t_UPPER_LIMIT ((EnergyDelta_t)5000000000LL)

// T"TimestampNs_t"Q
typedef uint64_t TimestampNs_t;

// T"FaultActive_t"b
typedef bool FaultActive_t;

// T"ControlByte_t"B
typedef uint8_t ControlByte_t;

// T"CanFrameIdBytes_t"B[4]
#define CAN_FRAME_ID_BYTES_LEN 4u

// T"PayloadBlob_t"B[8*]
#define PAYLOAD_BLOB_MAX_LEN 8u
typedef struct PayloadBlob_tag
{
  uint8_t length;
  uint8_t data[PAYLOAD_BLOB_MAX_LEN];
} PayloadBlob_t;

// T"VinPrefix_t"a[8] (Fixed Latin-1 string, +1 for C NUL terminator)
#define VIN_PREFIX_LEN 8u
typedef char VinPrefix_t[VIN_PREFIX_LEN + 1u];

// T"StationName_t"A[12] (Fixed UTF-8 string, +1 for C NUL terminator)
#define STATION_NAME_LEN 12u
typedef char StationName_t[STATION_NAME_LEN + 1u];

// T"DriverTag_t"a[10*] (Dynamic Latin-1 string, +1 for C NUL terminator)
#define DRIVER_TAG_MAX_LEN 10u
typedef char DriverTag_t[DRIVER_TAG_MAX_LEN + 1u];

// T"StatusText_t"A[16*] (Dynamic UTF-8 string, +1 for C NUL terminator)
#define STATUS_TEXT_MAX_LEN 16u
typedef char StatusText_t[STATUS_TEXT_MAX_LEN + 1u];

// T"WheelSpeeds_t"S(0,5000)[4]
#define WHEEL_SPEEDS_LEN 4u
typedef uint16_t WheelSpeedElem_t;
#define WheelSpeedElem_t_LOWER_LIMIT ((WheelSpeedElem_t)0u)
#define WheelSpeedElem_t_UPPER_LIMIT ((WheelSpeedElem_t)5000u)

// T"SampleHistory_t"s(-500,500)[6*]
#define SAMPLE_HISTORY_MAX_LEN 6u
typedef int16_t SampleHistoryElem_t;
#define SampleHistoryElem_t_LOWER_LIMIT ((SampleHistoryElem_t) - 500)
#define SampleHistoryElem_t_UPPER_LIMIT ((SampleHistoryElem_t)500)
typedef struct SampleHistory_tag
{
  uint8_t length;
  SampleHistoryElem_t elements[SAMPLE_HISTORY_MAX_LEN];
} SampleHistory_t;

// T"DiagEvent_t"{"Code"S(0,9999)"Label"A[8*]"Severity"C(0,3)"Active"b}
#define DIAG_EVENT_CODE_LOWER_LIMIT ((uint16_t)0u)
#define DIAG_EVENT_CODE_UPPER_LIMIT ((uint16_t)9999u)
#define DIAG_EVENT_LABEL_MAX_LEN 8u
#define DIAG_EVENT_SEVERITY_LOWER_LIMIT ((uint8_t)0u)
#define DIAG_EVENT_SEVERITY_UPPER_LIMIT ((uint8_t)3u)
typedef struct DiagEvent_tag
{
  uint16_t Code;
  char Label[DIAG_EVENT_LABEL_MAX_LEN + 1u];
  uint8_t Severity;
  bool Active;
} DiagEvent_t;

// T"Coord2D_t"{"X"s(-1000,1000)"Y"s(-1000,1000)}
#define COORD2D_X_LOWER_LIMIT ((int16_t) - 1000)
#define COORD2D_X_UPPER_LIMIT ((int16_t)1000)
#define COORD2D_Y_LOWER_LIMIT ((int16_t) - 1000)
#define COORD2D_Y_UPPER_LIMIT ((int16_t)1000)
typedef struct Coord2D_tag
{
  int16_t X;
  int16_t Y;
} Coord2D_t;

// T"VehiclePosition_t"{"Coord"T["Coord2D_t"]"Heading"S(0,3599)}
#define VEHICLE_POSITION_HEADING_LOWER_LIMIT ((uint16_t)0u)
#define VEHICLE_POSITION_HEADING_UPPER_LIMIT ((uint16_t)3599u)
typedef struct VehiclePosition_tag
{
  Coord2D_t Coord;
  uint16_t Heading;
} VehiclePosition_t;

// T"SensorFrame_t"{"Header"B[4]"Readings"s(-500,500)[3]"Payload"T["PayloadBlob_t"]"Seq"C}
#define SENSOR_FRAME_HEADER_LEN 4u
#define SENSOR_FRAME_READINGS_LEN 3u
#define SENSOR_FRAME_READINGS_LOWER_LIMIT ((int16_t) - 500)
#define SENSOR_FRAME_READINGS_UPPER_LIMIT ((int16_t)500)
typedef struct SensorFrame_tag
{
  uint8_t Header[SENSOR_FRAME_HEADER_LEN];
  int16_t Readings[SENSOR_FRAME_READINGS_LEN];
  PayloadBlob_t Payload;
  uint8_t Seq;
} SensorFrame_t;

// T"WaypointList_t"T["Coord2D_t"][4]
#define WAYPOINT_LIST_LEN 4u
typedef Coord2D_t WaypointList_t[WAYPOINT_LIST_LEN];

// T"DiagLog_t"T["DiagEvent_t"][4*]
#define DIAG_LOG_MAX_LEN 4u
typedef struct DiagLog_tag
{
  uint8_t length;
  DiagEvent_t elements[DIAG_LOG_MAX_LEN];
} DiagLog_t;

// ConsumerAck: L
typedef uint32_t ConsumerAck_t;

#ifdef __cplusplus
}
#endif

#endif // REFNODES_TYPES_H
