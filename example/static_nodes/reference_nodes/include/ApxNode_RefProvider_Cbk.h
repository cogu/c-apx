/*****************************************************************************
 * \file      ApxNode_RefProvider_Cbk.h
 * \brief     Application callback prototypes for static node RefProvider
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APXNODE_REFPROVIDER_CBK_H
#define APXNODE_REFPROVIDER_CBK_H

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
void RefProvider_ConsumerAck_Cbk(ConsumerAck_t val);
void RefProvider_ProvidePortConnectionCount_Cbk(apx_port_id_t port_id, apx_port_count_t count);
void RefProvider_ConsumerAck_ConnectionCount_Cbk(apx_port_count_t count);
void RefProvider_OnReadError_Cbk(apx_port_id_t port_id, apx_error_t error);

#ifdef __cplusplus
}
#endif

#endif // APXNODE_REFPROVIDER_CBK_H
