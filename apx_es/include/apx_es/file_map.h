/*****************************************************************************
 * \file      file_map.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap fixed-capacity sorted virtual file map
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_FILE_MAP_H
#define APX_ES_FILE_MAP_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx_es/cfg.h"
#include "apx_es/file.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Fixed-capacity sorted map of apx_es_file_t pointers with locality cache.
 *
 * Stores non-owning pointers to caller-owned apx_es_file_t descriptors sorted
 * ascending by start address. Automatically assigns addresses in APX/1.3
 * address regions when a file's address is RMF_INVALID_ADDRESS.
 */
typedef struct apx_es_file_map_tag
{
  apx_es_file_t *files[APX_ES_MAX_FILES]; /**< Sorted array of file pointers. */
  uint16_t count;                         /**< Current number of files in map. */
  int32_t last_index;                     /**< Cached index of most recent lookup (-1 if none). */
  bool is_remote;                         /**< True if this map holds remote files. */
} apx_es_file_map_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes an empty file map.
 *
 * \param self File map instance.
 * \param is_remote True for remote files, false for local files.
 */
void apx_es_file_map_create(apx_es_file_map_t *self, bool is_remote);

/**
 * \brief Removes all entries from the file map without modifying file storage.
 *
 * \param self File map instance.
 */
void apx_es_file_map_clear(apx_es_file_map_t *self);

/**
 * \brief Inserts a file into the sorted map.
 *
 * If \p file->info.address is RMF_INVALID_ADDRESS, assigns the next aligned
 * address in the APX/1.3 region matching \p file->apx_file_type. Rejects
 * duplicate names, overlapping ranges, addresses >= RMF_CMD_AREA_START_ADDRESS,
 * or full maps.
 *
 * \param self File map instance.
 * \param file Caller-owned file descriptor to insert.
 * \return APX_NO_ERROR or an apx_error_t failure code.
 */
apx_error_t apx_es_file_map_insert(apx_es_file_map_t *self, apx_es_file_t *file);

/**
 * \brief Removes a specific file pointer from the map.
 *
 * \param self File map instance.
 * \param file File pointer to remove.
 * \return APX_NO_ERROR, APX_NOT_FOUND_ERROR, or APX_INVALID_ARGUMENT_ERROR.
 */
apx_error_t apx_es_file_map_remove(apx_es_file_map_t *self, apx_es_file_t *file);

/**
 * \brief Finds the file covering \p address (uses last_index cache).
 *
 * \param self File map instance.
 * \param address 30-bit address (RMF_REMOTE_ADDRESS_BIT ignored).
 * \return Matching file pointer, or NULL if not found.
 */
apx_es_file_t *apx_es_file_map_find_by_address(apx_es_file_map_t *self, uint32_t address);

/**
 * \brief Finds the file with exact matching \p name (uses last_index cache).
 *
 * \param self File map instance.
 * \param name Null-terminated virtual file name.
 * \return Matching file pointer, or NULL if not found.
 */
apx_es_file_t *apx_es_file_map_find_by_name(apx_es_file_map_t *self, char const *name);

/**
 * \brief Returns the file pointer at \p index in address-sorted order.
 *
 * \param self File map instance.
 * \param index Zero-based index (< apx_es_file_map_length(self)).
 * \return File pointer, or NULL if out of range.
 */
apx_es_file_t *apx_es_file_map_get(apx_es_file_map_t const *self, uint16_t index);

/**
 * \brief Returns the number of files currently stored in the map.
 */
uint16_t apx_es_file_map_length(apx_es_file_map_t const *self);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_FILE_MAP_H
