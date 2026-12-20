/*****************************************************************************
 * \file      SimpleClient_Types.h
 * \brief     Pure C99 signal type definitions for static node SimpleClient
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef SIMPLECLIENT_TYPES_H
#define SIMPLECLIENT_TYPES_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
typedef bool IsVehicleMoving_t;

typedef uint16_t VehicleSpeed_t;
#define VehicleSpeed_t_LOWER_LIMIT ((VehicleSpeed_t)0u)
#define VehicleSpeed_t_UPPER_LIMIT ((VehicleSpeed_t)65535u)

#ifdef __cplusplus
}
#endif

#endif // SIMPLECLIENT_TYPES_H
