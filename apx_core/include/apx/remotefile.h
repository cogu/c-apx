/*****************************************************************************
 * \file      remotefile.h
 * \author    Conny Gustafsson
 * \date      2021-01-20
 * \brief     Remotefile layer
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef REMOTEFILE_H
#define REMOTEFILE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/remotefile_cfg.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct rmf_file_info_tag;

typedef uint8_t rmf_file_type_t;
#define RMF_FILE_TYPE_FIXED ((rmf_file_type_t)0u)
#define RMF_FILE_TYPE_DYNAMIC8 ((rmf_file_type_t)1u)
#define RMF_FILE_TYPE_DYNAMIC16 ((rmf_file_type_t)2u)
#define RMF_FILE_TYPE_DYNAMIC32 ((rmf_file_type_t)3u)
#define RMF_FILE_TYPE_DEVICE ((rmf_file_type_t)4u)
#define RMF_FILE_TYPE_STREAM ((rmf_file_type_t)5u)

typedef uint8_t rmf_digest_type_t;
#define RMF_DIGEST_TYPE_NONE ((rmf_digest_type_t)0u)
#define RMF_DIGEST_TYPE_SHA1 ((rmf_digest_type_t)1u)
#define RMF_DIGEST_TYPE_SHA256 ((rmf_digest_type_t)2u)

typedef uint8_t rmf_signature_type_t;
#define RMF_SIGNATURE_TYPE_NONE ((rmf_signature_type_t)0u)
#define RMF_SIGNATURE_TYPE_ECDSA_P256 ((rmf_signature_type_t)1u)

typedef uint8_t rmf_compression_type_t;
#define RMF_COMPRESSION_TYPE_NONE ((rmf_compression_type_t)0u)
#define RMF_COMPRESSION_TYPE_ZLIB_DEFLATE ((rmf_compression_type_t)1u)

#define RMF_SIGNATURE_SIZE_ECDSA_P256 64u
#define RMF_MAX_SIGNATURE_SIZE 64u

#define RMF_REMOTE_ADDRESS_BIT ((uint32_t)0x80000000) // This is overlayed with RMF_HIGH_ADDR_BIT
#define RMF_INVALID_ADDRESS ((uint32_t)0x7FFFFFFF) // This is outside the valid address region of 30 bits
#define RMF_ADDRESS_MASK ((uint32_t)0x3FFFFFFF) // A true remote address can be at most 30 bits long
#define RMF_ADDRESS_MASK_INTERNAL ((uint32_t)0x7FFFFFFF) // This is the address without the remote address bit
#define RMF_SHA1_SIZE 20u
#define RMF_SHA256_SIZE 32u

#define RMF_LOW_ADDR_MAX ((uint32_t)0x3FFF)
#define RMF_LOW_ADDR_MASK RMF_LOW_ADDR_MAX
#define RMF_LOW_ADDR_SIZE UINT16_SIZE
#define RMF_HIGH_ADDR_MIN ((uint32_t)0x4000)            // 16KB
#define RMF_HIGH_ADDR_MAX ((uint32_t)0x3FFFFFFFu)       // 1GB
#define RMF_HIGH_ADDR_MASK RMF_HIGH_ADDR_MAX
#define RMF_HIGH_ADDR_SIZE UINT32_SIZE

#define RMF_CMD_AREA_START_ADDRESS ((uint32_t)0x3FFFFC00)
#define RMF_CMD_AREA_END_ADDRESS ((uint32_t)0x3FFFFFFF)
#define RMF_CMD_AREA_SIZE 1024u
#define RMF_CMD_HIGH_BIT ((uint32_t)0x80000000)

#define RMF_MORE_BIT_LOW_ADDR ((uint32_t)0x4000u)
#define RMF_MORE_BIT_HIGH_ADDR ((uint32_t)0x40000000u)
#define RMF_HIGH_ADDR_BIT ((uint32_t)0x80000000) // This is overlayed with RMF_REMOTE_ADDRESS_BIT
#define RMF_U8_MORE_BIT ((uint8_t)0x40)
#define RMF_U8_HIGH_ADDR_BIT ((uint8_t)0x80)
#define RMF_MAX_FILE_NAME_SIZE 255u
#define RMF_FILE_INFO_HEADER_SIZE 48u
#define RMF_SIGNED_FILE_INFO_HEADER_SIZE 112u
#define RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE 56u
#define RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE 120u
#define RMF_COMPRESSED_FILE_NAME_MAX_LEN 967u
#define RMF_SIGNED_COMPRESSED_FILE_NAME_MAX_LEN 903u
#define RMF_EXTENDED_FILE_INFO_HEADER_SIZE 53u
#define RMF_SIGNED_EXTENDED_FILE_INFO_HEADER_SIZE 85u
#define RMF_FILE_NAME_MAX_SIZE RMF_MAX_FILE_NAME_SIZE

// RMFP 1.0 commands
#define RMF_CMD_ACK_MSG ((uint32_t)0u)
#define RMF_CMD_PUBLISH_FILE_MSG ((uint32_t)3u)
#define RMF_CMD_FILE_INFO_MSG RMF_CMD_PUBLISH_FILE_MSG
#define RMF_CMD_REVOKE_FILE_MSG ((uint32_t)4u)
#define RMF_CMD_OPEN_FILE_MSG ((uint32_t)10u)
#define RMF_CMD_CLOSE_FILE_MSG ((uint32_t)11u)

// RMFP 1.1 commands
#define RMF_CMD_NACK_MSG ((uint32_t)1u)
#define RMF_CMD_ACCEPT_HEADER ((uint32_t)20u)
#define RMF_CMD_PUBLISH_SIGNED_FILE_MSG ((uint32_t)21u)
#define RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG ((uint32_t)22u)
#define RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG ((uint32_t)23u)
#define RMF_CMD_STREAM_OPEN_MSG ((uint32_t)24u)
#define RMF_CMD_STREAM_OPEN_RSP_MSG ((uint32_t)25u)
#define RMF_CMD_STREAM_WINDOW_UPDATE_MSG ((uint32_t)26u)
#define RMF_CMD_STREAM_ABORT_MSG ((uint32_t)27u)

#define RMF_FILE_OPEN_CMD_SIZE UINT32_SIZE
#define RMF_FILE_CLOSE_CMD_SIZE UINT32_SIZE
#define RMF_FILE_REVOKE_CMD_SIZE UINT32_SIZE
#define RMF_CMD_TYPE_SIZE UINT32_SIZE
#define RMF_CMD_NACK_SIZE (RMF_CMD_TYPE_SIZE + UINT32_SIZE)
#define RMF_CMD_NACK_DATA_SIZE UINT32_SIZE
#define RMF_STREAM_OPEN_CMD_SIZE 16u
#define RMF_STREAM_OPEN_RSP_CMD_SIZE 20u
#define RMF_STREAM_WINDOW_UPDATE_CMD_SIZE 16u
#define RMF_STREAM_ABORT_CMD_SIZE 12u

typedef struct rmf_stream_open_cmd_tag
{
  uint32_t start_address;
  uint32_t max_block_size;
  uint16_t window_blocks;
  uint16_t flags;
} rmf_stream_open_cmd_t;

typedef struct rmf_stream_open_rsp_cmd_tag
{
  uint32_t start_address;
  uint32_t status;
  uint32_t block_size;
  uint16_t window_blocks;
  uint16_t flags;
} rmf_stream_open_rsp_cmd_t;

typedef struct rmf_stream_window_update_cmd_tag
{
  uint32_t start_address;
  uint64_t consumed_block_count;
} rmf_stream_window_update_cmd_t;

typedef struct rmf_stream_abort_cmd_tag
{
  uint32_t start_address;
  uint32_t status;
} rmf_stream_abort_cmd_t;

typedef struct rmf_publish_compressed_file_cmd_tag
{
  uint32_t start_address;
  uint32_t uncompressed_size;
  uint32_t compressed_size;
  rmf_file_type_t file_type;
  rmf_compression_type_t compression_type;
  rmf_digest_type_t digest_type;
  uint16_t reserved;
  uint8_t digest_data[RMF_SHA256_SIZE];
  char const *name;
} rmf_publish_compressed_file_cmd_t;

typedef struct rmf_publish_signed_compressed_file_cmd_tag
{
  uint32_t start_address;
  uint32_t uncompressed_size;
  uint32_t compressed_size;
  rmf_file_type_t file_type;
  rmf_compression_type_t compression_type;
  rmf_signature_type_t signature_type;
  uint16_t reserved;
  uint8_t digest_data[RMF_SHA256_SIZE];
  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256];
  char const *name;
} rmf_publish_signed_compressed_file_cmd_t;


#define RMF_U16_FILE_TYPE_FIXED ((uint16_t)0u)
#define RMF_U16_FILE_TYPE_DYNAMIC8 ((uint16_t)1u)
#define RMF_U16_FILE_TYPE_DYNAMIC16 ((uint16_t)2u)
#define RMF_U16_FILE_TYPE_DYNAMIC32 ((uint16_t)3u)
#define RMF_U16_FILE_TYPE_DEVICE ((uint16_t)4u)
#define RMF_U16_FILE_TYPE_STREAM ((uint16_t)5u)
#define RMF_U16_DIGEST_TYPE_NONE ((uint16_t)0u)
#define RMF_U16_DIGEST_TYPE_SHA1 ((uint16_t)1u)
#define RMF_U16_DIGEST_TYPE_SHA256 ((uint16_t)2u)
#define RMF_U16_SIGNATURE_TYPE_NONE ((uint16_t)0u)
#define RMF_U16_SIGNATURE_TYPE_ECDSA_P256 ((uint16_t)1u)
#define RMF_U16_COMPRESSION_TYPE_NONE ((uint16_t)0u)
#define RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE ((uint16_t)1u)

#define RMF_NUMHEADER_SIZE_16 UINT16_SIZE
#define RMF_NUMHEADER_SIZE_32 UINT32_SIZE
#define RMF_NUMHEADER_SIZE_DEFAULT RMF_NUMHEADER_SIZE_32

#define RMF_GREETING_MAX_LEN 127
#define RMF_GREETING_1_0_START "RMFP/1.0\n"
#define RMF_GREETING_1_1_START "RMFP/1.1\n"
#define RMF_MESSAGE_SIZE_HDR "Message-Size"

typedef uint8_t rmf_version_id_t;
// RMF protocol version id to version numbers
//  VERSION ID 1: RMFP/1.0
//  VERSION_ID 2: RMFP/1.1
#define RMF_PROTOCOL_VERSION_ID_NONE ((rmf_version_id_t)0u)
#define RMF_PROTOCOL_VERSION_ID_1_0 ((rmf_version_id_t)1u)
#define RMF_PROTOCOL_VERSION_ID_1_1 ((rmf_version_id_t)2u)

apx_size_t rmf_needed_encoding_size(uint32_t address);
apx_size_t rmf_address_encode(uint8_t *buf, apx_size_t buf_size, uint32_t address, bool more_bit);
apx_size_t rmf_address_decode(uint8_t const *begin, uint8_t const *end, uint32_t *address, bool *more_bit);
apx_size_t rmf_encode_open_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address);
apx_size_t rmf_encode_close_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address);
apx_size_t rmf_encode_revoke_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address);
apx_size_t rmf_encode_acknowledge_cmd(uint8_t *buf, apx_size_t buf_size);
apx_size_t rmf_encode_nack_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t error_code, char const *name);
apx_size_t rmf_decode_cmd_type(uint8_t const *begin, uint8_t const *end, uint32_t *cmd_type);
apx_size_t rmf_decode_nack_cmd(uint8_t const *begin, uint8_t const *end, uint32_t *error_code, char const **name);
apx_size_t rmf_encode_header_accepted(uint8_t *buf, apx_size_t buf_size, uint32_t connection_id);
apx_size_t rmf_decode_header_accepted(uint8_t const *begin, uint8_t const *end, uint32_t *connection_id);
apx_size_t rmf_encode_publish_file_cmd(uint8_t *buf, apx_size_t buf_size, struct rmf_file_info_tag const *file);
apx_size_t rmf_decode_publish_file_cmd(uint8_t const *buf, apx_size_t buf_size, struct rmf_file_info_tag *file_info);
apx_size_t rmf_encode_publish_signed_file_cmd(uint8_t *buf, apx_size_t buf_size, struct rmf_file_info_tag const *file);
apx_size_t rmf_decode_publish_signed_file_cmd(
  uint8_t const *buf, apx_size_t buf_size, struct rmf_file_info_tag *file_info);
apx_size_t rmf_encode_stream_open_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_open_cmd_t const *cmd);
apx_size_t rmf_decode_stream_open_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_open_cmd_t *cmd);
apx_size_t rmf_encode_stream_open_rsp_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_open_rsp_cmd_t const *cmd);
apx_size_t rmf_decode_stream_open_rsp_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_open_rsp_cmd_t *cmd);
apx_size_t rmf_encode_stream_window_update_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_stream_window_update_cmd_t const *cmd);
apx_size_t rmf_decode_stream_window_update_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_stream_window_update_cmd_t *cmd);
apx_size_t rmf_encode_stream_abort_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_abort_cmd_t const *cmd);
apx_size_t rmf_decode_stream_abort_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_abort_cmd_t *cmd);
apx_size_t rmf_encode_publish_compressed_file_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_publish_compressed_file_cmd_t const *cmd);
apx_size_t rmf_decode_publish_compressed_file_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_publish_compressed_file_cmd_t *cmd, apx_error_t *error_code);
apx_size_t rmf_encode_publish_signed_compressed_file_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_publish_signed_compressed_file_cmd_t const *cmd);
apx_size_t rmf_decode_publish_signed_compressed_file_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_publish_signed_compressed_file_cmd_t *cmd, apx_error_t *error_code);
bool rmf_value_to_file_type(uint16_t value, rmf_file_type_t *file_type);
bool rmf_value_to_digest_type(uint16_t value, rmf_digest_type_t *digest_type);
bool rmf_value_to_signature_type(uint16_t value, rmf_signature_type_t *signature_type);
bool rmf_value_to_compression_type(uint16_t value, rmf_compression_type_t *compression_type);

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

#ifdef __cplusplus
}
#endif

#endif // REMOTEFILE_H
