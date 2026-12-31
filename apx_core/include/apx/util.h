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
/**
 * Prints a byte buffer as space-separated hexadecimal bytes to file, wrapping at max_columns bytes per line.
 *
 * \param file Output stream (e.g. stdout or stderr).
 * \param max_columns Maximum bytes printed per line before inserting a newline.
 * \param data_buf Source byte buffer.
 * \param data_size Length of data_buf in bytes.
 */
void apx_fprint_hex_bytes(FILE *file, int32_t max_columns, const uint8_t *data_buf, apx_size_t data_size);

/** Convenience macro printing a hex dump of buffer b (size s) to stdout with c bytes per line. */
#define apx_print_hex_bytes(c, b, s) apx_fprint_hex_bytes(stdout, c, b, s)

/**
 * Maps an adt_error_t status code to the corresponding apx_error_t code.
 *
 * \param error_code ADT error code.
 * \return Equivalent APX error code.
 */
apx_error_t convert_from_adt_to_apx_error(adt_error_t error_code);

/**
 * Parses a case-insensitive log level name ("critical", "error", "warning", "info", "debug").
 *
 * \param str Null-terminated log level name.
 * \return Parsed apx_log_level_t, or APX_LOG_LEVEL_INVALID if unrecognized.
 */
apx_log_level_t apx_log_level_from_string(const char *str);

/**
 * Converts an apx_log_level_t value to its canonical lowercase name string.
 *
 * \param level Log severity level.
 * \return Static null-terminated string name (or "unknown" if invalid).
 */
const char *apx_log_level_to_string(apx_log_level_t level);

/**
 * Returns the current monotonic clock timestamp in nanoseconds (immune to wall-clock adjustments).
 *
 * \return Monotonic timestamp in nanoseconds.
 */
uint64_t apx_get_monotonic_time_ns(void);

/**
 * Returns the current wall-clock UNIX epoch timestamp in nanoseconds.
 *
 * \return UNIX epoch timestamp in nanoseconds.
 */
uint64_t apx_get_unix_time_ns(void);

/**
 * Returns a high-resolution monotonic timestamp in nanoseconds (alias of apx_get_monotonic_time_ns()).
 *
 * \return Timestamp in nanoseconds.
 */
uint64_t apx_get_timestamp_ns(void);

#ifdef __cplusplus
}
#endif

#endif // APX_UTIL_H
