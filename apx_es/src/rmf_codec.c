/*****************************************************************************
 * \file      rmf_codec.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap RMFP 1.0/1.1 address and command wire codec
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/rmf_codec.h"
#include "bstr.h"
#include "pack.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void set_error(apx_error_t *error_code, apx_error_t value);
static bool is_printable_ascii(uint8_t const *begin, uint8_t const *end);
static bool copy_name_range(
  uint8_t const *name_start, uint8_t const *name_end, char *dest, apx_size_t max_len, apx_error_t *error_code);
static bool to_file_type(uint16_t raw, rmf_file_type_t *out);
static bool to_digest_type(uint16_t raw, rmf_digest_type_t *out);
static bool to_signature_type(uint16_t raw, rmf_signature_type_t *out);
static bool to_compression_type(uint16_t raw, rmf_compression_type_t *out);
static apx_size_t encode_addr_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t cmd_type, uint32_t address);
static apx_size_t decode_addr_cmd(uint8_t const *begin, uint8_t const *end, uint32_t expected_cmd, uint32_t *address);
static apx_size_t encode_publish_plain(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info);
static apx_size_t encode_publish_signed(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info);
static apx_size_t encode_publish_compressed(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info);
static apx_size_t encode_publish_signed_compressed(
  uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info);
static apx_size_t decode_publish_plain(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code);
static apx_size_t decode_publish_signed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code);
static apx_size_t decode_publish_compressed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code);
static apx_size_t decode_publish_signed_compressed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

void apx_es_rmf_file_info_init(apx_es_rmf_file_info_t *info)
{
  if (info != NULL)
  {
    memset(info, 0, sizeof(*info));
    info->address = RMF_INVALID_ADDRESS;
    info->rmf_file_type = RMF_FILE_TYPE_FIXED;
    info->digest_type = RMF_DIGEST_TYPE_NONE;
    info->signature_type = RMF_SIGNATURE_TYPE_NONE;
    info->compression_type = RMF_COMPRESSION_TYPE_NONE;
  }
}

apx_size_t apx_es_rmf_address_encoded_size(uint32_t address)
{
  uint32_t const masked = address & RMF_ADDRESS_MASK;
  return (masked < RMF_HIGH_ADDR_MIN) ? UINT16_SIZE : UINT32_SIZE;
}

apx_size_t apx_es_rmf_address_encode(uint8_t *buf, apx_size_t buf_size, uint32_t address, bool more_bit)
{
  apx_size_t encoding_size;

  if ((buf == NULL) || (buf_size == 0u) || (address > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }

  encoding_size = (address < RMF_HIGH_ADDR_MIN) ? UINT16_SIZE : UINT32_SIZE;
  if (encoding_size > buf_size)
  {
    return 0u;
  }

  if (encoding_size == UINT16_SIZE)
  {
    uint16_t value = more_bit ? (uint16_t)RMF_MORE_BIT_LOW_ADDR : 0u;
    value |= (uint16_t)address;
    packBE(buf, (uint32_t)value, (uint8_t)UINT16_SIZE);
  }
  else
  {
    uint32_t value = more_bit ? (RMF_HIGH_ADDR_BIT | RMF_MORE_BIT_HIGH_ADDR) : RMF_HIGH_ADDR_BIT;
    value |= address;
    packBE(buf, value, (uint8_t)UINT32_SIZE);
  }

  return encoding_size;
}

apx_size_t apx_es_rmf_address_decode(uint8_t const *begin, uint8_t const *end, uint32_t *address, bool *more_bit)
{
  uint8_t first_byte;

  if ((begin == NULL) || (end == NULL) || (address == NULL) || (more_bit == NULL) || (begin >= end))
  {
    return 0u;
  }

  first_byte = *begin;
  *more_bit = ((first_byte & RMF_U8_MORE_BIT) != 0u);
  if ((first_byte & RMF_U8_HIGH_ADDR_BIT) != 0u)
  {
    if ((apx_size_t)(end - begin) >= UINT32_SIZE)
    {
      uint32_t const value = unpackBE(begin, (uint8_t)UINT32_SIZE);
      *address = value & RMF_HIGH_ADDR_MASK;
      return UINT32_SIZE;
    }
  }
  else
  {
    if ((apx_size_t)(end - begin) >= UINT16_SIZE)
    {
      uint32_t const value = unpackBE(begin, (uint8_t)UINT16_SIZE);
      *address = value & RMF_LOW_ADDR_MASK;
      return UINT16_SIZE;
    }
  }

  return 0u;
}

apx_size_t apx_es_rmf_decode_cmd_type(uint8_t const *begin, uint8_t const *end, uint32_t *cmd_type)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end) || (cmd_type == NULL))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_CMD_TYPE_SIZE)
  {
    return 0u;
  }
  *cmd_type = unpackLE(begin, (uint8_t)UINT32_SIZE);
  return RMF_CMD_TYPE_SIZE;
}

apx_size_t apx_es_rmf_encode_ack(uint8_t *buf, apx_size_t buf_size)
{
  if ((buf == NULL) || (buf_size < RMF_CMD_TYPE_SIZE))
  {
    return 0u;
  }
  packLE(buf, RMF_CMD_ACK_MSG, (uint8_t)UINT32_SIZE);
  return RMF_CMD_TYPE_SIZE;
}

apx_size_t apx_es_rmf_encode_nack(uint8_t *buf, apx_size_t buf_size, uint32_t error_code, char const *name)
{
  apx_size_t const name_size = (name != NULL) ? (apx_size_t)bstr_strlen(name, RMF_MAX_FILE_NAME_SIZE + 1u) : 0u;
  apx_size_t const required_size = RMF_CMD_NACK_SIZE + name_size + 1u;
  uint8_t *p = buf;

  if ((buf == NULL) || (name_size > RMF_MAX_FILE_NAME_SIZE) || (required_size > buf_size) ||
    (required_size > RMF_CMD_AREA_SIZE))
  {
    return 0u;
  }

  packLE(p, RMF_CMD_NACK_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, error_code, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  if (name_size > 0u)
  {
    memcpy(p, name, (size_t)name_size);
    p += name_size;
  }
  *p = 0u;

  return required_size;
}

apx_size_t apx_es_rmf_decode_nack(uint8_t const *begin, uint8_t const *end, apx_es_rmf_nack_t *nack)
{
  uint32_t cmd_type;
  uint8_t const *next;

  if ((begin == NULL) || (end == NULL) || (begin >= end) || (nack == NULL))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < RMF_CMD_NACK_SIZE)
  {
    return 0u;
  }

  cmd_type = unpackLE(begin, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_NACK_MSG)
  {
    return 0u;
  }

  memset(nack, 0, sizeof(*nack));
  nack->error_code = unpackLE(begin + RMF_CMD_TYPE_SIZE, (uint8_t)UINT32_SIZE);
  next = begin + RMF_CMD_NACK_SIZE;

  if (next < end)
  {
    uint8_t const *nul = bstr_find_byte(next, end, 0u);
    if ((nul != NULL) && (nul < end))
    {
      apx_size_t name_len = (apx_size_t)(nul - next);
      if (name_len > APX_ES_MAX_FILE_NAME_LEN)
      {
        name_len = APX_ES_MAX_FILE_NAME_LEN;
      }
      if (name_len > 0u)
      {
        memcpy(nack->name, next, (size_t)name_len);
      }
      nack->name[name_len] = '\0';
      return (apx_size_t)((nul + 1u) - begin);
    }
  }

  return RMF_CMD_NACK_SIZE;
}

apx_size_t apx_es_rmf_encode_open_file(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  return encode_addr_cmd(buf, buf_size, RMF_CMD_OPEN_FILE_MSG, address);
}

apx_size_t apx_es_rmf_decode_open_file(uint8_t const *begin, uint8_t const *end, uint32_t *address)
{
  return decode_addr_cmd(begin, end, RMF_CMD_OPEN_FILE_MSG, address);
}

apx_size_t apx_es_rmf_encode_close_file(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  return encode_addr_cmd(buf, buf_size, RMF_CMD_CLOSE_FILE_MSG, address);
}

apx_size_t apx_es_rmf_decode_close_file(uint8_t const *begin, uint8_t const *end, uint32_t *address)
{
  return decode_addr_cmd(begin, end, RMF_CMD_CLOSE_FILE_MSG, address);
}

apx_size_t apx_es_rmf_encode_revoke_file(uint8_t *buf, apx_size_t buf_size, uint32_t address)
{
  return encode_addr_cmd(buf, buf_size, RMF_CMD_REVOKE_FILE_MSG, address);
}

apx_size_t apx_es_rmf_decode_revoke_file(uint8_t const *begin, uint8_t const *end, uint32_t *address)
{
  return decode_addr_cmd(begin, end, RMF_CMD_REVOKE_FILE_MSG, address);
}

apx_size_t apx_es_rmf_encode_header_accepted(uint8_t *buf, apx_size_t buf_size, uint32_t connection_id)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + UINT32_SIZE;

  if ((buf == NULL) || (buf_size < required_size))
  {
    return 0u;
  }
  packLE(buf, RMF_CMD_ACCEPT_HEADER, (uint8_t)UINT32_SIZE);
  packLE(buf + UINT32_SIZE, connection_id, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t apx_es_rmf_decode_header_accepted(uint8_t const *begin, uint8_t const *end, uint32_t *connection_id)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + UINT32_SIZE;
  uint32_t cmd_type;

  if ((begin == NULL) || (end == NULL) || (begin >= end) || (connection_id == NULL))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < required_size)
  {
    return 0u;
  }
  cmd_type = unpackLE(begin, (uint8_t)UINT32_SIZE);
  if (cmd_type != RMF_CMD_ACCEPT_HEADER)
  {
    return 0u;
  }
  *connection_id = unpackLE(begin + UINT32_SIZE, (uint8_t)UINT32_SIZE);
  return required_size;
}

apx_size_t apx_es_rmf_encode_publish_file(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info)
{
  bool is_compressed;
  bool is_signed;

  if ((buf == NULL) || (info == NULL))
  {
    return 0u;
  }

  is_compressed = (info->compression_type != RMF_COMPRESSION_TYPE_NONE);
  is_signed = (info->signature_type != RMF_SIGNATURE_TYPE_NONE);

  if (is_compressed && is_signed)
  {
    return encode_publish_signed_compressed(buf, buf_size, info);
  }
  if (is_compressed)
  {
    return encode_publish_compressed(buf, buf_size, info);
  }
  if (is_signed)
  {
    return encode_publish_signed(buf, buf_size, info);
  }
  return encode_publish_plain(buf, buf_size, info);
}

apx_size_t apx_es_rmf_decode_publish_file(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code)
{
  uint32_t cmd_type = 0u;

  set_error(error_code, APX_NO_ERROR);
  if ((begin == NULL) || (end == NULL) || (info == NULL))
  {
    set_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  if (apx_es_rmf_decode_cmd_type(begin, end, &cmd_type) == 0u)
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  switch (cmd_type)
  {
  case RMF_CMD_PUBLISH_FILE_MSG:
    return decode_publish_plain(begin, end, info, error_code);
  case RMF_CMD_PUBLISH_SIGNED_FILE_MSG:
    return decode_publish_signed(begin, end, info, error_code);
  case RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG:
    return decode_publish_compressed(begin, end, info, error_code);
  case RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG:
    return decode_publish_signed_compressed(begin, end, info, error_code);
  default:
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void set_error(apx_error_t *error_code, apx_error_t value)
{
  if (error_code != NULL)
  {
    *error_code = value;
  }
}

static bool is_printable_ascii(uint8_t const *begin, uint8_t const *end)
{
  uint8_t const *p;

  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return false;
  }
  for (p = begin; p < end; p++)
  {
    if ((*p < 0x20u) || (*p > 0x7Eu))
    {
      return false;
    }
  }
  return true;
}

static bool copy_name_range(
  uint8_t const *name_start, uint8_t const *name_end, char *dest, apx_size_t max_len, apx_error_t *error_code)
{
  apx_size_t len;

  if ((name_start == NULL) || (name_end == NULL) || (dest == NULL) || (name_end <= name_start))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return false;
  }
  len = (apx_size_t)(name_end - name_start);
  if (len > max_len)
  {
    set_error(error_code, APX_NAME_TOO_LONG_ERROR);
    return false;
  }
  if (!is_printable_ascii(name_start, name_end))
  {
    set_error(error_code, APX_INVALID_NAME_ERROR);
    return false;
  }
  memcpy(dest, name_start, (size_t)len);
  dest[len] = '\0';
  return true;
}

static bool to_file_type(uint16_t raw, rmf_file_type_t *out)
{
  switch (raw)
  {
  case RMF_U16_FILE_TYPE_FIXED:
    *out = RMF_FILE_TYPE_FIXED;
    return true;
  case RMF_U16_FILE_TYPE_DYNAMIC8:
    *out = RMF_FILE_TYPE_DYNAMIC8;
    return true;
  case RMF_U16_FILE_TYPE_DYNAMIC16:
    *out = RMF_FILE_TYPE_DYNAMIC16;
    return true;
  case RMF_U16_FILE_TYPE_DYNAMIC32:
    *out = RMF_FILE_TYPE_DYNAMIC32;
    return true;
  case RMF_U16_FILE_TYPE_DEVICE:
    *out = RMF_FILE_TYPE_DEVICE;
    return true;
  case RMF_U16_FILE_TYPE_STREAM:
    *out = RMF_FILE_TYPE_STREAM;
    return true;
  default:
    return false;
  }
}

static bool to_digest_type(uint16_t raw, rmf_digest_type_t *out)
{
  switch (raw)
  {
  case RMF_U16_DIGEST_TYPE_NONE:
    *out = RMF_DIGEST_TYPE_NONE;
    return true;
  case RMF_U16_DIGEST_TYPE_SHA1:
    *out = RMF_DIGEST_TYPE_SHA1;
    return true;
  case RMF_U16_DIGEST_TYPE_SHA256:
    *out = RMF_DIGEST_TYPE_SHA256;
    return true;
  default:
    return false;
  }
}

static bool to_signature_type(uint16_t raw, rmf_signature_type_t *out)
{
  switch (raw)
  {
  case RMF_U16_SIGNATURE_TYPE_NONE:
    *out = RMF_SIGNATURE_TYPE_NONE;
    return true;
  case RMF_U16_SIGNATURE_TYPE_ECDSA_P256:
    *out = RMF_SIGNATURE_TYPE_ECDSA_P256;
    return true;
  default:
    return false;
  }
}

static bool to_compression_type(uint16_t raw, rmf_compression_type_t *out)
{
  switch (raw)
  {
  case RMF_U16_COMPRESSION_TYPE_NONE:
    *out = RMF_COMPRESSION_TYPE_NONE;
    return true;
  case RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE:
    *out = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    return true;
  default:
    return false;
  }
}

static apx_size_t encode_addr_cmd(uint8_t *buf, apx_size_t buf_size, uint32_t cmd_type, uint32_t address)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + UINT32_SIZE;

  if ((buf == NULL) || (address > RMF_HIGH_ADDR_MAX) || (buf_size < required_size))
  {
    return 0u;
  }
  packLE(buf, cmd_type, (uint8_t)UINT32_SIZE);
  packLE(buf + UINT32_SIZE, address, (uint8_t)UINT32_SIZE);
  return required_size;
}

static apx_size_t decode_addr_cmd(uint8_t const *begin, uint8_t const *end, uint32_t expected_cmd, uint32_t *address)
{
  apx_size_t const required_size = RMF_CMD_TYPE_SIZE + UINT32_SIZE;
  uint32_t cmd_type;
  uint32_t decoded_addr;

  if ((begin == NULL) || (end == NULL) || (begin >= end) || (address == NULL))
  {
    return 0u;
  }
  if ((apx_size_t)(end - begin) < required_size)
  {
    return 0u;
  }
  cmd_type = unpackLE(begin, (uint8_t)UINT32_SIZE);
  if (cmd_type != expected_cmd)
  {
    return 0u;
  }
  decoded_addr = unpackLE(begin + UINT32_SIZE, (uint8_t)UINT32_SIZE);
  if (decoded_addr > RMF_HIGH_ADDR_MAX)
  {
    return 0u;
  }
  *address = decoded_addr;
  return required_size;
}

static apx_size_t encode_publish_plain(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info)
{
  apx_size_t const name_len = (apx_size_t)bstr_strlen(info->name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  apx_size_t const required_size = RMF_FILE_INFO_HEADER_SIZE + name_len + 1u;
  uint32_t const addr = info->address & RMF_ADDRESS_MASK_INTERNAL;
  uint8_t *p = buf;

  if ((name_len == 0u) || (name_len > APX_ES_MAX_FILE_NAME_LEN) || (required_size > buf_size) ||
    (required_size > RMF_CMD_AREA_SIZE) || (addr > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  if ((info->digest_type != RMF_DIGEST_TYPE_NONE) && (info->digest_type != RMF_DIGEST_TYPE_SHA1) &&
    (info->digest_type != RMF_DIGEST_TYPE_SHA256))
  {
    return 0u;
  }

  packLE(p, RMF_CMD_PUBLISH_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, addr, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)info->rmf_file_type, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)info->digest_type, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;

  switch (info->digest_type)
  {
  case RMF_DIGEST_TYPE_NONE:
    memset(p, 0, RMF_SHA256_SIZE);
    break;
  case RMF_DIGEST_TYPE_SHA1:
    memcpy(p, info->digest_data, RMF_SHA1_SIZE);
    memset(p + RMF_SHA1_SIZE, 0, RMF_SHA256_SIZE - RMF_SHA1_SIZE);
    break;
  case RMF_DIGEST_TYPE_SHA256:
    memcpy(p, info->digest_data, RMF_SHA256_SIZE);
    break;
  default:
    return 0u;
  }
  p += RMF_SHA256_SIZE;
  memcpy(p, info->name, (size_t)name_len);
  p += name_len;
  *p = 0u;

  return required_size;
}

static apx_size_t encode_publish_signed(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info)
{
  apx_size_t const name_len = (apx_size_t)bstr_strlen(info->name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  apx_size_t const required_size = RMF_SIGNED_FILE_INFO_HEADER_SIZE + name_len + 1u;
  uint32_t const addr = info->address & RMF_ADDRESS_MASK_INTERNAL;
  uint8_t *p = buf;

  if ((name_len == 0u) || (name_len > APX_ES_MAX_FILE_NAME_LEN) || (required_size > buf_size) ||
    (required_size > RMF_CMD_AREA_SIZE) || (addr > RMF_HIGH_ADDR_MAX))
  {
    return 0u;
  }
  if ((info->signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256) || (info->digest_type != RMF_DIGEST_TYPE_SHA256))
  {
    return 0u;
  }

  packLE(p, RMF_CMD_PUBLISH_SIGNED_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, addr, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)info->rmf_file_type, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)info->signature_type, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(p, info->digest_data, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;
  memcpy(p, info->signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
  p += RMF_SIGNATURE_SIZE_ECDSA_P256;
  memcpy(p, info->name, (size_t)name_len);
  p += name_len;
  *p = 0u;

  return required_size;
}

static apx_size_t encode_publish_compressed(uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info)
{
  apx_size_t const name_len = (apx_size_t)bstr_strlen(info->name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  apx_size_t const required_size = RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE + name_len + 1u;
  uint32_t const addr = info->address & RMF_ADDRESS_MASK_INTERNAL;
  uint16_t digest_u16;
  uint8_t *p = buf;

  if ((name_len == 0u) || (name_len > APX_ES_MAX_FILE_NAME_LEN) || (required_size > buf_size) ||
    (required_size > RMF_CMD_AREA_SIZE))
  {
    return 0u;
  }
  if ((info->uncompressed_size == 0u) || (info->uncompressed_size > RMF_CMD_AREA_START_ADDRESS) || (info->size == 0u) ||
    (info->size > RMF_CMD_AREA_START_ADDRESS) || (addr >= RMF_CMD_AREA_START_ADDRESS) ||
    (info->size > (RMF_CMD_AREA_START_ADDRESS - addr)))
  {
    return 0u;
  }
  if ((info->rmf_file_type != RMF_FILE_TYPE_FIXED) || (info->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE) ||
    ((info->digest_type != RMF_DIGEST_TYPE_NONE) && (info->digest_type != RMF_DIGEST_TYPE_SHA256)))
  {
    return 0u;
  }

  digest_u16 = (info->digest_type == RMF_DIGEST_TYPE_SHA256) ? RMF_U16_DIGEST_TYPE_SHA256 : RMF_U16_DIGEST_TYPE_NONE;

  packLE(p, RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, addr, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->uncompressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)RMF_U16_FILE_TYPE_FIXED, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)digest_u16, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, 0u, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  if (info->digest_type == RMF_DIGEST_TYPE_SHA256)
  {
    memcpy(p, info->digest_data, RMF_SHA256_SIZE);
  }
  else
  {
    memset(p, 0, RMF_SHA256_SIZE);
  }
  p += RMF_SHA256_SIZE;
  memcpy(p, info->name, (size_t)name_len);
  p += name_len;
  *p = 0u;

  return required_size;
}

static apx_size_t encode_publish_signed_compressed(
  uint8_t *buf, apx_size_t buf_size, apx_es_rmf_file_info_t const *info)
{
  apx_size_t const name_len = (apx_size_t)bstr_strlen(info->name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  apx_size_t const required_size = RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE + name_len + 1u;
  uint32_t const addr = info->address & RMF_ADDRESS_MASK_INTERNAL;
  uint8_t *p = buf;

  if ((name_len == 0u) || (name_len > APX_ES_MAX_FILE_NAME_LEN) || (required_size > buf_size) ||
    (required_size > RMF_CMD_AREA_SIZE))
  {
    return 0u;
  }
  if ((info->uncompressed_size == 0u) || (info->uncompressed_size > RMF_CMD_AREA_START_ADDRESS) || (info->size == 0u) ||
    (info->size > RMF_CMD_AREA_START_ADDRESS) || (addr >= RMF_CMD_AREA_START_ADDRESS) ||
    (info->size > (RMF_CMD_AREA_START_ADDRESS - addr)))
  {
    return 0u;
  }
  if ((info->rmf_file_type != RMF_FILE_TYPE_FIXED) || (info->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE) ||
    (info->signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256))
  {
    return 0u;
  }

  packLE(p, RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, addr, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->uncompressed_size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, info->size, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  packLE(p, (uint32_t)RMF_U16_FILE_TYPE_FIXED, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_COMPRESSION_TYPE_ZLIB_DEFLATE, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, (uint32_t)RMF_U16_SIGNATURE_TYPE_ECDSA_P256, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  packLE(p, 0u, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(p, info->digest_data, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;
  memcpy(p, info->signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
  p += RMF_SIGNATURE_SIZE_ECDSA_P256;
  memcpy(p, info->name, (size_t)name_len);
  p += name_len;
  *p = 0u;

  return required_size;
}

static apx_size_t decode_publish_plain(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code)
{
  uint8_t const *p = begin + UINT32_SIZE;
  uint8_t const *nul;
  uint16_t raw_file_type;
  uint16_t raw_digest_type;

  if ((apx_size_t)(end - begin) <= RMF_FILE_INFO_HEADER_SIZE)
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  apx_es_rmf_file_info_init(info);
  info->address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  raw_file_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_digest_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(info->digest_data, p, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;

  if ((info->address > RMF_HIGH_ADDR_MAX) || !to_file_type(raw_file_type, &info->rmf_file_type) ||
    !to_digest_type(raw_digest_type, &info->digest_type))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  nul = bstr_find_byte(p, end, 0u);
  if ((nul == NULL) || (nul <= p) || ((nul != end) && ((nul + 1u) != end)))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  if (!copy_name_range(p, nul, info->name, APX_ES_MAX_FILE_NAME_LEN, error_code))
  {
    return 0u;
  }

  return (apx_size_t)(((nul < end) ? (nul + 1u) : nul) - begin);
}

static apx_size_t decode_publish_signed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code)
{
  uint8_t const *p = begin + UINT32_SIZE;
  uint8_t const *nul;
  uint16_t raw_file_type;
  uint16_t raw_sig_type;

  if ((apx_size_t)(end - begin) <= RMF_SIGNED_FILE_INFO_HEADER_SIZE)
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  apx_es_rmf_file_info_init(info);
  info->address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  raw_file_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_sig_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(info->digest_data, p, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;
  memcpy(info->signature_data, p, RMF_SIGNATURE_SIZE_ECDSA_P256);
  p += RMF_SIGNATURE_SIZE_ECDSA_P256;

  if ((info->address > RMF_HIGH_ADDR_MAX) || !to_file_type(raw_file_type, &info->rmf_file_type) ||
    !to_signature_type(raw_sig_type, &info->signature_type))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  if (info->signature_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
  {
    info->digest_type = RMF_DIGEST_TYPE_SHA256;
  }
  else
  {
    info->digest_type = RMF_DIGEST_TYPE_NONE;
    memset(info->digest_data, 0, RMF_SHA256_SIZE);
  }

  nul = bstr_find_byte(p, end, 0u);
  if ((nul == NULL) || (nul <= p) || ((nul != end) && ((nul + 1u) != end)))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }
  if (!copy_name_range(p, nul, info->name, APX_ES_MAX_FILE_NAME_LEN, error_code))
  {
    return 0u;
  }

  return (apx_size_t)(((nul < end) ? (nul + 1u) : nul) - begin);
}

static apx_size_t decode_publish_compressed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code)
{
  apx_size_t const buf_size = (apx_size_t)(end - begin);
  uint8_t const *p = begin + UINT32_SIZE;
  uint8_t const *nul;
  uint16_t raw_file_type;
  uint16_t raw_comp_type;
  uint16_t raw_digest_type;
  uint16_t reserved;

  if ((buf_size < (RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE + 2u)) || (buf_size > RMF_CMD_AREA_SIZE))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  nul = bstr_find_byte(begin + RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE, end, 0u);
  if ((nul == NULL) || (nul == end) || (nul == (begin + RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE)) ||
    ((nul + 1u) != end))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  apx_es_rmf_file_info_init(info);
  info->address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->uncompressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  raw_file_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_comp_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_digest_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  reserved = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(info->digest_data, p, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;

  if ((reserved != 0u) || (info->uncompressed_size == 0u) || (info->uncompressed_size > RMF_CMD_AREA_START_ADDRESS) ||
    (info->size == 0u) || (info->size > RMF_CMD_AREA_START_ADDRESS) || (info->address >= RMF_CMD_AREA_START_ADDRESS) ||
    (info->size > (RMF_CMD_AREA_START_ADDRESS - info->address)))
  {
    set_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  if (!to_file_type(raw_file_type, &info->rmf_file_type) || (info->rmf_file_type != RMF_FILE_TYPE_FIXED) ||
    !to_compression_type(raw_comp_type, &info->compression_type) ||
    (info->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE) ||
    !to_digest_type(raw_digest_type, &info->digest_type) ||
    ((info->digest_type != RMF_DIGEST_TYPE_NONE) && (info->digest_type != RMF_DIGEST_TYPE_SHA256)))
  {
    set_error(error_code, APX_UNSUPPORTED_ERROR);
    return 0u;
  }

  if (!copy_name_range(p, nul, info->name, APX_ES_MAX_FILE_NAME_LEN, error_code))
  {
    return 0u;
  }

  return buf_size;
}

static apx_size_t decode_publish_signed_compressed(
  uint8_t const *begin, uint8_t const *end, apx_es_rmf_file_info_t *info, apx_error_t *error_code)
{
  apx_size_t const buf_size = (apx_size_t)(end - begin);
  uint8_t const *p = begin + UINT32_SIZE;
  uint8_t const *nul;
  uint16_t raw_file_type;
  uint16_t raw_comp_type;
  uint16_t raw_sig_type;
  uint16_t reserved;

  if ((buf_size < (RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE + 2u)) || (buf_size > RMF_CMD_AREA_SIZE))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  nul = bstr_find_byte(begin + RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE, end, 0u);
  if ((nul == NULL) || (nul == end) || (nul == (begin + RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE)) ||
    ((nul + 1u) != end))
  {
    set_error(error_code, APX_INVALID_MSG_ERROR);
    return 0u;
  }

  apx_es_rmf_file_info_init(info);
  info->address = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->uncompressed_size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  info->size = unpackLE(p, (uint8_t)UINT32_SIZE);
  p += UINT32_SIZE;
  raw_file_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_comp_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  raw_sig_type = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  reserved = (uint16_t)unpackLE(p, (uint8_t)UINT16_SIZE);
  p += UINT16_SIZE;
  memcpy(info->digest_data, p, RMF_SHA256_SIZE);
  p += RMF_SHA256_SIZE;
  memcpy(info->signature_data, p, RMF_SIGNATURE_SIZE_ECDSA_P256);
  p += RMF_SIGNATURE_SIZE_ECDSA_P256;

  if ((reserved != 0u) || (info->uncompressed_size == 0u) || (info->uncompressed_size > RMF_CMD_AREA_START_ADDRESS) ||
    (info->size == 0u) || (info->size > RMF_CMD_AREA_START_ADDRESS) || (info->address >= RMF_CMD_AREA_START_ADDRESS) ||
    (info->size > (RMF_CMD_AREA_START_ADDRESS - info->address)))
  {
    set_error(error_code, APX_INVALID_ARGUMENT_ERROR);
    return 0u;
  }
  if (!to_file_type(raw_file_type, &info->rmf_file_type) || (info->rmf_file_type != RMF_FILE_TYPE_FIXED) ||
    !to_compression_type(raw_comp_type, &info->compression_type) ||
    (info->compression_type != RMF_COMPRESSION_TYPE_ZLIB_DEFLATE) ||
    !to_signature_type(raw_sig_type, &info->signature_type) || (info->signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256))
  {
    set_error(error_code, APX_UNSUPPORTED_ERROR);
    return 0u;
  }

  info->digest_type = RMF_DIGEST_TYPE_SHA256;

  if (!copy_name_range(p, nul, info->name, APX_ES_MAX_FILE_NAME_LEN, error_code))
  {
    return 0u;
  }

  return buf_size;
}
