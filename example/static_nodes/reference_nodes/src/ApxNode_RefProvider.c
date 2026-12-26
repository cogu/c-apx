/*****************************************************************************
 * \file      ApxNode_RefProvider.c
 * \brief     Hand-written reference static APX node implementation (RefProvider)
 *
 * Golden reference for py-apx static C99 node generation:
 *   - Pre-compressed DEFLATE definition in .rodata (no raw .apx text in ROM)
 *   - Precomputed SHA-256 digest and pre-signed ECDSA P-256 signature
 *   - Symmetric Write validation across scalars, strings, arrays, and records
 *   - Zero dependency on parser, compiler, VM, DTL, heap containers, or AUTOSAR headers
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_RefProvider.h"
#include "ApxNode_RefProvider_Cbk.h"
#include "adt_utf8.h"
#include "apx/static_node.h"
#include "bstr.h"
#include "pack.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_UNCOMPRESSED_DEFINITION_LEN 1741u
#define APX_COMPRESSED_DEFINITION_LEN 728u

#define APX_OUT_PORT_DATA_LEN 222u
#define APX_IN_PORT_DATA_LEN 4u

#define APX_NUM_PROVIDE_PORTS 23u
#define APX_NUM_REQUIRE_PORTS 1u

#define APX_TX_OFFSET_AMBIENTTEMP 0u
#define APX_TX_LEN_AMBIENTTEMP 1u

#define APX_TX_OFFSET_GEARMODE 1u
#define APX_TX_LEN_GEARMODE 1u

#define APX_TX_OFFSET_STEERINGANGLE 2u
#define APX_TX_LEN_STEERINGANGLE 2u

#define APX_TX_OFFSET_ENGINERPM 4u
#define APX_TX_LEN_ENGINERPM 2u

#define APX_TX_OFFSET_TORQUENM 6u
#define APX_TX_LEN_TORQUENM 4u

#define APX_TX_OFFSET_ODOMETERKM 10u
#define APX_TX_LEN_ODOMETERKM 4u

#define APX_TX_OFFSET_ENERGYDELTA 14u
#define APX_TX_LEN_ENERGYDELTA 8u

#define APX_TX_OFFSET_TIMESTAMPNS 22u
#define APX_TX_LEN_TIMESTAMPNS 8u

#define APX_TX_OFFSET_FAULTACTIVE 30u
#define APX_TX_LEN_FAULTACTIVE 1u

#define APX_TX_OFFSET_CONTROLBYTE 31u
#define APX_TX_LEN_CONTROLBYTE 1u

#define APX_TX_OFFSET_CANFRAMEIDBYTES 32u
#define APX_TX_LEN_CANFRAMEIDBYTES 4u

#define APX_TX_OFFSET_PAYLOADBLOB 36u
#define APX_TX_LEN_PAYLOADBLOB 9u

#define APX_TX_OFFSET_VINPREFIX 45u
#define APX_TX_LEN_VINPREFIX 8u

#define APX_TX_OFFSET_STATIONNAME 53u
#define APX_TX_LEN_STATIONNAME 12u

#define APX_TX_OFFSET_DRIVERTAG 65u
#define APX_TX_LEN_DRIVERTAG 11u

#define APX_TX_OFFSET_STATUSTEXT 76u
#define APX_TX_LEN_STATUSTEXT 17u

#define APX_TX_OFFSET_WHEELSPEEDS 93u
#define APX_TX_LEN_WHEELSPEEDS 8u

#define APX_TX_OFFSET_SAMPLEHISTORY 101u
#define APX_TX_LEN_SAMPLEHISTORY 13u

#define APX_TX_OFFSET_DIAGEVENT 114u
#define APX_TX_LEN_DIAGEVENT 13u

#define APX_TX_OFFSET_VEHICLEPOSITION 127u
#define APX_TX_LEN_VEHICLEPOSITION 6u

#define APX_TX_OFFSET_SENSORFRAME 133u
#define APX_TX_LEN_SENSORFRAME 20u

#define APX_TX_OFFSET_WAYPOINTS 153u
#define APX_TX_LEN_WAYPOINTS 16u

#define APX_TX_OFFSET_DIAGLOG 169u
#define APX_TX_LEN_DIAGLOG 53u

#define APX_WIRE_SIZE_PAYLOADBLOB_T 9u
#define APX_WIRE_SIZE_DIAGEVENT_T 13u
#define APX_WIRE_SIZE_COORD2D_T 4u
#define APX_WIRE_SIZE_VEHICLEPOSITION_T 6u
#define APX_WIRE_SIZE_SENSORFRAME_T 20u

#define APX_RX_OFFSET_CONSUMERACK 0u
#define APX_RX_LEN_CONSUMERACK 4u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t pack_PayloadBlob_t(uint8_t *buf, apx_size_t size, PayloadBlob_t const *val);
static apx_error_t pack_DiagEvent_t(uint8_t *buf, apx_size_t size, DiagEvent_t const *val);
static apx_error_t pack_Coord2D_t(uint8_t *buf, apx_size_t size, Coord2D_t const *val);
static apx_error_t pack_VehiclePosition_t(uint8_t *buf, apx_size_t size, VehiclePosition_t const *val);
static apx_error_t pack_SensorFrame_t(uint8_t *buf, apx_size_t size, SensorFrame_t const *val);
static apx_error_t unpack_ConsumerAck(uint8_t const *buf, apx_size_t size, ConsumerAck_t *val);
static void on_require_port_ConsumerAck_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

// Pre-compressed zlib-wrapped DEFLATE bytes of RefProvider.apx (1741 -> 728 bytes).
// Signed with tests/certs/client_key.pem via apx-sign.
static uint8_t const m_compressed_definition[APX_COMPRESSED_DEFINITION_LEN] = {0x78u, 0xDAu, 0x6Du, 0x94u, 0x6Du, 0x6Fu,
  0xDAu, 0x30u, 0x10u, 0xC7u, 0xDFu, 0xF7u, 0x63u, 0xF8u, 0x15u, 0x54u, 0x74u, 0x0Bu, 0x50u, 0x26u, 0x56u, 0xA9u, 0x2Fu,
  0xA0u, 0xB4u, 0x6Bu, 0x35u, 0xC6u, 0xB2u, 0x12u, 0xD1u, 0x56u, 0x08u, 0x4Du, 0x86u, 0x5Cu, 0x53u, 0xABu, 0x49u, 0x4Cu,
  0x1Du, 0x83u, 0x8Au, 0xAAu, 0x7Eu, 0xF7u, 0xDDu, 0xD9u, 0x49u, 0xB0u, 0x61u, 0x41u, 0x42u, 0xE1u, 0xEEu, 0x7Fu, 0xE7u,
  0x7Bu, 0xF0u, 0x8Fu, 0x41u, 0xF8u, 0xF8u, 0xB5u, 0xFDu, 0xA5u, 0x7Bu, 0x32u, 0x61u, 0xF7u, 0xF0u, 0x1Cu, 0x2Au, 0xB9u,
  0x15u, 0x31u, 0x28u, 0x76u, 0x12u, 0xB1u, 0x41u, 0xB6u, 0x14u, 0x90u, 0xEBu, 0x08u, 0xB2u, 0xF5u, 0x5Fu, 0xCDu, 0x56u,
  0x8Du, 0xB3u, 0xF3u, 0xA0u, 0xD5u, 0xEEu, 0xF4u, 0x9Au, 0xE8u, 0xFAu, 0x01u, 0x5Cu, 0xFDu, 0x92u, 0x31u, 0xA0u, 0xFDu,
  0xAAu, 0x11u, 0xB4u, 0xBAu, 0xCDu, 0x8Bu, 0x59u, 0xD4u, 0x60u, 0x21u, 0x57u, 0xAFu, 0xACu, 0x85u, 0x69u, 0xB6u, 0xA0u,
  0x0Au, 0xC0u, 0xB7u, 0x09u, 0x6Cu, 0xB4u, 0xE2u, 0x29u, 0xBEu, 0x8Du, 0x94u, 0xD8u, 0x02u, 0xA3u, 0xD0u, 0xA9u, 0x06u,
  0x50u, 0x22u, 0x4Fu, 0x06u, 0x79u, 0x92u, 0x52u, 0x7Cu, 0xD1u, 0x38u, 0x6Bu, 0x07u, 0x01u, 0x66u, 0xC6u, 0x2Fu, 0xF2u,
  0x5Fu, 0xE7u, 0x89u, 0xC8u, 0xE1u, 0x7Eu, 0x9Du, 0xA1u, 0x6Fu, 0x8Au, 0xB9u, 0x3Bu, 0x41u, 0xE9u, 0x88u, 0xA4u, 0x7Au,
  0xDBu, 0xC0u, 0x84u, 0xECu, 0xA9u, 0x8Du, 0x29u, 0xA3u, 0xACu, 0xFBu, 0x77u, 0x2Cu, 0x33u, 0xD0u, 0xA0u, 0x7Eu, 0x92u,
  0x60u, 0xDCu, 0xA8u, 0x5Cu, 0x65u, 0x4Eu, 0x50u, 0xC9u, 0x6Eu, 0x04u, 0xA9u, 0xE6u, 0xE8u, 0x7Cu, 0x6Bu, 0x9Cu, 0xF5u,
  0x82u, 0xEAu, 0x69u, 0xEDu, 0x5Fu, 0xCDu, 0x21u, 0x22u, 0x83u, 0x42u, 0xF3u, 0x6Cu, 0x3Du, 0x29u, 0x50u, 0xF9u, 0x07u,
  0x2Du, 0x37u, 0x7Cu, 0x93u, 0xEAu, 0xC1u, 0x4Au, 0x63u, 0xFDu, 0x68u, 0x59u, 0xA2u, 0xE5u, 0x4Au, 0xE6u, 0x5Au, 0xC9u,
  0x74u, 0xB8u, 0xD3u, 0x64u, 0x19u, 0x92u, 0x85u, 0xE7u, 0x37u, 0x8Au, 0x67u, 0x70u, 0x17u, 0x93u, 0x91u, 0x22u, 0x87u,
  0xF3u, 0xF3u, 0x05u, 0x3Au, 0x42u, 0xBEu, 0x4Bu, 0x25u, 0x8Fu, 0x87u, 0xA9u, 0x5Cu, 0x1Au, 0x63u, 0xFFu, 0x94u, 0xACu,
  0x33u, 0x91u, 0x87u, 0x0Au, 0x9Eu, 0xC5u, 0x3Bu, 0xDAu, 0xF8u, 0xBCu, 0xBFu, 0x30u, 0x53u, 0xE1u, 0x5Au, 0xC8u, 0x7Cu,
  0x82u, 0x49u, 0xD0u, 0x38u, 0x98u, 0xB7u, 0x3Bu, 0x64u, 0x35u, 0x53u, 0x53u, 0x11u, 0x4Fu, 0x8Cu, 0xB0u, 0x1Du, 0x9Cu,
  0x56u, 0xD2u, 0x4Du, 0x11u, 0xC1u, 0xBBu, 0xB6u, 0xCAu, 0x6Fu, 0xC6u, 0xFAu, 0xF0u, 0x02u, 0x90u, 0x4Eu, 0xD7u, 0x00u,
  0x71u, 0x51u, 0x0Eu, 0x8Eu, 0x1Au, 0x6Bu, 0xDAu, 0x32u, 0xA6u, 0xD8u, 0x50u, 0x0Au, 0xB7u, 0xA2u, 0xD0u, 0x52u, 0xEDu,
  0xECu, 0xCCu, 0x7Bu, 0xB6u, 0xF5u, 0xE6u, 0xDCu, 0x86u, 0x8Fu, 0x04u, 0x4Fu, 0xAEu, 0xB7u, 0xB8u, 0x6Du, 0xF4u, 0x7Eu,
  0x60u, 0x87u, 0x31u, 0x98u, 0x1Cu, 0xDFu, 0xF1u, 0x69u, 0xB2u, 0x31u, 0x5Fu, 0x42u, 0x8Au, 0x47u, 0x61u, 0xF5u, 0x6Cu,
  0x4Au, 0xCBu, 0x15u, 0x7Au, 0x57u, 0xEEu, 0x9Du, 0xD9u, 0xC9u, 0xB0u, 0xE5u, 0xA7u, 0x19u, 0x8Cu, 0x54u, 0x71u, 0x67u,
  0x64u, 0x52u, 0x3Cu, 0xFAu, 0x8Bu, 0x65u, 0x4Fu, 0xFEu, 0x6Fu, 0x92u, 0xCFu, 0xE0u, 0x45u, 0xACu, 0x52u, 0x08u, 0x65u,
  0x21u, 0xA8u, 0xF7u, 0xF2u, 0x64u, 0x4Cu, 0xC1u, 0xA2u, 0xB9u, 0x93u, 0x6Bu, 0xC1u, 0x6Eu, 0x81u, 0xC7u, 0x78u, 0x63u,
  0x4Cu, 0x45u, 0xDDu, 0x1Eu, 0x56u, 0x44u, 0xD1u, 0x53u, 0xC8u, 0x0Bu, 0xA9u, 0xCCu, 0xD8u, 0x4Du, 0x24u, 0x89u, 0xF0u,
  0xDEu, 0xD2u, 0xE0u, 0xF1u, 0x06u, 0x9Au, 0x80u, 0xC2u, 0x6Bu, 0xB4u, 0xBBu, 0xA8u, 0xD6u, 0x41u, 0xF9u, 0xFDu, 0xCDu,
  0x50u, 0x5Fu, 0x6Fu, 0xECu, 0x8Au, 0xF2u, 0x3Eu, 0xF0u, 0xDDu, 0x5Au, 0x8Au, 0x5Cu, 0x8Fu, 0x71u, 0x5Au, 0xE8u, 0xF1u,
  0x4Bu, 0xB1u, 0xE3u, 0xA4u, 0x61u, 0x8Du, 0x65u, 0x62u, 0xBDu, 0xEEu, 0xE4u, 0xD0u, 0x8Fu, 0xD3u, 0x0Cu, 0x5Du, 0x72u,
  0x48u, 0xE2u, 0x83u, 0xB4u, 0xB8u, 0xB8u, 0xECu, 0x04u, 0x28u, 0xAAu, 0x18u, 0x22u, 0x85u, 0xC3u, 0x13u, 0xBAu, 0xC9u,
  0xEBu, 0x61u, 0x42u, 0x92u, 0x43u, 0x6Eu, 0x4Au, 0x5Du, 0x8Du, 0x0Bu, 0x69u, 0x5Cu, 0x76u, 0xD0u, 0xDFu, 0x0Fu, 0x48u,
  0x51u, 0x71u, 0x43u, 0x02u, 0x87u, 0xA1u, 0x32u, 0x7Eu, 0x8Fu, 0x0Du, 0xF9u, 0x3Du, 0x88u, 0xEAu, 0x13u, 0x6Au, 0x78u,
  0xECu, 0x19u, 0x2Eu, 0x4Bu, 0xA5u, 0xC6u, 0xC1u, 0xC6u, 0x1Cu, 0xE3u, 0x51u, 0x54u, 0x6Au, 0x1Cu, 0x90u, 0x48u, 0xE3u,
  0x73u, 0x55u, 0x6Au, 0x1Cu, 0xB4u, 0xECu, 0xE4u, 0x5Du, 0xD2u, 0x68u, 0xB2u, 0x07u, 0xA4u, 0x19u, 0xD1u, 0x11u, 0x7Cu,
  0x24u, 0x74u, 0xF6u, 0xFBu, 0x9Fu, 0x75u, 0x5Fu, 0x5Cu, 0x7Eu, 0x7Cu, 0xA2u, 0xA8u, 0x06u, 0x91u, 0x24u, 0x2Eu, 0x95u,
  0x28u, 0x60u, 0x4Fu, 0x33u, 0xFBu, 0x0Fu, 0xC2u, 0xCCu, 0x36u, 0x6Au, 0x3Cu, 0xEDu, 0x2Eu, 0x5Cu, 0x5Au, 0x49u, 0x7Cu,
  0x17u, 0xE3u, 0x96u, 0x50u, 0x58u, 0x13u, 0x6Bu, 0xAEu, 0x86u, 0x83u, 0x2Fu, 0x89u, 0xAAu, 0x4Cu, 0x96u, 0xDEu, 0x2Au,
  0x51u, 0xCDu, 0x72u, 0x25u, 0x71u, 0x50u, 0x26u, 0x8Du, 0x4Fu, 0x36u, 0x95u, 0x1Eu, 0xB4u, 0xCCu, 0x87u, 0x3Au, 0xF0u,
  0xC8u, 0x36u, 0x19u, 0x0Fu, 0x50u, 0xAFu, 0x5Au, 0xADu, 0xAFu, 0xE9u, 0xD1u, 0x9Du, 0x35u, 0x09u, 0x19u, 0xABu, 0x32u,
  0x1Eu, 0x50u, 0x69u, 0x26u, 0x73u, 0x04u, 0x2Au, 0x05u, 0x51u, 0x19u, 0x9Fu, 0x65u, 0x15u, 0x7Bu, 0x16u, 0x4Du, 0x0Du,
  0x1Eu, 0x9Au, 0xB4u, 0x8Du, 0x0Au, 0x2Au, 0xDBu, 0x90u, 0x4Fu, 0xD8u, 0x3Eu, 0xD7u, 0xD1u, 0x77u, 0x55u, 0x38u, 0xC2u,
  0x56u, 0x95u, 0x6Du, 0xB9u, 0xB3u, 0x5Du, 0xDDu, 0xD3u, 0x05u, 0x29u, 0x36u, 0x19u, 0xA8u, 0xC1u, 0xEAu, 0x95u, 0x8Du,
  0xE9u, 0x0Au, 0xFDu, 0x03u, 0x1Du, 0xABu, 0x2Bu, 0x50u};

static uint8_t const m_provide_init_data[APX_OUT_PORT_DATA_LEN] = {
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

static uint8_t const m_require_init_data[APX_IN_PORT_DATA_LEN] = {
  0x00u, 0x00u, 0x00u, 0x00u, // ConsumerAck := 0
};

static uint16_t const m_require_port_offsets[APX_NUM_REQUIRE_PORTS + 1u] = {
  APX_RX_OFFSET_CONSUMERACK,
  APX_IN_PORT_DATA_LEN,
};

static apx_static_require_port_dispatch_func_t *const m_require_port_dispatch[APX_NUM_REQUIRE_PORTS] = {
  on_require_port_ConsumerAck_written,
};

static apx_static_node_desc_t const m_node_desc = {
  "RefProvider",
  1,
  3,
  NULL, // No uncompressed text in ROM
  0u,
  &m_compressed_definition[0],
  APX_COMPRESSED_DEFINITION_LEN,
  APX_UNCOMPRESSED_DEFINITION_LEN,
  true,
  {0x86u, 0xB2u, 0x99u, 0x29u, 0xE6u, 0xC6u, 0x38u, 0x82u, 0x10u, 0x6Fu, 0x97u, 0x33u, 0xBCu, 0xC1u, 0xA6u, 0x64u,
    0xC2u, 0x8Fu, 0x9Au, 0x0Cu, 0xEFu, 0x85u, 0xB1u, 0x4Du, 0x69u, 0xB9u, 0xCBu, 0x59u, 0x9Bu, 0xFFu, 0x78u, 0x9Eu},
  RMF_SIGNATURE_TYPE_ECDSA_P256,
  {0x98u, 0x91u, 0x02u, 0xAFu, 0x07u, 0x2Fu, 0x70u, 0x23u, 0x01u, 0xA6u, 0x13u, 0xFAu, 0x0Fu, 0xCBu, 0x8Du, 0x3Fu,
    0x61u, 0x8Eu, 0xD7u, 0x1Eu, 0x85u, 0xB9u, 0xFCu, 0xB3u, 0xDAu, 0x79u, 0x92u, 0x6Fu, 0x70u, 0x8Fu, 0x99u, 0x03u,
    0x77u, 0x82u, 0xCBu, 0x37u, 0xCAu, 0xE4u, 0x98u, 0x28u, 0xA9u, 0xAEu, 0x29u, 0xF4u, 0x6Du, 0x19u, 0xD9u, 0x44u,
    0xDFu, 0xF8u, 0xBBu, 0xBCu, 0xCCu, 0x2Fu, 0x41u, 0xCAu, 0x6Bu, 0x7Au, 0xADu, 0xFFu, 0x39u, 0x1Bu, 0x19u, 0x54u},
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
apx_error_t ApxNode_Attach_RefProvider(struct apx_client_tag *client)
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

void ApxNode_Detach_RefProvider(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_RefProvider(void) { return m_node; }

bool ApxNode_IsConnected_RefProvider(void) { return apx_static_node_is_connected(m_node); }

apx_port_count_t ApxNode_GetProvidePortConnectionCount_RefProvider(apx_port_id_t port_id)
{
  return apx_static_node_get_provide_port_connection_count(m_node, port_id);
}

bool ApxNode_IsConnected_RefProvider_AmbientTemp(void)
{
  return ApxNode_GetConnectionCount_RefProvider_AmbientTemp() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_RefProvider_AmbientTemp(void)
{
  return apx_static_node_get_provide_port_connection_count(m_node, APX_REFPROVIDER_PROVIDE_PORT_AMBIENTTEMP);
}

bool ApxNode_IsConnected_RefProvider_DiagEvent(void) { return ApxNode_GetConnectionCount_RefProvider_DiagEvent() > 0u; }

apx_port_count_t ApxNode_GetConnectionCount_RefProvider_DiagEvent(void)
{
  return apx_static_node_get_provide_port_connection_count(m_node, APX_REFPROVIDER_PROVIDE_PORT_DIAGEVENT);
}

bool ApxNode_IsConnected_RefProvider_ConsumerAck(void)
{
  return ApxNode_GetConnectionCount_RefProvider_ConsumerAck() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_RefProvider_ConsumerAck(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_REFPROVIDER_REQUIRE_PORT_CONSUMERACK);
}

apx_error_t ApxNode_Write_RefProvider_AmbientTemp(AmbientTemp_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if ((val < AmbientTemp_t_LOWER_LIMIT) || (val > AmbientTemp_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_AMBIENTTEMP];
  cutil_pack_i8(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_AMBIENTTEMP, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_GearMode(GearMode_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (val > GearMode_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_GEARMODE];
  buf[0] = val;
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_GEARMODE, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_SteeringAngle(SteeringAngle_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if ((val < SteeringAngle_t_LOWER_LIMIT) || (val > SteeringAngle_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_STEERINGANGLE];
  cutil_pack_i16_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_STEERINGANGLE, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_EngineRpm(EngineRpm_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (val > EngineRpm_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_ENGINERPM];
  cutil_pack_u16_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_ENGINERPM, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_TorqueNm(TorqueNm_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if ((val < TorqueNm_t_LOWER_LIMIT) || (val > TorqueNm_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_TORQUENM];
  cutil_pack_i32_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_TORQUENM, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_OdometerKm(OdometerKm_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (val > OdometerKm_t_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_ODOMETERKM];
  cutil_pack_u32_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_ODOMETERKM, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_EnergyDelta(EnergyDelta_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if ((val < EnergyDelta_t_LOWER_LIMIT) || (val > EnergyDelta_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_ENERGYDELTA];
  cutil_pack_i64_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_ENERGYDELTA, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_TimestampNs(TimestampNs_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_TIMESTAMPNS];
  cutil_pack_u64_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_TIMESTAMPNS, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_FaultActive(FaultActive_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_FAULTACTIVE];
  buf[0] = val ? 1u : 0u;
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_FAULTACTIVE, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_ControlByte(ControlByte_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_CONTROLBYTE];
  buf[0] = val;
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_CONTROLBYTE, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_CanFrameIdBytes(uint8_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  return apx_static_node_write_provide_data(
    m_node, APX_TX_OFFSET_CANFRAMEIDBYTES, val, (apx_size_t)CAN_FRAME_ID_BYTES_LEN);
}

apx_error_t ApxNode_Write_RefProvider_PayloadBlob(PayloadBlob_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_PAYLOADBLOB];
  apx_error_t const rc = pack_PayloadBlob_t(&buf[0], sizeof(buf), val);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_PAYLOADBLOB, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_VinPrefix(char const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  size_t const len = bstr_strlen(val, VIN_PREFIX_LEN + 1u);
  if (len > VIN_PREFIX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t buf[APX_TX_LEN_VINPREFIX];
  memset(&buf[0], 0, sizeof(buf));
  if (len > 0u)
  {
    memcpy(&buf[0], val, len);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_VINPREFIX, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_StationName(char const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  size_t const len = bstr_strlen(val, STATION_NAME_LEN + 1u);
  if (len > STATION_NAME_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (!adt_utf8_is_valid((uint8_t const *)val, len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  uint8_t buf[APX_TX_LEN_STATIONNAME];
  memset(&buf[0], 0, sizeof(buf));
  if (len > 0u)
  {
    memcpy(&buf[0], val, len);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_STATIONNAME, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_DriverTag(char const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  size_t const len = bstr_strlen(val, DRIVER_TAG_MAX_LEN + 1u);
  if (len > DRIVER_TAG_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t buf[APX_TX_LEN_DRIVERTAG];
  memset(&buf[0], 0, sizeof(buf));
  buf[0] = (uint8_t)len;
  if (len > 0u)
  {
    memcpy(&buf[1], val, len);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_DRIVERTAG, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_StatusText(char const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  size_t const len = bstr_strlen(val, STATUS_TEXT_MAX_LEN + 1u);
  if (len > STATUS_TEXT_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (!adt_utf8_is_valid((uint8_t const *)val, len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  uint8_t buf[APX_TX_LEN_STATUSTEXT];
  memset(&buf[0], 0, sizeof(buf));
  buf[0] = (uint8_t)len;
  if (len > 0u)
  {
    memcpy(&buf[1], val, len);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_STATUSTEXT, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_WheelSpeeds(WheelSpeedElem_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  for (size_t i = 0u; i < WHEEL_SPEEDS_LEN; ++i)
  {
    if (val[i] > WheelSpeedElem_t_UPPER_LIMIT)
    {
      return APX_VALUE_RANGE_ERROR;
    }
  }
  uint8_t buf[APX_TX_LEN_WHEELSPEEDS];
  for (size_t i = 0u; i < WHEEL_SPEEDS_LEN; ++i)
  {
    cutil_pack_u16_le(&buf[i * 2u], val[i]);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_WHEELSPEEDS, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_SampleHistory(SampleHistory_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (val->length > SAMPLE_HISTORY_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    if ((val->elements[i] < SampleHistoryElem_t_LOWER_LIMIT) || (val->elements[i] > SampleHistoryElem_t_UPPER_LIMIT))
    {
      return APX_VALUE_RANGE_ERROR;
    }
  }
  uint8_t buf[APX_TX_LEN_SAMPLEHISTORY];
  memset(&buf[0], 0, sizeof(buf));
  buf[0] = val->length;
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    cutil_pack_i16_le(&buf[1u + ((size_t)i * 2u)], val->elements[i]);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_SAMPLEHISTORY, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_DiagEvent(DiagEvent_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_DIAGEVENT];
  apx_error_t const rc = pack_DiagEvent_t(&buf[0], sizeof(buf), val);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_DIAGEVENT, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_VehiclePosition(VehiclePosition_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_VEHICLEPOSITION];
  apx_error_t const rc = pack_VehiclePosition_t(&buf[0], sizeof(buf), val);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_VEHICLEPOSITION, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_SensorFrame(SensorFrame_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_SENSORFRAME];
  apx_error_t const rc = pack_SensorFrame_t(&buf[0], sizeof(buf), val);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_SENSORFRAME, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_Waypoints(Coord2D_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_WAYPOINTS];
  for (size_t i = 0u; i < WAYPOINT_LIST_LEN; ++i)
  {
    apx_error_t const rc = pack_Coord2D_t(&buf[i * APX_WIRE_SIZE_COORD2D_T], APX_WIRE_SIZE_COORD2D_T, &val[i]);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_WAYPOINTS, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Write_RefProvider_DiagLog(DiagLog_t const *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (val->length > DIAG_LOG_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t buf[APX_TX_LEN_DIAGLOG];
  memset(&buf[0], 0, sizeof(buf));
  buf[0] = val->length;
  for (uint8_t i = 0u; i < val->length; ++i)
  {
    apx_error_t const rc = pack_DiagEvent_t(
      &buf[1u + ((size_t)i * APX_WIRE_SIZE_DIAGEVENT_T)], APX_WIRE_SIZE_DIAGEVENT_T, &val->elements[i]);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_DIAGLOG, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Read_RefProvider_ConsumerAck(ConsumerAck_t *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_RX_LEN_CONSUMERACK];
  apx_error_t const rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_CONSUMERACK, &buf[0], sizeof(buf));
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return unpack_ConsumerAck(&buf[0], sizeof(buf), val);
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t pack_PayloadBlob_t(uint8_t *buf, apx_size_t size, PayloadBlob_t const *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_PAYLOADBLOB_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (val->length > PAYLOAD_BLOB_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  memset(&buf[0], 0, APX_WIRE_SIZE_PAYLOADBLOB_T);
  buf[0] = val->length;
  if (val->length > 0u)
  {
    memcpy(&buf[1], &val->data[0], val->length);
  }
  return APX_NO_ERROR;
}

static apx_error_t pack_DiagEvent_t(uint8_t *buf, apx_size_t size, DiagEvent_t const *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_DIAGEVENT_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (val->Code > DIAG_EVENT_CODE_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  size_t const label_len = bstr_strlen(&val->Label[0], DIAG_EVENT_LABEL_MAX_LEN + 1u);
  if (label_len > DIAG_EVENT_LABEL_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (!adt_utf8_is_valid((uint8_t const *)&val->Label[0], label_len))
  {
    return APX_VALUE_CONVERSION_ERROR;
  }
  if (val->Severity > DIAG_EVENT_SEVERITY_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }

  // Record layout with deterministic padded_next slot for dynamic Label A[8*]:
  //   [0..1]   Code (uint16 LE)
  //   [2]      Label length K (0..8)
  //   [3..10]  Label payload (K bytes + 8-K zero-pad bytes)
  //   [11]     Severity (uint8, fixed offset regardless of K)
  //   [12]     Active (bool, fixed offset regardless of K)
  memset(&buf[0], 0, APX_WIRE_SIZE_DIAGEVENT_T);
  cutil_pack_u16_le(&buf[0], val->Code);
  buf[2] = (uint8_t)label_len;
  if (label_len > 0u)
  {
    memcpy(&buf[3], &val->Label[0], label_len);
  }
  buf[11] = val->Severity;
  buf[12] = val->Active ? 1u : 0u;
  return APX_NO_ERROR;
}

static apx_error_t pack_Coord2D_t(uint8_t *buf, apx_size_t size, Coord2D_t const *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_COORD2D_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((val->X < COORD2D_X_LOWER_LIMIT) || (val->X > COORD2D_X_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  if ((val->Y < COORD2D_Y_LOWER_LIMIT) || (val->Y > COORD2D_Y_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  cutil_pack_i16_le(&buf[0], val->X);
  cutil_pack_i16_le(&buf[2], val->Y);
  return APX_NO_ERROR;
}

static apx_error_t pack_VehiclePosition_t(uint8_t *buf, apx_size_t size, VehiclePosition_t const *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_VEHICLEPOSITION_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_error_t const rc = pack_Coord2D_t(&buf[0], APX_WIRE_SIZE_COORD2D_T, &val->Coord);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (val->Heading > VEHICLE_POSITION_HEADING_UPPER_LIMIT)
  {
    return APX_VALUE_RANGE_ERROR;
  }
  cutil_pack_u16_le(&buf[4], val->Heading);
  return APX_NO_ERROR;
}

static apx_error_t pack_SensorFrame_t(uint8_t *buf, apx_size_t size, SensorFrame_t const *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_WIRE_SIZE_SENSORFRAME_T))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  for (size_t i = 0u; i < SENSOR_FRAME_READINGS_LEN; ++i)
  {
    if ((val->Readings[i] < SENSOR_FRAME_READINGS_LOWER_LIMIT) ||
      (val->Readings[i] > SENSOR_FRAME_READINGS_UPPER_LIMIT))
    {
      return APX_VALUE_RANGE_ERROR;
    }
  }
  // Record layout with deterministic padded_next slot for dynamic Payload B[8*]:
  //   [0..3]   Header (B[4])
  //   [4..9]   Readings (s(-500,500)[3], int16 LE)
  //   [10..18] Payload (PayloadBlob_t: 1-byte len K + 8-byte slot)
  //   [19]     Seq (uint8, fixed offset regardless of K)
  memset(&buf[0], 0, APX_WIRE_SIZE_SENSORFRAME_T);
  memcpy(&buf[0], &val->Header[0], SENSOR_FRAME_HEADER_LEN);
  for (size_t i = 0u; i < SENSOR_FRAME_READINGS_LEN; ++i)
  {
    cutil_pack_i16_le(&buf[4u + (i * 2u)], val->Readings[i]);
  }
  apx_error_t const rc = pack_PayloadBlob_t(&buf[10], APX_WIRE_SIZE_PAYLOADBLOB_T, &val->Payload);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  buf[19] = val->Seq;
  return APX_NO_ERROR;
}

static apx_error_t unpack_ConsumerAck(uint8_t const *buf, apx_size_t size, ConsumerAck_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_CONSUMERACK))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *val = cutil_unpack_u32_le(&buf[0]);
  return APX_NO_ERROR;
}

static void on_require_port_ConsumerAck_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  ConsumerAck_t val = 0u;
  apx_error_t const rc = unpack_ConsumerAck(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    RefProvider_ConsumerAck_Cbk(val);
  }
  else
  {
    RefProvider_OnReadError_Cbk(APX_REFPROVIDER_REQUIRE_PORT_CONSUMERACK, rc);
  }
}

static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    apx_port_count_t const count = apx_static_node_get_provide_port_connection_count(m_node, port_id);
    RefProvider_ProvidePortConnectionCount_Cbk(port_id, count);
  }
}

static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    if (port_id == APX_REFPROVIDER_REQUIRE_PORT_CONSUMERACK)
    {
      RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_static_node_get_require_port_connection_count(m_node, port_id));
    }
  }
}
