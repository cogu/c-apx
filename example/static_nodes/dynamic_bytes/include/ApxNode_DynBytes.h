/*****************************************************************************
 * \file      ApxNode_DynBytes.h
 * \brief     Hand-written static APX node API for DynBytes
 *
 * Demonstrates dynamic byte arrays across 1-byte (B[128*]), 2-byte (B[4095*]),
 * and 4-byte (B[68000*]) length prefixes, plus a 32-bit ROM partition offset
 * table (total port data > 64 KiB) and zero-copy require-port callbacks.
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_DYNBYTES_H
#define APXNODE_DYNBYTES_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "DynBytes_Types.h"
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

#define APX_DYNBYTES_PROVIDE_PORT_SMALLRSP ((apx_port_id_t)0u)
#define APX_DYNBYTES_PROVIDE_PORT_UDSRSP ((apx_port_id_t)1u)
#define APX_DYNBYTES_PROVIDE_PORT_LARGERSP ((apx_port_id_t)2u)

#define APX_DYNBYTES_REQUIRE_PORT_SMALLRQST ((apx_port_id_t)0u)
#define APX_DYNBYTES_REQUIRE_PORT_UDSRQST ((apx_port_id_t)1u)
#define APX_DYNBYTES_REQUIRE_PORT_LARGERQST ((apx_port_id_t)2u)

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_DynBytes(struct apx_client_tag *client);
void ApxNode_Detach_DynBytes(void);
struct apx_node_instance_tag *ApxNode_GetNodeInstance_DynBytes(void);
bool ApxNode_IsConnected_DynBytes(void);

// Per-port connection count queries (.cout / .cin)
apx_port_count_t ApxNode_GetProvidePortConnectionCount_DynBytes(apx_port_id_t port_id);
apx_port_count_t ApxNode_GetRequirePortConnectionCount_DynBytes(apx_port_id_t port_id);

// Provide-port Write functions (length type matches wire length-prefix width)
apx_error_t ApxNode_Write_DynBytes_SmallRsp(uint8_t const *data, uint8_t length);
apx_error_t ApxNode_Write_DynBytes_UdsRsp(uint8_t const *data, uint16_t length);
apx_error_t ApxNode_Write_DynBytes_LargeRsp(uint8_t const *data, uint32_t length);

// Require-port Read functions (atomic snapshot into caller-provided buffer)
apx_error_t ApxNode_Read_DynBytes_SmallRqst(uint8_t *dest, uint8_t dest_capacity, uint8_t *length);
apx_error_t ApxNode_Read_DynBytes_UdsRqst(uint8_t *dest, uint16_t dest_capacity, uint16_t *length);
apx_error_t ApxNode_Read_DynBytes_LargeRqst(uint8_t *dest, uint32_t dest_capacity, uint32_t *length);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_DYNBYTES_H
