/*****************************************************************************
 * \file      ApxNode_RefConsumer_Cbk.h
 * \brief     Application callback prototypes for static node RefConsumer
 *
 * Note: OdometerKm (port 5) and CanFrameIdBytes (port 10) are intentionally
 * configured as polled ports (NULL entries in the partition dispatch table)
 * to verify that batched multi-port writes skip non-callback ports cleanly.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_REFCONSUMER_CBK_H
#define APXNODE_REFCONSUMER_CBK_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "RefNodes_Types.h"
#include "apx/error.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
void RefConsumer_AmbientTemp_Cbk(AmbientTemp_t val);
void RefConsumer_GearMode_Cbk(GearMode_t val);
void RefConsumer_SteeringAngle_Cbk(SteeringAngle_t val);
void RefConsumer_EngineRpm_Cbk(EngineRpm_t val);
void RefConsumer_TorqueNm_Cbk(TorqueNm_t val);
// Port 5 (OdometerKm) is polled via ApxNode_Read_RefConsumer_OdometerKm()
void RefConsumer_EnergyDelta_Cbk(EnergyDelta_t val);
void RefConsumer_TimestampNs_Cbk(TimestampNs_t val);
void RefConsumer_FaultActive_Cbk(FaultActive_t val);
void RefConsumer_ControlByte_Cbk(ControlByte_t val);
// Port 10 (CanFrameIdBytes) is polled via ApxNode_Read_RefConsumer_CanFrameIdBytes()
void RefConsumer_PayloadBlob_Cbk(PayloadBlob_t const *val);
void RefConsumer_VinPrefix_Cbk(char const *val);
void RefConsumer_StationName_Cbk(char const *val);
void RefConsumer_DriverTag_Cbk(char const *val);
void RefConsumer_StatusText_Cbk(char const *val);
void RefConsumer_WheelSpeeds_Cbk(WheelSpeedElem_t const *val);
void RefConsumer_SampleHistory_Cbk(SampleHistory_t const *val);
void RefConsumer_DiagEvent_Cbk(DiagEvent_t const *val);
void RefConsumer_VehiclePosition_Cbk(VehiclePosition_t const *val);
void RefConsumer_SensorFrame_Cbk(SensorFrame_t const *val);
void RefConsumer_Waypoints_Cbk(Coord2D_t const *val);
void RefConsumer_DiagLog_Cbk(DiagLog_t const *val);

void RefConsumer_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count);
void RefConsumer_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count);
void RefConsumer_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_REFCONSUMER_CBK_H
