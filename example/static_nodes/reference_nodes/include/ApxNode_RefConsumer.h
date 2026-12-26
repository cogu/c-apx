/*****************************************************************************
 * \file      ApxNode_RefConsumer.h
 * \brief     Hand-written reference static APX node API for RefConsumer
 *
 * Pre-signed ECDSA P-256 static consumer node covering the v0.5.0 APX IDL
 * v1.3 subset, symmetric read/callback validation, and O(log N) partition
 * dispatch (mixing callback ports with polled ports).
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_REFCONSUMER_H
#define APXNODE_REFCONSUMER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "RefNodes_Types.h"
#include "apx/error.h"
#include "apx/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
struct apx_client_tag;
struct apx_node_instance_tag;

#define APX_REFCONSUMER_PROVIDE_PORT_CONSUMERACK ((apx_port_id_t)0u)

#define APX_REFCONSUMER_REQUIRE_PORT_AMBIENTTEMP ((apx_port_id_t)0u)
#define APX_REFCONSUMER_REQUIRE_PORT_GEARMODE ((apx_port_id_t)1u)
#define APX_REFCONSUMER_REQUIRE_PORT_STEERINGANGLE ((apx_port_id_t)2u)
#define APX_REFCONSUMER_REQUIRE_PORT_ENGINERPM ((apx_port_id_t)3u)
#define APX_REFCONSUMER_REQUIRE_PORT_TORQUENM ((apx_port_id_t)4u)
#define APX_REFCONSUMER_REQUIRE_PORT_ODOMETERKM ((apx_port_id_t)5u)
#define APX_REFCONSUMER_REQUIRE_PORT_ENERGYDELTA ((apx_port_id_t)6u)
#define APX_REFCONSUMER_REQUIRE_PORT_TIMESTAMPNS ((apx_port_id_t)7u)
#define APX_REFCONSUMER_REQUIRE_PORT_FAULTACTIVE ((apx_port_id_t)8u)
#define APX_REFCONSUMER_REQUIRE_PORT_CONTROLBYTE ((apx_port_id_t)9u)
#define APX_REFCONSUMER_REQUIRE_PORT_CANFRAMEIDBYTES ((apx_port_id_t)10u)
#define APX_REFCONSUMER_REQUIRE_PORT_PAYLOADBLOB ((apx_port_id_t)11u)
#define APX_REFCONSUMER_REQUIRE_PORT_VINPREFIX ((apx_port_id_t)12u)
#define APX_REFCONSUMER_REQUIRE_PORT_STATIONNAME ((apx_port_id_t)13u)
#define APX_REFCONSUMER_REQUIRE_PORT_DRIVERTAG ((apx_port_id_t)14u)
#define APX_REFCONSUMER_REQUIRE_PORT_STATUSTEXT ((apx_port_id_t)15u)
#define APX_REFCONSUMER_REQUIRE_PORT_WHEELSPEEDS ((apx_port_id_t)16u)
#define APX_REFCONSUMER_REQUIRE_PORT_SAMPLEHISTORY ((apx_port_id_t)17u)
#define APX_REFCONSUMER_REQUIRE_PORT_DIAGEVENT ((apx_port_id_t)18u)
#define APX_REFCONSUMER_REQUIRE_PORT_VEHICLEPOSITION ((apx_port_id_t)19u)
#define APX_REFCONSUMER_REQUIRE_PORT_SENSORFRAME ((apx_port_id_t)20u)
#define APX_REFCONSUMER_REQUIRE_PORT_WAYPOINTS ((apx_port_id_t)21u)
#define APX_REFCONSUMER_REQUIRE_PORT_DIAGLOG ((apx_port_id_t)22u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_RefConsumer(struct apx_client_tag *client);
void ApxNode_Detach_RefConsumer(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_RefConsumer(void);
bool ApxNode_IsConnected_RefConsumer(void);

// Per-port connection count queries (.cin / .cout)
apx_port_count_t ApxNode_GetRequirePortConnectionCount_RefConsumer(apx_port_id_t port_id);
bool ApxNode_IsConnected_RefConsumer_AmbientTemp(void);
apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_AmbientTemp(void);
bool ApxNode_IsConnected_RefConsumer_OdometerKm(void);
apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_OdometerKm(void);
bool ApxNode_IsConnected_RefConsumer_DiagEvent(void);
apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_DiagEvent(void);
bool ApxNode_IsConnected_RefConsumer_ConsumerAck(void);
apx_port_count_t ApxNode_GetConnectionCount_RefConsumer_ConsumerAck(void);

// Typed provide-port Write function
apx_error_t ApxNode_Write_RefConsumer_ConsumerAck(ConsumerAck_t val);

// Typed require-port Read functions (symmetric validation; callers Pass buffers of size >= MAX_LEN + 1 for strings)
apx_error_t ApxNode_Read_RefConsumer_AmbientTemp(AmbientTemp_t *val);
apx_error_t ApxNode_Read_RefConsumer_GearMode(GearMode_t *val);
apx_error_t ApxNode_Read_RefConsumer_SteeringAngle(SteeringAngle_t *val);
apx_error_t ApxNode_Read_RefConsumer_EngineRpm(EngineRpm_t *val);
apx_error_t ApxNode_Read_RefConsumer_TorqueNm(TorqueNm_t *val);
apx_error_t ApxNode_Read_RefConsumer_OdometerKm(OdometerKm_t *val);
apx_error_t ApxNode_Read_RefConsumer_EnergyDelta(EnergyDelta_t *val);
apx_error_t ApxNode_Read_RefConsumer_TimestampNs(TimestampNs_t *val);
apx_error_t ApxNode_Read_RefConsumer_FaultActive(FaultActive_t *val);
apx_error_t ApxNode_Read_RefConsumer_ControlByte(ControlByte_t *val);
apx_error_t ApxNode_Read_RefConsumer_CanFrameIdBytes(uint8_t *val);
apx_error_t ApxNode_Read_RefConsumer_PayloadBlob(PayloadBlob_t *val);
apx_error_t ApxNode_Read_RefConsumer_VinPrefix(char *val);
apx_error_t ApxNode_Read_RefConsumer_StationName(char *val);
apx_error_t ApxNode_Read_RefConsumer_DriverTag(char *val);
apx_error_t ApxNode_Read_RefConsumer_StatusText(char *val);
apx_error_t ApxNode_Read_RefConsumer_WheelSpeeds(WheelSpeedElem_t *val);
apx_error_t ApxNode_Read_RefConsumer_SampleHistory(SampleHistory_t *val);
apx_error_t ApxNode_Read_RefConsumer_DiagEvent(DiagEvent_t *val);
apx_error_t ApxNode_Read_RefConsumer_VehiclePosition(VehiclePosition_t *val);
apx_error_t ApxNode_Read_RefConsumer_SensorFrame(SensorFrame_t *val);
apx_error_t ApxNode_Read_RefConsumer_Waypoints(Coord2D_t *val);
apx_error_t ApxNode_Read_RefConsumer_DiagLog(DiagLog_t *val);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_REFCONSUMER_H
