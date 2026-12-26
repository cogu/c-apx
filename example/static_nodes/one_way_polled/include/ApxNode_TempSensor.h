/*****************************************************************************
 * \file      ApxNode_TempSensor.h
 * \brief     Provide-only, purely polled (handlers == NULL) static APX node API
 *
 * Demonstrates a minimal single-direction provider static node with:
 *   - num_provide_ports == 1, num_require_ports == 0, require_data_size == 0
 *   - handlers == NULL (no callback header or dispatch table)
 *   - NULL provide_init_data (zero-filled initial port buffer)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_TEMPSENSOR_H
#define APXNODE_TEMPSENSOR_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/types.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
struct apx_client_tag;
struct apx_node_instance_tag;

// T"Temperature_t"s(-400,1250) (tenths of degree Celsius: -40.0 .. +125.0 C)
typedef int16_t TempSensor_Temperature_t;
#define TempSensor_Temperature_t_LOWER_LIMIT ((TempSensor_Temperature_t) - 400)
#define TempSensor_Temperature_t_UPPER_LIMIT ((TempSensor_Temperature_t)1250)

#define APX_TEMPSENSOR_PROVIDE_PORT_TEMPERATURE ((apx_port_id_t)0u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_TempSensor(struct apx_client_tag *client);
void ApxNode_Detach_TempSensor(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_TempSensor(void);
bool ApxNode_IsConnected_TempSensor(void);

bool ApxNode_IsConnected_TempSensor_Temperature(void);
apx_port_count_t ApxNode_GetConnectionCount_TempSensor_Temperature(void);

apx_error_t ApxNode_Write_TempSensor_Temperature(TempSensor_Temperature_t val);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_TEMPSENSOR_H
