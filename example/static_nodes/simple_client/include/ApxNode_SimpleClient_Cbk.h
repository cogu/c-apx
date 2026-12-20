/*****************************************************************************
 * \file      ApxNode_SimpleClient_Cbk.h
 * \brief     Application callback prototypes for static node SimpleClient
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_SIMPLECLIENT_CBK_H
#define APXNODE_SIMPLECLIENT_CBK_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "SimpleClient_Types.h"
#include "apx/error.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
void SimpleClient_VehicleSpeed_Cbk(VehicleSpeed_t val);
void SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(apx_port_count_t count);
void SimpleClient_VehicleSpeed_ConnectionCount_Cbk(apx_port_count_t count);
void SimpleClient_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_SIMPLECLIENT_CBK_H
