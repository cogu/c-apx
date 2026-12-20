/*****************************************************************************
 * \file      DynBytes_Types.h
 * \brief     Capacity constants for dynamic byte-array static node (DynBytes)
 *
 * Demonstrates all three APX dynamic-array length-prefix widths:
 *   - B[128*]   -> 1-byte uint8_t length prefix  (1..255)
 *   - B[4095*]  -> 2-byte uint16_t LE prefix     (256..65535; e.g. UDS ISO-TP)
 *   - B[68000*] -> 4-byte uint32_t LE prefix     (>= 65536; synthetic)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef DYNBYTES_TYPES_H
#define DYNBYTES_TYPES_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

// T"SmallBytes_t"B[128*] (1-byte length prefix)
#define SMALL_BYTES_MAX_LEN ((uint8_t)128u)

// T"UdsPayload_t"B[4095*] (2-byte LE length prefix; ISO 15765-2 / UDS payload)
#define UDS_PAYLOAD_MAX_LEN ((uint16_t)4095u)

// T"LargeBytes_t"B[68000*] (4-byte LE length prefix; synthetic)
#define LARGE_BYTES_MAX_LEN ((uint32_t)68000u)

#ifdef __cplusplus
}
#endif

#endif // DYNBYTES_TYPES_H
