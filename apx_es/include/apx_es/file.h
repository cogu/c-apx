/*****************************************************************************
 * \file      file.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap APX-ES static virtual file descriptor
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_FILE_H
#define APX_ES_FILE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/types.h"
#include "apx_es/rmf_codec.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
struct apx_es_file_tag;

/** Notification callback invoked when a virtual file is opened or closed. */
typedef apx_error_t (*apx_es_file_open_close_fn)(void *arg, struct apx_es_file_tag *file);

/** Notification callback invoked when bytes are written to a remote virtual file. */
typedef apx_error_t (*apx_es_file_write_fn)(
  void *arg, struct apx_es_file_tag *file, uint32_t offset, uint8_t const *src, uint32_t len);

/** Optional custom reader callback invoked when transmitting bytes from a local virtual file. */
typedef apx_error_t (*apx_es_file_read_fn)(
  void *arg, struct apx_es_file_tag *file, uint32_t offset, uint8_t *dest, uint32_t len);

/**
 * \brief Zero-heap static virtual file descriptor (ROM const or RAM buffer).
 */
typedef struct apx_es_file_tag
{
  uint8_t const *const_data;          /**< Optional ROM const data pointer (local read-only files). */
  uint8_t *ram_data;                  /**< Optional caller-owned RAM buffer. */
  void *cb_arg;                       /**< Opaque user context passed to file callbacks. */
  apx_es_file_open_close_fn on_open;  /**< Optional open notification callback. */
  apx_es_file_open_close_fn on_close; /**< Optional close notification callback. */
  apx_es_file_write_fn on_write;      /**< Optional incoming write notification callback (remote files). */
  apx_es_file_read_fn on_read;        /**< Optional custom read callback (local files, e.g. locked .out). */
  uint32_t data_cap;                  /**< Capacity of const_data or ram_data in bytes. */
  apx_es_rmf_file_info_t info;        /**< RMFP file metadata (name, address, size, digest, sig, compression). */
  apx_file_type_t apx_file_type;      /**< Classified APX file category (.apx, .out, .in, .cout, .cin, etc.). */
  bool is_open;                       /**< True while the file is open for data transfer. */
  bool is_remote;                     /**< True if owned by remote peer, false if local. */
  bool has_first_write;               /**< True once at least one write has been received. */
} apx_es_file_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Classifies an APX virtual file name by its extension.
 *
 * \param name Null-terminated virtual file name.
 * \return Classified apx_file_type_t (.apx, .out, .in, .cout, .cin, or APX_UNKNOWN_FILE_TYPE).
 */
apx_file_type_t apx_es_file_classify_name(char const *name);

/**
 * \brief Initializes a local read-only ROM-backed virtual file (e.g. `.apx`).
 *
 * \param self File descriptor to initialize.
 * \param name Virtual file name (must fit in APX_ES_MAX_FILE_NAME_LEN).
 * \param const_data Pointer to constant ROM payload (may be NULL only if \p size == 0).
 * \param size Wire payload size in bytes.
 * \return APX_NO_ERROR or an apx_error_t failure code.
 */
apx_error_t apx_es_file_create_local_const(
  apx_es_file_t *self, char const *name, uint8_t const *const_data, uint32_t size);

/**
 * \brief Initializes a local RAM-backed virtual file (e.g. `.out`).
 *
 * \param self File descriptor to initialize.
 * \param name Virtual file name.
 * \param ram_data Caller-owned RAM buffer (may be NULL only if \p size == 0 or custom on_read is set).
 * \param size Wire payload size in bytes.
 * \return APX_NO_ERROR or an apx_error_t failure code.
 */
apx_error_t apx_es_file_create_local_ram(apx_es_file_t *self, char const *name, uint8_t *ram_data, uint32_t size);

/**
 * \brief Initializes a remote virtual file descriptor (e.g. `.in`, `.cout`, `.cin`).
 *
 * \param self File descriptor to initialize.
 * \param name Expected remote virtual file name.
 * \param ram_data Optional caller-owned RAM buffer to receive writes (may be NULL if handled purely by on_write).
 * \param expected_size Expected file size in bytes (0 accepts any remote size up to \p data_cap).
 * \param data_cap Capacity of \p ram_data in bytes (0 if \p ram_data is NULL).
 * \return APX_NO_ERROR or an apx_error_t failure code.
 */
apx_error_t apx_es_file_create_remote(
  apx_es_file_t *self, char const *name, uint8_t *ram_data, uint32_t expected_size, uint32_t data_cap);

/**
 * \brief Attaches precomputed digest metadata (SHA-1 or SHA-256) to a local file.
 */
apx_error_t apx_es_file_set_digest(apx_es_file_t *self, rmf_digest_type_t digest_type, uint8_t const *digest_data);

/**
 * \brief Attaches precomputed ECDSA P-256 signature metadata to a local file.
 */
apx_error_t apx_es_file_set_signature(
  apx_es_file_t *self, rmf_signature_type_t signature_type, uint8_t const *signature_data);

/**
 * \brief Marks a local file as pre-compressed (zlib DEFLATE) with its uncompressed size.
 */
apx_error_t apx_es_file_set_compression(
  apx_es_file_t *self, rmf_compression_type_t compression_type, uint32_t uncompressed_size);

/**
 * \brief Registers lifecycle and data callbacks on a virtual file.
 */
void apx_es_file_set_handlers(apx_es_file_t *self, void *cb_arg, apx_es_file_open_close_fn on_open,
  apx_es_file_open_close_fn on_close, apx_es_file_write_fn on_write, apx_es_file_read_fn on_read);

/**
 * \brief Reads a byte slice from a local file (via on_read callback, const_data, or ram_data).
 */
apx_error_t apx_es_file_read(apx_es_file_t *self, uint32_t offset, uint8_t *dest, uint32_t len);

/**
 * \brief Returns the file's 30-bit start address without RMF_REMOTE_ADDRESS_BIT.
 */
uint32_t apx_es_file_get_address_without_flags(apx_es_file_t const *self);

/**
 * \brief Returns the file's exclusive end address (start + size) without flags.
 */
uint32_t apx_es_file_get_end_address_without_flags(apx_es_file_t const *self);

/**
 * \brief Returns true if \p address lies within this file's address range [start, start + size).
 */
bool apx_es_file_address_in_range(apx_es_file_t const *self, uint32_t address);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_FILE_H
