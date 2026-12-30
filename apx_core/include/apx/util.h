/*****************************************************************************
 * \file      util.h
 * \author    Conny Gustafsson
 * \date      2020-02-17
 * \brief     Various APX-related utility functions
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_UTIL_H
#define APX_UTIL_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_error.h"
#include "adt_str.h"
#include "apx/error.h"
#include "apx/types.h"
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C"
{
#endif
//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
void apx_fprint_hex_bytes(FILE *file, int32_t max_columns, const uint8_t *data_buf, apx_size_t data_size);
#define apx_print_hex_bytes(c, b, s) apx_fprint_hex_bytes(stdout, c, b, s)

apx_error_t convert_from_adt_to_apx_error(adt_error_t error_code);
apx_log_level_t apx_log_level_from_string(const char *str);
const char *apx_log_level_to_string(apx_log_level_t level);

uint64_t apx_get_monotonic_time_ns(void);
uint64_t apx_get_unix_time_ns(void);
uint64_t apx_get_timestamp_ns(void);

#ifdef __cplusplus
}
#endif

#endif // APX_UTIL_H
