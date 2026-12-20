/*****************************************************************************
 * \file      ApxNode_DynBytes_Cbk.h
 * \brief     Application callback prototypes for static node DynBytes
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_DYNBYTES_CBK_H
#define APXNODE_DYNBYTES_CBK_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "DynBytes_Types.h"
#include "apx/error.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
void DynBytes_SmallRqst_Cbk(uint8_t const *data, uint8_t length);
void DynBytes_UdsRqst_Cbk(uint8_t const *data, uint16_t length);
void DynBytes_LargeRqst_Cbk(uint8_t const *data, uint32_t length);

void DynBytes_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count);
void DynBytes_RequirePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count);
void DynBytes_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_DYNBYTES_CBK_H
