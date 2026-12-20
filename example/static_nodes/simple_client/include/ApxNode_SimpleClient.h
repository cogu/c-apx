/*****************************************************************************
 * \file      ApxNode_SimpleClient.h
 * \brief     Hand-written reference static APX node API for SimpleClient
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_SIMPLECLIENT_H
#define APXNODE_SIMPLECLIENT_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "SimpleClient_Types.h"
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

#define APX_SIMPLECLIENT_PROVIDE_PORT_ISVEHICLEMOVING ((apx_port_id_t)0u)
#define APX_SIMPLECLIENT_REQUIRE_PORT_VEHICLESPEED ((apx_port_id_t)0u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_SimpleClient(struct apx_client_tag *client);
void ApxNode_Detach_SimpleClient(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_SimpleClient(void);
bool ApxNode_IsConnected_SimpleClient(void);

bool ApxNode_IsConnected_SimpleClient_IsVehicleMoving(void);
apx_port_count_t ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving(void);

bool ApxNode_IsConnected_SimpleClient_VehicleSpeed(void);
apx_port_count_t ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed(void);

apx_error_t ApxNode_Write_SimpleClient_IsVehicleMoving(IsVehicleMoving_t val);
apx_error_t ApxNode_Read_SimpleClient_VehicleSpeed(VehicleSpeed_t *val);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_SIMPLECLIENT_H
