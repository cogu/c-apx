/*****************************************************************************
 * \file      remotefile.c
 * \author    Conny Gustafsson
 * \date      2021-01-20
 * \brief     Remotefile layer
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/remotefile.h"
#include "apx/file_info.h"
#include "bstr.h"
#include "pack.h"
#include <assert.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void set_decode_error(apx_error_t *error_code, apx_error_t value);
static uint8_t const *decode_file_info_name(uint8_t const *name_start, uint8_t const *end, rmf_file_info_t *file_info);
static apx_size_t validate_compressed_cmd_header_and_name(uint8_t const *begin, uint8_t const *end,
  uint32_t expected_cmd_type, apx_size_t header_size, apx_size_t max_name_len, char const **name_out,
  apx_error_t *error_code);
static bool validate_compressed_cmd_common_fields(uint32_t start_address, uint32_t uncompressed_size,
  uint32_t compressed_size, uint16_t file_type_raw, uint16_t compression_type_raw, uint16_t reserved,
  rmf_file_type_t *file_type, rmf_compression_type_t *compression_type, apx_error_t *error_code);


//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_size_t rmf_needed_encoding_size(uint32_t address)
{
  return (address < RMF_HIGH_ADDR_MIN) ? UINT16_SIZE : UINT32_SIZE;
}

apx_size_t rmf_address_encode(uint8_t *buf, apx_size_t buf_size, uint32_t address, bool more_bit)
{
  if ((buf == NULL) || (buf_size == 0) || (address > RMF_HIGH_ADDR_MAX))
  {
    return 0; // Invalid argument
  }
  apx_size_t encoding_size = rmf_needed_encoding_size(address);
  if (encoding_size <= buf_size)
  {
    if (encoding_size == UINT16_SIZE)
    {
      uint16_t value = more_bit ? RMF_MORE_BIT_LOW_ADDR : 0u;
      value |= (uint16_t)address;
      packBE(buf, (uint32_t)value, (uint8_t)UINT16_SIZE);
    }
    else
    {
      assert(encoding_size == UINT32_SIZE);
      uint32_t value = more_bit ? (RMF_HIGH_ADDR_BIT | RMF_MORE_BIT_HIGH_ADDR) : RMF_HIGH_ADDR_BIT;
      value |= address;
      packBE(buf, value, (uint8_t)UINT32_SIZE);
    }
  }
  else
  {
    return 0u; // Not enough bytes in buffer
  }
  return encoding_size;
}

apx_size_t rmf_address_decode(uint8_t const *begin, uint8_t const *end, uint32_t *address, bool *more_bit)
{
  apx_size_t retval = 0u;
  if ((begin == NULL) || (end == NULL) || (address == NULL) || (more_bit == NULL) || (begin >= end))
  {
    return 0u; // Invalid argument
  }
  uint8_t const first_byte = *begin;
  *more_bit = (first_byte & RMF_U8_MORE_BIT) ? true : false;
  if (first_byte & RMF_U8_HIGH_ADDR_BIT)
  {
    if (begin + UINT32_SIZE <= end)
    {
      uint32_t value = unpackBE(begin, (uint8_t)UINT32_SIZE);
      *address = value & RMF_HIGH_ADDR_MASK;
      retval = UINT32_SIZE;
    }
  }
  else
  {
    if (begin + UINT16_SIZE <= end)
    {
      uint32_t value = unpackBE(begin, UINT16_SIZE);
      *address = (value & RMF_LOW_ADDR_MASK);
      retval = UINT16_SIZE;
    }
  }
  return retval;
}

apx_size_t rmf_encode_open_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + RMF_FILE_OPEN_CMD_SIZE;
  if ((buf == NULL) || (address > RMF_HIGH_ADDR_MAX) || (required_size > buf_size))
  {
    return 0;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_OPEN_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, address, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t rmf_encode_close_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + RMF_FILE_CLOSE_CMD_SIZE;
  if ((buf == NULL) || (address > RMF_HIGH_ADDR_MAX) || (required_size > buf_size))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_CLOSE_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, address, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t rmf_encode_revoke_file_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + RMF_FILE_REVOKE_CMD_SIZE;
  if ((buf == NULL) || (address > RMF_HIGH_ADDR_MAX) || (required_size > buf_size))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_REVOKE_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, address, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t rmf_encode_acknowledge_cmd(uint8_t *buf, apx_size_t buf_size)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE;
  if (required_size > buf_size)
  {
    return 0u;
  }
  packLE(buf, RMF_CMD_ACK_MSG, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t rmf_encode_nack_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t error_code, char const *name)
{
  apx_size_t const name_size = (name != NULL) ? (apx_size_t)strlen(name) : 0u;
  apx_size_t const required_size = RMF_CMD_NACK_SIZE + name_size + 1u;
  if ((buf == NULL) || (required_size > buf_size))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_NACK_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, error_code, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  if (name_size > 0u)
  {
    memcpy(p, name, name_size);
    p += name_size;
  }
  *p = 0u;
  return required_size;
}

apx_size_t rmf_encode_header_accepted(uint8_t *buf, apx_size_t buf_size, uint32_t connection_id)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + UINT32_SIZE;
  if (required_size > buf_size)
  {
    return 0;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_ACCEPT_HEADER, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, connection_id, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t rmf_decode_cmd_type(uint8_t const *begin, uint8_t const *end, uint32_t *cmd_type)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end) || (cmd_type == NULL))
  {
    return 0u;
  }
  if (begin + RMF_CMD_TYPE_SIZE <= end)
  {
    *cmd_type = unpackLE(begin, UINT32_SIZE);
    return RMF_CMD_TYPE_SIZE;
  }
  return 0u;
}

apx_size_t rmf_decode_nack_cmd(uint8_t const *begin, uint8_t const *end, uint32_t *error_code, char const **name)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end) || (error_code == NULL))
  {
    return 0u;
  }
  if (begin + RMF_CMD_NACK_SIZE <= end)
  {
    uint32_t const cmd_type = unpackLE(begin, UINT32_SIZE);
    if (cmd_type == RMF_CMD_NACK_MSG)
    {
      *error_code = unpackLE(begin + RMF_CMD_TYPE_SIZE, UINT32_SIZE);
      uint8_t const *next = begin + RMF_CMD_NACK_SIZE;
      if (next < end)
      {
        uint8_t const *result = bstr_find_byte(next, end, 0);
        if ((result >= next) && (result < end))
        {
          if (name != NULL)
          {
            *name = (result > next) ? (char const *)next : NULL;
          }
          return (apx_size_t)((result + 1u) - begin);
        }
      }
      if (name != NULL)
      {
        *name = NULL;
      }
      return RMF_CMD_NACK_SIZE;
    }
  }
  if (begin + UINT32_SIZE <= end)
  {
    *error_code = unpackLE(begin, UINT32_SIZE);
    if (name != NULL)
    {
      *name = NULL;
    }
    return UINT32_SIZE;
  }
  return 0u;
}

apx_size_t rmf_decode_header_accepted(uint8_t const *begin, uint8_t const *end, uint32_t *connection_id)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end) || (connection_id == NULL))
  {
    return 0u;
  }
  if (begin + RMF_CMD_TYPE_SIZE <= end)
  {
    *connection_id = unpackLE(begin, UINT32_SIZE);
    return UINT32_SIZE;
  }
  return 0u;
}

apx_size_t rmf_encode_publish_file_cmd(uint8_t *buf, apx_size_t buf_size, rmf_file_info_t const *file)
{
  if ((buf != NULL) && (file != NULL))
  {
    const char *name = rmf_file_info_name(file);
    apx_size_t const name_size = (apx_size_t)strlen(name);
    apx_size_t const required_size = RMF_FILE_INFO_HEADER_SIZE + name_size + 1u; // Add 1 for null-terminator
    uint8_t *p = buf;
    uint8_t const *digest_data = rmf_file_info_digest_data(file);
    if (required_size > buf_size)
    {
      return 0u;
    }
    if (digest_data == NULL)
    {
      return 0;
    }
    packLE(p, RMF_CMD_PUBLISH_FILE_MSG, (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, rmf_file_info_address_without_flags(file), (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, rmf_file_info_size(file), (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, (uint32_t)rmf_file_info_rmf_file_type(file), (uint8_t)UINT16_SIZE);
    p += UINT16_SIZE;
    packLE(p, (uint32_t)rmf_file_info_digest_type(file), (uint8_t)UINT16_SIZE);
    p += UINT16_SIZE;
    switch (rmf_file_info_digest_type(file))
    {
    case RMF_DIGEST_TYPE_NONE:
      memset(p, 0, RMF_SHA256_SIZE);
      break;
    case RMF_DIGEST_TYPE_SHA1:
      memcpy(p, digest_data, RMF_SHA1_SIZE);
      memset(p + RMF_SHA1_SIZE, 0, RMF_SHA256_SIZE - RMF_SHA1_SIZE);
      break;
    case RMF_DIGEST_TYPE_SHA256:
      memcpy(p, digest_data, RMF_SHA256_SIZE);
      break;
    }
    p += RMF_SHA256_SIZE;
    assert((p + name_size + 1) == buf + required_size);
    memcpy(p, name, name_size);
    p += name_size;
    *p = 0u;
    return required_size;
  }
  return 0u;
}

/**
 * Returns number of bytes consumed from buffer
 */
apx_size_t rmf_decode_publish_file_cmd(uint8_t const *buf, apx_size_t buf_size, rmf_file_info_t *file_info)
{
  if ((buf != NULL) && (file_info != NULL))
  {
    uint8_t const *next = buf;
    uint8_t const *end = buf + buf_size;
    if ((next + RMF_FILE_INFO_HEADER_SIZE) < end)
    {
      uint32_t const cmd_type = unpackLE(next, UINT32_SIZE);
      next += UINT32_SIZE;
      uint16_t value1;
      uint16_t value2;
      if (cmd_type != RMF_CMD_PUBLISH_FILE_MSG)
      {
            // Invalid command type
        return 0u;
      }
      file_info->address = unpackLE(next, (uint8_t)UINT32_SIZE);
      next += UINT32_SIZE;
      file_info->size = unpackLE(next, (uint8_t)UINT32_SIZE);
      next += UINT32_SIZE;
      value1 = (uint16_t)unpackLE(next, (uint8_t)UINT16_SIZE);
      next += sizeof(uint16_t);
      value2 = (uint16_t)unpackLE(next, (uint8_t)UINT16_SIZE);
      next += sizeof(uint16_t);
      memcpy(&file_info->digest_data[0], next, RMF_SHA256_SIZE);
      next += RMF_SHA256_SIZE;
      if (!rmf_value_to_file_type(value1, &file_info->rmf_file_type))
      {
        return 0u;
      }
      if (!rmf_value_to_digest_type(value2, &file_info->digest_type))
      {
        return 0u;
      }
      uint8_t const *result = decode_file_info_name(next, end, file_info);
      if (result == NULL)
      {
        return 0u;
      }
      return (apx_size_t)(result - buf);
    }
  }
  return 0u;
}

bool rmf_value_to_file_type(uint16_t value, rmf_file_type_t *file_type)
{
  if (file_type != NULL)
  {
    switch (value)
    {
    case RMF_U16_FILE_TYPE_FIXED:
      *file_type = RMF_FILE_TYPE_FIXED;
      break;
    case RMF_U16_FILE_TYPE_DYNAMIC8:
      *file_type = RMF_FILE_TYPE_DYNAMIC8;
      break;
    case RMF_U16_FILE_TYPE_DYNAMIC16:
      *file_type = RMF_FILE_TYPE_DYNAMIC16;
      break;
    case RMF_U16_FILE_TYPE_DYNAMIC32:
      *file_type = RMF_FILE_TYPE_DYNAMIC32;
      break;
    case RMF_U16_FILE_TYPE_DEVICE:
      *file_type = RMF_FILE_TYPE_DEVICE;
      break;
    case RMF_U16_FILE_TYPE_STREAM:
      *file_type = RMF_FILE_TYPE_STREAM;
      break;
    default:
      return false;
    }
    return true;
  }
  return false;
}

bool rmf_value_to_digest_type(uint16_t value, rmf_digest_type_t *digest_type)
{
  if (digest_type != NULL)
  {
    switch (value)
    {
    case RMF_U16_DIGEST_TYPE_NONE:
      *digest_type = RMF_DIGEST_TYPE_NONE;
      break;
    case RMF_U16_DIGEST_TYPE_SHA1:
      *digest_type = RMF_DIGEST_TYPE_SHA1;
      break;
    case RMF_U16_DIGEST_TYPE_SHA256:
      *digest_type = RMF_DIGEST_TYPE_SHA256;
      break;
    default:
      return false;
    }
    return true;
  }
  return false;
}

apx_size_t rmf_encode_publish_signed_file_cmd(uint8_t *buf, apx_size_t buf_size, rmf_file_info_t const *file)
{
  if ((buf != NULL) && (file != NULL))
  {
    const char *name = rmf_file_info_name(file);
    apx_size_t const name_size = (apx_size_t)strlen(name);
    apx_size_t const required_size = RMF_SIGNED_FILE_INFO_HEADER_SIZE + name_size + 1u; // Add 1 for null-terminator
    uint8_t *p = buf;
    uint8_t const *digest_data = rmf_file_info_digest_data(file);
    uint8_t const *signature_data = rmf_file_info_signature_data(file);
    if ((required_size > buf_size) || (required_size > RMF_CMD_AREA_SIZE))
    {
      return 0u;
    }
    if ((digest_data == NULL) || (signature_data == NULL))
    {
      return 0u;
    }
    rmf_signature_type_t const sig_type = rmf_file_info_signature_type(file);
    if ((sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256) && (rmf_file_info_digest_type(file) != RMF_DIGEST_TYPE_SHA256))
    {
      return 0u;
    }
    packLE(p, RMF_CMD_PUBLISH_SIGNED_FILE_MSG, (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, rmf_file_info_address_without_flags(file), (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, rmf_file_info_size(file), (uint8_t)UINT32_SIZE);
    p += UINT32_SIZE;
    packLE(p, (uint32_t)rmf_file_info_rmf_file_type(file), (uint8_t)UINT16_SIZE);
    p += UINT16_SIZE;
    packLE(p, (uint32_t)sig_type, (uint8_t)UINT16_SIZE);
    p += UINT16_SIZE;
    switch (sig_type)
    {
    case RMF_SIGNATURE_TYPE_NONE:
      memset(p, 0, RMF_SHA256_SIZE);
      p += RMF_SHA256_SIZE;
      memset(p, 0, RMF_SIGNATURE_SIZE_ECDSA_P256);
      p += RMF_SIGNATURE_SIZE_ECDSA_P256;
      break;
    case RMF_SIGNATURE_TYPE_ECDSA_P256:
      memcpy(p, digest_data, RMF_SHA256_SIZE);
      p += RMF_SHA256_SIZE;
      memcpy(p, signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
      p += RMF_SIGNATURE_SIZE_ECDSA_P256;
      break;
    default:
      return 0u;
    }
    assert((p + name_size + 1) == buf + required_size);
    memcpy(p, name, name_size);
    p += name_size;
    *p = 0u;
    return required_size;
  }
  return 0u;
}

/**
 * Returns number of bytes consumed from buffer
 */
apx_size_t rmf_decode_publish_signed_file_cmd(uint8_t const *buf, apx_size_t buf_size, rmf_file_info_t *file_info)
{
  if ((buf != NULL) && (file_info != NULL))
  {
    uint8_t const *next = buf;
    uint8_t const *end = buf + buf_size;
    if ((next + RMF_SIGNED_FILE_INFO_HEADER_SIZE) < end)
    {
      uint32_t const cmd_type = unpackLE(next, UINT32_SIZE);
      next += UINT32_SIZE;
      uint16_t value1;
      uint16_t value2;
      if (cmd_type != RMF_CMD_PUBLISH_SIGNED_FILE_MSG)
      {
        // Invalid command type
        return 0u;
      }
      file_info->address = unpackLE(next, (uint8_t)UINT32_SIZE);
      next += UINT32_SIZE;
      file_info->size = unpackLE(next, (uint8_t)UINT32_SIZE);
      next += UINT32_SIZE;
      value1 = (uint16_t)unpackLE(next, (uint8_t)UINT16_SIZE);
      next += sizeof(uint16_t);
      value2 = (uint16_t)unpackLE(next, (uint8_t)UINT16_SIZE);
      next += sizeof(uint16_t);
      memcpy(&file_info->digest_data[0], next, RMF_SHA256_SIZE);
      next += RMF_SHA256_SIZE;
      memcpy(&file_info->signature_data[0], next, RMF_SIGNATURE_SIZE_ECDSA_P256);
      next += RMF_SIGNATURE_SIZE_ECDSA_P256;
      if (!rmf_value_to_file_type(value1, &file_info->rmf_file_type))
      {
        return 0u;
      }
      if (!rmf_value_to_signature_type(value2, &file_info->signature_type))
      {
        return 0u;
      }
      if (file_info->signature_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
      {
        file_info->digest_type = RMF_DIGEST_TYPE_SHA256;
      }
      else
      {
        file_info->digest_type = RMF_DIGEST_TYPE_NONE;
        memset(&file_info->digest_data[0], 0, RMF_SHA256_SIZE);
      }
      uint8_t const *result = decode_file_info_name(next, end, file_info);
      if (result == NULL)
      {
        return 0u;
      }
      return (apx_size_t)(result - buf);
    }
  }
  return 0u;
}

bool rmf_value_to_signature_type(uint16_t value, rmf_signature_type_t *signature_type)
{
  if (signature_type != NULL)
  {
    switch (value)
    {
    case RMF_U16_SIGNATURE_TYPE_NONE:
      *signature_type = RMF_SIGNATURE_TYPE_NONE;
      break;
    case RMF_U16_SIGNATURE_TYPE_ECDSA_P256:
      *signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
      break;
    default:
      return false;
    }
    return true;
  }
  return false;
}

apx_size_t rmf_encode_stream_open_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_open_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (buf_size < RMF_STREAM_OPEN_CMD_SIZE) ||
    (cmd->start_address > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_STREAM_OPEN_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->max_block_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)cmd->window_blocks, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)cmd->flags, (uint8_t)UINT16_SIZE);
  return RMF_STREAM_OPEN_CMD_SIZE;
}

apx_size_t rmf_decode_stream_open_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_open_cmd_t *cmd)
{
  if ((begin == NULL) || (end == NULL) || (cmd == NULL) || (begin >= end))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_STREAM_OPEN_CMD_SIZE)
  {
    return 0u;
  }
  uint8_t const *p = begin;
  uint32_t const cmd_type = unpackLE(p, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_STREAM_OPEN_MSG)
  {
    return 0u;
  }
  p += UINT32_SIZE;
  cmd->start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->max_block_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->window_blocks = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  cmd->flags = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  return RMF_STREAM_OPEN_CMD_SIZE;
}

apx_size_t rmf_encode_stream_open_rsp_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_open_rsp_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (buf_size < RMF_STREAM_OPEN_RSP_CMD_SIZE) ||
    (cmd->start_address > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_STREAM_OPEN_RSP_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->status, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->block_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)cmd->window_blocks, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)cmd->flags, (uint8_t)UINT16_SIZE);
  return RMF_STREAM_OPEN_RSP_CMD_SIZE;
}

apx_size_t rmf_decode_stream_open_rsp_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_open_rsp_cmd_t *cmd)
{
  if ((begin == NULL) || (end == NULL) || (cmd == NULL) || (begin >= end))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_STREAM_OPEN_RSP_CMD_SIZE)
  {
    return 0u;
  }
  uint8_t const *p = begin;
  uint32_t const cmd_type = unpackLE(p, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_STREAM_OPEN_RSP_MSG)
  {
    return 0u;
  }
  p += UINT32_SIZE;
  cmd->start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->status = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->block_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->window_blocks = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  cmd->flags = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  return RMF_STREAM_OPEN_RSP_CMD_SIZE;
}

apx_size_t rmf_encode_stream_window_update_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_stream_window_update_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (buf_size < RMF_STREAM_WINDOW_UPDATE_CMD_SIZE) ||
    (cmd->start_address > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_STREAM_WINDOW_UPDATE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE64(p, cmd->consumed_block_count, (uint8_t)UINT64_SIZE);
  return RMF_STREAM_WINDOW_UPDATE_CMD_SIZE;
}

apx_size_t rmf_decode_stream_window_update_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_stream_window_update_cmd_t *cmd)
{
  if ((begin == NULL) || (end == NULL) || (cmd == NULL) || (begin >= end))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_STREAM_WINDOW_UPDATE_CMD_SIZE)
  {
    return 0u;
  }
  uint8_t const *p = begin;
  uint32_t const cmd_type = unpackLE(p, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_STREAM_WINDOW_UPDATE_MSG)
  {
    return 0u;
  }
  p += UINT32_SIZE;
  cmd->start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->consumed_block_count = unpackLE64(p, (uint8_t)UINT64_SIZE);
  return RMF_STREAM_WINDOW_UPDATE_CMD_SIZE;
}

apx_size_t rmf_encode_stream_abort_cmd(uint8_t *buf, apx_size_t buf_size, rmf_stream_abort_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (buf_size < RMF_STREAM_ABORT_CMD_SIZE) ||
    (cmd->start_address > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_STREAM_ABORT_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->status, (uint8_t)UINT32_SIZE);
  return RMF_STREAM_ABORT_CMD_SIZE;
}

apx_size_t rmf_decode_stream_abort_cmd(uint8_t const *begin, uint8_t const *end, rmf_stream_abort_cmd_t *cmd)
{
  if ((begin == NULL) || (end == NULL) || (cmd == NULL) || (begin >= end))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_STREAM_ABORT_CMD_SIZE)
  {
    return 0u;
  }
  uint8_t const *p = begin;
  uint32_t const cmd_type = unpackLE(p, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_STREAM_ABORT_MSG)
  {
    return 0u;
  }
  p += UINT32_SIZE;
  cmd->start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  cmd->status = unpackLE(p, (uint8_t)UINT32_SIZE);
  return RMF_STREAM_ABORT_CMD_SIZE;
}

bool rmf_value_to_compression_type(uint16_t value, rmf_compression_type_t *compression_type)
{
  if (compression_type != NULL)
  {
    switch (value)
    {
    case RMF_U16_COMPRESSION_TYPE_NONE:
      *compression_type = RMF_COMPRESSION_TYPE_NONE;
      break;
    case RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE:
      *compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
      break;
    default:
      return false;
    }
    return true;
  }
  return false;
}

apx_size_t rmf_encode_publish_compressed_file_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_publish_compressed_file_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (cmd->name == NULL))
  {
    return 0u;
  }
  apx_size_t const name_len = (apx_size_t)strlen(cmd->name);
  if ((name_len == 0u) || (name_len > RMF_COMPRESSED_FILE_NAME_MAX_LEN))
  {
    return 0u;
  }
  apx_size_t const required_size = RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE + name_len + 1u;
  if ((required_size > buf_size) || (required_size > RMF_CMD_AREA_SIZE))
  {
    return 0u;
  }
  if ((cmd->uncompressed_size == 0u) || (cmd->uncompressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    return 0u;
  }
  if ((cmd->compressed_size == 0u) || (cmd->compressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    return 0u;
  }
  if ((cmd->start_address >= RMF_CMD_AREA_START_ADDRESS) ||
    (cmd->compressed_size > (RMF_CMD_AREA_START_ADDRESS - cmd->start_address)))
  {
    return 0u;
  }
  if (cmd->file_type != RMF_FILE_TYPE_FIXED)
  {
    return 0u;
  }
  if (cmd->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE)
  {
    return 0u;
  }
  if ((cmd->digest_type != RMF_DIGEST_TYPE_NONE) && (cmd->digest_type != RMF_DIGEST_TYPE_SHA256))
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->uncompressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->compressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)RMF_U16_FILE_TYPE_FIXED, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const digest_type_u16 =
    (cmd->digest_type == RMF_DIGEST_TYPE_SHA256) ? RMF_U16_DIGEST_TYPE_SHA256 : RMF_U16_DIGEST_TYPE_NONE;
  packLE(p, (uint32_t)digest_type_u16, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, 0u, (uint8_t)UINT16_SIZE); // reserved
  p += UINT16_SIZE;
  if (cmd->digest_type == RMF_DIGEST_TYPE_SHA256)
  {
    memcpy(p, cmd->digest_data, RMF_SHA256_SIZE);
  }
  else
  {
    memset(p, 0, RMF_SHA256_SIZE);
  }
  p += RMF_SHA256_SIZE;
  memcpy(p, cmd->name, name_len);
  p += name_len;
  *p = 0u;
  return required_size;
}

apx_size_t rmf_decode_publish_compressed_file_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_publish_compressed_file_cmd_t *cmd, apx_error_t *error_code)
{
  set_decode_error(error_code, APX_NO_ERROR);
  if (cmd == NULL)
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  char const *name = NULL;
  apx_size_t const total_cmd_size =
    validate_compressed_cmd_header_and_name(begin, end, RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG,
      RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE, RMF_COMPRESSED_FILE_NAME_MAX_LEN, &name, error_code);
  if (total_cmd_size == 0u)
  {
    return 0u;
  }

  uint8_t const *p = begin + UINT32_SIZE;
  uint32_t const start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint32_t const uncompressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint32_t const compressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint16_t const file_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const compression_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const digest_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const reserved = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint8_t const *digest_data = p;

  rmf_file_type_t file_type = RMF_FILE_TYPE_FIXED;
  rmf_compression_type_t compression_type = RMF_COMPRESSION_TYPE_NONE;
  if (!validate_compressed_cmd_common_fields(start_address, uncompressed_size, compressed_size, file_type_raw,
        compression_type_raw, reserved, &file_type, &compression_type, error_code))
  {
    return 0u;
  }
  rmf_digest_type_t digest_type = RMF_DIGEST_TYPE_NONE;
  if (!rmf_value_to_digest_type(digest_type_raw, &digest_type) ||
    ((digest_type != RMF_DIGEST_TYPE_NONE) && (digest_type != RMF_DIGEST_TYPE_SHA256)))
  {
    set_decode_error(error_code, APX_UNSUPPORTED_ERROR);
    return 0u;
  }

  cmd->start_address = start_address;
  cmd->uncompressed_size = uncompressed_size;
  cmd->compressed_size = compressed_size;
  cmd->file_type = file_type;
  cmd->compression_type = compression_type;
  cmd->digest_type = digest_type;
  cmd->reserved = 0u;
  memcpy(cmd->digest_data, digest_data, RMF_SHA256_SIZE);
  cmd->name = name;

  return total_cmd_size;
}

apx_size_t rmf_encode_publish_signed_compressed_file_cmd(
  uint8_t *buf, apx_size_t buf_size, rmf_publish_signed_compressed_file_cmd_t const *cmd)
{
  if ((buf == NULL) || (cmd == NULL) || (cmd->name == NULL))
  {
    return 0u;
  }
  apx_size_t const name_len = (apx_size_t)strlen(cmd->name);
  if ((name_len == 0u) || (name_len > RMF_SIGNED_COMPRESSED_FILE_NAME_MAX_LEN))
  {
    return 0u;
  }
  apx_size_t const required_size = RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE + name_len + 1u;
  if ((required_size > buf_size) || (required_size > RMF_CMD_AREA_SIZE))
  {
    return 0u;
  }
  if ((cmd->uncompressed_size == 0u) || (cmd->uncompressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    return 0u;
  }
  if ((cmd->compressed_size == 0u) || (cmd->compressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    return 0u;
  }
  if ((cmd->start_address >= RMF_CMD_AREA_START_ADDRESS) ||
    (cmd->compressed_size > (RMF_CMD_AREA_START_ADDRESS - cmd->start_address)))
  {
    return 0u;
  }
  if (cmd->file_type != RMF_FILE_TYPE_FIXED)
  {
    return 0u;
  }
  if (cmd->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE)
  {
    return 0u;
  }
  if (cmd->signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256)
  {
    return 0u;
  }
  uint8_t *p = buf;
  packLE(p, RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->start_address, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->uncompressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, cmd->compressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)RMF_U16_FILE_TYPE_FIXED, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_SIGNATURE_TYPE_ECDSA_P256, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, 0u, (uint8_t)UINT16_SIZE); // reserved
  p += UINT16_SIZE;
  memcpy(p, cmd->digest_data, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;
  memcpy(p, cmd->signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
  p += RMF_SIGNATURE_SIZE_ECDSA_P256;
  memcpy(p, cmd->name, name_len);
  p += name_len;
  *p = 0u;
  return required_size;
}

apx_size_t rmf_decode_publish_signed_compressed_file_cmd(
  uint8_t const *begin, uint8_t const *end, rmf_publish_signed_compressed_file_cmd_t *cmd, apx_error_t *error_code)
{
  set_decode_error(error_code, APX_NO_ERROR);
  if (cmd == NULL)
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  char const *name = NULL;
  apx_size_t const total_cmd_size =
    validate_compressed_cmd_header_and_name(begin, end, RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG,
      RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE, RMF_SIGNED_COMPRESSED_FILE_NAME_MAX_LEN, &name, error_code);
  if (total_cmd_size == 0u)
  {
    return 0u;
  }

  uint8_t const *p = begin + UINT32_SIZE;
  uint32_t const start_address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint32_t const uncompressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint32_t const compressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  uint16_t const file_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const compression_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const signature_type_raw = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint16_t const reserved = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  uint8_t const *digest_data = p;
  p += RMF_SHA256_SIZE;
  uint8_t const *signature_data = p;

  rmf_file_type_t file_type = RMF_FILE_TYPE_FIXED;
  rmf_compression_type_t compression_type = RMF_COMPRESSION_TYPE_NONE;
  if (!validate_compressed_cmd_common_fields(start_address, uncompressed_size, compressed_size, file_type_raw,
        compression_type_raw, reserved, &file_type, &compression_type, error_code))
  {
    return 0u;
  }
  rmf_signature_type_t signature_type = RMF_SIGNATURE_TYPE_NONE;
  if (!rmf_value_to_signature_type(signature_type_raw, &signature_type) ||
    (signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256))
  {
    set_decode_error(error_code, APX_UNSUPPORTED_ERROR);
    return 0u;
  }

  cmd->start_address = start_address;
  cmd->uncompressed_size = uncompressed_size;
  cmd->compressed_size = compressed_size;
  cmd->file_type = file_type;
  cmd->compression_type = compression_type;
  cmd->signature_type = signature_type;
  cmd->reserved = 0u;
  memcpy(cmd->digest_data, digest_data, RMF_SHA256_SIZE);
  memcpy(cmd->signature_data, signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
  cmd->name = name;

  return total_cmd_size;
}


//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void set_decode_error(apx_error_t *error_code, apx_error_t value)
{
  if (error_code != NULL)
  {
    *error_code = value;
  }
}

static apx_size_t validate_compressed_cmd_header_and_name(uint8_t const *begin, uint8_t const *end,
  uint32_t expected_cmd_type, apx_size_t header_size, apx_size_t max_name_len, char const **name_out,
  apx_error_t *error_code)
{
  if ((begin == NULL) || (end == NULL) || (name_out == NULL))
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  if (begin >= end)
  {
    set_decode_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  apx_size_t const buf_size = (apx_size_t)(end - begin);
  if (buf_size < (header_size + 2u))
  {
    set_decode_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  uint32_t const cmd_type = unpackLE(begin, (uint8_t)UINT32_SIZE);
  if (cmd_type != expected_cmd_type)
  {
    set_decode_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  // Check structural framing and file-name termination before validating fields or algorithms
  uint8_t const *name_start = begin + header_size;
  uint8_t const *null_pos = bstr_find_byte(name_start, end, 0);
  if ((null_pos == NULL) || (null_pos == end) || (null_pos == name_start))
  {
    set_decode_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  apx_size_t const name_len = (apx_size_t)(null_pos - name_start);
  apx_size_t const total_cmd_size = (apx_size_t)((null_pos + 1u) - begin);
  if ((total_cmd_size != buf_size) || (name_len > max_name_len) || (total_cmd_size > RMF_CMD_AREA_SIZE))
  {
    set_decode_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  *name_out = (char const *)name_start;
  return total_cmd_size;
}

static bool is_printable_ascii_range(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return false;
  }
  for (uint8_t const *p = begin; p < end; p++)
  {
    if ((*p < 0x20u) || (*p > 0x7Eu))
    {
      return false;
    }
  }
  return true;
}

static uint8_t const *decode_file_info_name(uint8_t const *name_start, uint8_t const *end, rmf_file_info_t *file_info)
{
  // Legacy peers may omit the null-terminator at end-of-message; reject stray bytes after a terminator.
  uint8_t const *result = bstr_find_byte(name_start, end, 0);
  if ((result > name_start) && ((result == end) || ((result + 1u) == end)) &&
    is_printable_ascii_range(name_start, result))
  {
    if (rmf_file_info_set_name_bstr(file_info, name_start, result) == APX_NO_ERROR)
    {
      return result;
    }
  }
  return NULL;
}

static bool validate_compressed_cmd_common_fields(uint32_t start_address, uint32_t uncompressed_size,
  uint32_t compressed_size, uint16_t file_type_raw, uint16_t compression_type_raw, uint16_t reserved,
  rmf_file_type_t *file_type, rmf_compression_type_t *compression_type, apx_error_t *error_code)
{
  if (reserved != 0u)
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return false;
  }
  if ((uncompressed_size == 0u) || (uncompressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return false;
  }
  if ((compressed_size == 0u) || (compressed_size > RMF_CMD_AREA_START_ADDRESS))
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return false;
  }
  if ((start_address >= RMF_CMD_AREA_START_ADDRESS) || (compressed_size > (RMF_CMD_AREA_START_ADDRESS - start_address)))
  {
    set_decode_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return false;
  }
  if (!rmf_value_to_file_type(file_type_raw, file_type) || (*file_type != RMF_FILE_TYPE_FIXED))
  {
    set_decode_error(error_code, APX_UNSUPPORTED_ERROR);
    return false;
  }
  if (!rmf_value_to_compression_type(compression_type_raw, compression_type) ||
    (*compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE))
  {
    set_decode_error(error_code, APX_UNSUPPORTED_ERROR);
    return false;
  }
  return true;
}
