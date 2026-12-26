/*****************************************************************************
 * \file      ApxNode_RefProvider.h
 * \brief     Hand-written reference static APX node API for RefProvider
 *
 * Pre-compressed (no raw definition text in ROM) and pre-signed ECDSA P-256
 * static provider node covering the v0.5.0 APX IDL v1.3 subset.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_REFPROVIDER_H
#define APXNODE_REFPROVIDER_H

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

#define APX_REFPROVIDER_PROVIDE_PORT_AMBIENTTEMP ((apx_port_id_t)0u)
#define APX_REFPROVIDER_PROVIDE_PORT_GEARMODE ((apx_port_id_t)1u)
#define APX_REFPROVIDER_PROVIDE_PORT_STEERINGANGLE ((apx_port_id_t)2u)
#define APX_REFPROVIDER_PROVIDE_PORT_ENGINERPM ((apx_port_id_t)3u)
#define APX_REFPROVIDER_PROVIDE_PORT_TORQUENM ((apx_port_id_t)4u)
#define APX_REFPROVIDER_PROVIDE_PORT_ODOMETERKM ((apx_port_id_t)5u)
#define APX_REFPROVIDER_PROVIDE_PORT_ENERGYDELTA ((apx_port_id_t)6u)
#define APX_REFPROVIDER_PROVIDE_PORT_TIMESTAMPNS ((apx_port_id_t)7u)
#define APX_REFPROVIDER_PROVIDE_PORT_FAULTACTIVE ((apx_port_id_t)8u)
#define APX_REFPROVIDER_PROVIDE_PORT_CONTROLBYTE ((apx_port_id_t)9u)
#define APX_REFPROVIDER_PROVIDE_PORT_CANFRAMEIDBYTES ((apx_port_id_t)10u)
#define APX_REFPROVIDER_PROVIDE_PORT_PAYLOADBLOB ((apx_port_id_t)11u)
#define APX_REFPROVIDER_PROVIDE_PORT_VINPREFIX ((apx_port_id_t)12u)
#define APX_REFPROVIDER_PROVIDE_PORT_STATIONNAME ((apx_port_id_t)13u)
#define APX_REFPROVIDER_PROVIDE_PORT_DRIVERTAG ((apx_port_id_t)14u)
#define APX_REFPROVIDER_PROVIDE_PORT_STATUSTEXT ((apx_port_id_t)15u)
#define APX_REFPROVIDER_PROVIDE_PORT_WHEELSPEEDS ((apx_port_id_t)16u)
#define APX_REFPROVIDER_PROVIDE_PORT_SAMPLEHISTORY ((apx_port_id_t)17u)
#define APX_REFPROVIDER_PROVIDE_PORT_DIAGEVENT ((apx_port_id_t)18u)
#define APX_REFPROVIDER_PROVIDE_PORT_VEHICLEPOSITION ((apx_port_id_t)19u)
#define APX_REFPROVIDER_PROVIDE_PORT_SENSORFRAME ((apx_port_id_t)20u)
#define APX_REFPROVIDER_PROVIDE_PORT_WAYPOINTS ((apx_port_id_t)21u)
#define APX_REFPROVIDER_PROVIDE_PORT_DIAGLOG ((apx_port_id_t)22u)

#define APX_REFPROVIDER_REQUIRE_PORT_CONSUMERACK ((apx_port_id_t)0u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_RefProvider(struct apx_client_tag *client);
void ApxNode_Detach_RefProvider(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_RefProvider(void);
bool ApxNode_IsConnected_RefProvider(void);

// Per-port connection count queries (.cout / .cin)
apx_port_count_t ApxNode_GetProvidePortConnectionCount_RefProvider(apx_port_id_t port_id);
bool ApxNode_IsConnected_RefProvider_AmbientTemp(void);
apx_port_count_t ApxNode_GetConnectionCount_RefProvider_AmbientTemp(void);
bool ApxNode_IsConnected_RefProvider_DiagEvent(void);
apx_port_count_t ApxNode_GetConnectionCount_RefProvider_DiagEvent(void);
bool ApxNode_IsConnected_RefProvider_ConsumerAck(void);
apx_port_count_t ApxNode_GetConnectionCount_RefProvider_ConsumerAck(void);

// Typed provide-port Write functions (symmetric validation)
apx_error_t ApxNode_Write_RefProvider_AmbientTemp(AmbientTemp_t val);
apx_error_t ApxNode_Write_RefProvider_GearMode(GearMode_t val);
apx_error_t ApxNode_Write_RefProvider_SteeringAngle(SteeringAngle_t val);
apx_error_t ApxNode_Write_RefProvider_EngineRpm(EngineRpm_t val);
apx_error_t ApxNode_Write_RefProvider_TorqueNm(TorqueNm_t val);
apx_error_t ApxNode_Write_RefProvider_OdometerKm(OdometerKm_t val);
apx_error_t ApxNode_Write_RefProvider_EnergyDelta(EnergyDelta_t val);
apx_error_t ApxNode_Write_RefProvider_TimestampNs(TimestampNs_t val);
apx_error_t ApxNode_Write_RefProvider_FaultActive(FaultActive_t val);
apx_error_t ApxNode_Write_RefProvider_ControlByte(ControlByte_t val);
apx_error_t ApxNode_Write_RefProvider_CanFrameIdBytes(uint8_t const *val);
apx_error_t ApxNode_Write_RefProvider_PayloadBlob(PayloadBlob_t const *val);
apx_error_t ApxNode_Write_RefProvider_VinPrefix(char const *val);
apx_error_t ApxNode_Write_RefProvider_StationName(char const *val);
apx_error_t ApxNode_Write_RefProvider_DriverTag(char const *val);
apx_error_t ApxNode_Write_RefProvider_StatusText(char const *val);
apx_error_t ApxNode_Write_RefProvider_WheelSpeeds(WheelSpeedElem_t const *val);
apx_error_t ApxNode_Write_RefProvider_SampleHistory(SampleHistory_t const *val);
apx_error_t ApxNode_Write_RefProvider_DiagEvent(DiagEvent_t const *val);
apx_error_t ApxNode_Write_RefProvider_VehiclePosition(VehiclePosition_t const *val);
apx_error_t ApxNode_Write_RefProvider_SensorFrame(SensorFrame_t const *val);
apx_error_t ApxNode_Write_RefProvider_Waypoints(Coord2D_t const *val);
apx_error_t ApxNode_Write_RefProvider_DiagLog(DiagLog_t const *val);

// Typed require-port Read function
apx_error_t ApxNode_Read_RefProvider_ConsumerAck(ConsumerAck_t *val);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_REFPROVIDER_H
