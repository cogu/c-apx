/*****************************************************************************
 * \file      ApxNode_TempDisplay.h
 * \brief     Require-only, purely polled (handlers == NULL) static APX node API
 *
 * Demonstrates a minimal single-direction consumer static node with:
 *   - num_provide_ports == 0, provide_data_size == 0, num_require_ports == 1
 *   - handlers == NULL and require_port_offsets_u16/u32 == NULL (no callbacks)
 *   - NULL require_init_data (zero-filled initial port buffer)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_TEMPDISPLAY_H
#define APXNODE_TEMPDISPLAY_H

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
typedef int16_t TempDisplay_Temperature_t;
#define TempDisplay_Temperature_t_LOWER_LIMIT ((TempDisplay_Temperature_t) - 400)
#define TempDisplay_Temperature_t_UPPER_LIMIT ((TempDisplay_Temperature_t)1250)

#define APX_TEMPDISPLAY_REQUIRE_PORT_TEMPERATURE ((apx_port_id_t)0u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_TempDisplay(struct apx_client_tag *client);
void ApxNode_Detach_TempDisplay(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_TempDisplay(void);
bool ApxNode_IsConnected_TempDisplay(void);

bool ApxNode_IsConnected_TempDisplay_Temperature(void);
apx_port_count_t ApxNode_GetConnectionCount_TempDisplay_Temperature(void);

apx_error_t ApxNode_Read_TempDisplay_Temperature(TempDisplay_Temperature_t *val);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_TEMPDISPLAY_H
