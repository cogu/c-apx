/*****************************************************************************
 * \file      rmf_codec.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap RMFP 1.0/1.1 address and command wire codec
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_RMF_CODEC_H
#define APX_ES_RMF_CODEC_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/remotefile.h"
#include "apx/types.h"
#include "apx_es/cfg.h"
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
 * \brief Zero-heap virtual file metadata matching RMFP 1.0/1.1 publish commands.
 *
 * Represents plain, signed, compressed, or signed+compressed virtual files
 * without heap allocation.
 */
typedef struct apx_es_rmf_file_info_tag
{
  uint32_t address;                                  /**< Start address (with or without RMF_REMOTE_ADDRESS_BIT). */
  uint32_t size;                                     /**< Transferred wire size (compressed size if compressed). */
  uint32_t uncompressed_size;                        /**< Uncompressed size (0 if not compressed). */
  rmf_file_type_t rmf_file_type;                     /**< RemoteFile storage type (e.g. RMF_FILE_TYPE_FIXED). */
  rmf_digest_type_t digest_type;                     /**< Digest algorithm (NONE, SHA1, or SHA256). */
  rmf_signature_type_t signature_type;               /**< Signature algorithm (NONE or ECDSA_P256). */
  rmf_compression_type_t compression_type;           /**< Compression algorithm (NONE or ZLIB_DEFLATE). */
  uint8_t digest_data[RMF_SHA256_SIZE];              /**< Digest bytes (zero-padded to 32 bytes). */
  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256]; /**< ECDSA P-256 signature bytes (r||s). */
  char name[APX_ES_MAX_FILE_NAME_LEN + 1u];          /**< Null-terminated virtual file name. */
} apx_es_rmf_file_info_t;

/**
 * \brief Decoded RMFP 1.1 NACK command payload.
 */
typedef struct apx_es_rmf_nack_tag
{
  uint32_t error_code;                      /**< Error code reported by peer. */
  char name[APX_ES_MAX_FILE_NAME_LEN + 1u]; /**< Optional null-terminated file or node name (empty if omitted). */
} apx_es_rmf_nack_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes an apx_es_rmf_file_info_t struct to safe defaults.
 *
 * \param info File info struct to initialize.
 */
void apx_es_rmf_file_info_init(apx_es_rmf_file_info_t *info);

/**
 * \brief Returns the RMFP address header size in bytes (2 or 4) for \p address.
 *
 * \param address 30-bit RemoteFile address (RMF_REMOTE_ADDRESS_BIT stripped internally).
 * \return UINT16_SIZE (2) for addresses < 0x4000, UINT32_SIZE (4) otherwise.
 */
apx_size_t apx_es_rmf_address_encoded_size(uint32_t address);

/**
 * \brief Encodes a 16-bit or 32-bit RMFP address header with optional more_bit.
 *
 * \param buf Destination buffer.
 * \param buf_size Capacity of \p buf in bytes.
 * \param address 30-bit RemoteFile address (must be <= RMF_HIGH_ADDR_MAX).
 * \param more_bit True if more fragments follow.
 * \return Number of bytes written (2 or 4), or 0 on error.
 */
apx_size_t apx_es_rmf_address_encode(uint8_t *buf, apx_size_t buf_size, uint32_t address, bool more_bit);

/**
 * \brief Decodes a 16-bit or 32-bit RMFP address header.
 *
 * \param begin Start of encoded frame.
 * \param end One past the end of encoded frame.
 * \param address Output 30-bit RemoteFile address.
 * \param more_bit Output fragmentation continuation flag.
 * \return Number of bytes consumed (2 or 4), or 0 on error.
 */
apx_size_t apx_es_rmf_address_decode(uint8_t const *begin, uint8_t const *end, uint32_t *address, bool *more_bit);

/**
 * \brief Decodes the leading 32-bit little-endian RMFP command type.
 *
 * \param begin Start of command payload (after RMFP address header).
 * \param end One past the end of command payload.
 * \param cmd_type Output command identifier.
 * \return RMF_CMD_TYPE_SIZE (4) on success, or 0 on error.
 */
apx_size_t apx_es_rmf_decode_cmd_type(uint8_t const *begin, uint8_t const *end, uint32_t *cmd_type);

/**
 * \brief Encodes an RMFP ACK command (4 bytes).
 */
apx_size_t apx_es_rmf_encode_ack(uint8_t *buf, apx_size_t buf_size);

/**
 * \brief Encodes an RMFP 1.1 NACK command.
 */
apx_size_t apx_es_rmf_encode_nack(uint8_t *buf, apx_size_t buf_size, uint32_t error_code, char const *name);

/**
 * \brief Decodes an RMFP 1.1 NACK command into \p nack.
 */
apx_size_t apx_es_rmf_decode_nack(uint8_t const *begin, uint8_t const *end, apx_es_rmf_nack_t *nack);

/**
 * \brief Encodes an RMFP OPEN_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_encode_open_file(uint8_t *buf, apx_size_t buf_size, uint32_t address);

/**
 * \brief Decodes an RMFP OPEN_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_decode_open_file(uint8_t const *begin, uint8_t const *end, uint32_t *address);

/**
 * \brief Encodes an RMFP CLOSE_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_encode_close_file(uint8_t *buf, apx_size_t buf_size, uint32_t address);

/**
 * \brief Decodes an RMFP CLOSE_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_decode_close_file(uint8_t const *begin, uint8_t const *end, uint32_t *address);

/**
 * \brief Encodes an RMFP REVOKE_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_encode_revoke_file(uint8_t *buf, apx_size_t buf_size, uint32_t address);

/**
 * \brief Decodes an RMFP REVOKE_FILE command (8 bytes).
 */
apx_size_t apx_es_rmf_decode_revoke_file(uint8_t const *begin, uint8_t const *end, uint32_t *address);

/**
 * \brief Encodes an RMFP 1.1 ACCEPT_HEADER command (8 bytes).
 */
apx_size_t apx_es_rmf_encode_header_accepted(uint8_t *buf, apx_size_t buf_size, uint32_t connection_id);

/**
 * \brief Decodes an RMFP 1.1 ACCEPT_HEADER command (8 bytes).
 */
apx_size_t apx_es_rmf_decode_header_accepted(uint8_t const *begin, uint8_t const *end, uint32_t *connection_id);

/**
 * \brief Encodes a PUBLISH_FILE, PUBLISH_SIGNED_FILE, PUBLISH_COMPRESSED_FILE,
 *        or PUBLISH_SIGNED_COMPRESSED_FILE command based on \p info fields.
 *
 * Selection rules:
 * - compressed + signed   -> RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG (23)
 * - compressed + unsigned -> RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG (22)
 * - plain + signed        -> RMF_CMD_PUBLISH_SIGNED_FILE_MSG (21)
 * - plain + unsigned      -> RMF_CMD_PUBLISH_FILE_MSG (3)
 *
 * \param buf Destination buffer.
 * \param buf_size Capacity of \p buf in bytes.
 * \param info File metadata to encode.
 * \return Number of encoded bytes, or 0 on error.
 */
apx_size_t apx_es_rmf_encode_publish_file(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info);

/**
 * \brief Decodes any of the 4 RMFP 1.0/1.1 publish file commands into \p info.
 *
 * \param begin Start of command payload.
 * \param end One past the end of command payload.
 * \param info Output file info struct.
 * \param error_code Optional output error code (may be NULL).
 * \return Number of bytes consumed, or 0 on error.
 */
apx_size_t apx_es_rmf_decode_publish_file(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_RMF_CODEC_H
