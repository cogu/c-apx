/*****************************************************************************
 * \file      file.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap APX-ES static virtual file descriptor
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/file.h"
#include "bstr.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static bool has_suffix(char const *str, size_t str_len, char const *suffix, size_t suffix_len);
static apx_error_t init_common(apx_es_file_t *self, char const *name, uint32_t size, bool is_remote);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_file_type_t apx_es_file_classify_name(char const *name)
{
  size_t len;

  if (name == NULL)
  {
    return APX_UNKNOWN_FILE_TYPE;
  }

  len = bstr_strlen(name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  if (has_suffix(name, len, APX_DEFINITION_FILE_EXT, sizeof(APX_DEFINITION_FILE_EXT) - 1u))
  {
    return APX_DEFINITION_FILE_TYPE;
  }
  if (has_suffix(name, len, APX_PROVIDE_PORT_DATA_EXT, sizeof(APX_PROVIDE_PORT_DATA_EXT) - 1u))
  {
    return APX_PROVIDE_PORT_DATA_FILE_TYPE;
  }
  if (has_suffix(name, len, APX_REQUIRE_PORT_DATA_EXT, sizeof(APX_REQUIRE_PORT_DATA_EXT) - 1u))
  {
    return APX_REQUIRE_PORT_DATA_FILE_TYPE;
  }
  if (has_suffix(name, len, APX_PROVIDE_PORT_COUNT_EXT, sizeof(APX_PROVIDE_PORT_COUNT_EXT) - 1u))
  {
    return APX_PROVIDE_PORT_COUNT_FILE_TYPE;
  }
  if (has_suffix(name, len, APX_REQUIRE_PORT_COUNT_EXT, sizeof(APX_REQUIRE_PORT_COUNT_EXT) - 1u))
  {
    return APX_REQUIRE_PORT_COUNT_FILE_TYPE;
  }

  return APX_UNKNOWN_FILE_TYPE;
}

apx_error_t apx_es_file_create_local_const(
  apx_es_file_t *self, char const *name, uint8_t const *const_data, uint32_t size)
{
  apx_error_t rc;

  if ((size > 0u) && (const_data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  rc = init_common(self, name, size, false);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  self->const_data = const_data;
  self->data_cap = size;
  return APX_NO_ERROR;
}

apx_error_t apx_es_file_create_local_ram(apx_es_file_t *self, char const *name, uint8_t *ram_data, uint32_t size)
{
  apx_error_t rc;

  rc = init_common(self, name, size, false);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  self->ram_data = ram_data;
  self->data_cap = (ram_data != NULL) ? size : 0u;
  return APX_NO_ERROR;
}

apx_error_t apx_es_file_create_remote(
  apx_es_file_t *self, char const *name, uint8_t *ram_data, uint32_t expected_size, uint32_t data_cap)
{
  apx_error_t rc;

  if ((ram_data == NULL) && (data_cap != 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((ram_data != NULL) && (expected_size > data_cap))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  rc = init_common(self, name, expected_size, true);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  self->ram_data = ram_data;
  self->data_cap = data_cap;
  return APX_NO_ERROR;
}

apx_error_t apx_es_file_set_digest(apx_es_file_t *self, rmf_digest_type_t digest_type, uint8_t const *digest_data)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  switch (digest_type)
  {
  case RMF_DIGEST_TYPE_NONE:
    self->info.digest_type = RMF_DIGEST_TYPE_NONE;
    memset(self->info.digest_data, 0, RMF_SHA256_SIZE);
    return APX_NO_ERROR;
  case RMF_DIGEST_TYPE_SHA1:
    if (digest_data == NULL)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    self->info.digest_type = RMF_DIGEST_TYPE_SHA1;
    memcpy(self->info.digest_data, digest_data, RMF_SHA1_SIZE);
    memset(self->info.digest_data + RMF_SHA1_SIZE, 0, RMF_SHA256_SIZE - RMF_SHA1_SIZE);
    return APX_NO_ERROR;
  case RMF_DIGEST_TYPE_SHA256:
    if (digest_data == NULL)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    self->info.digest_type = RMF_DIGEST_TYPE_SHA256;
    memcpy(self->info.digest_data, digest_data, RMF_SHA256_SIZE);
    return APX_NO_ERROR;
  default:
    return APX_UNSUPPORTED_ERROR;
  }
}

apx_error_t apx_es_file_set_signature(
  apx_es_file_t *self, rmf_signature_type_t signature_type, uint8_t const *signature_data)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  switch (signature_type)
  {
  case RMF_SIGNATURE_TYPE_NONE:
    self->info.signature_type = RMF_SIGNATURE_TYPE_NONE;
    memset(self->info.signature_data, 0, RMF_SIGNATURE_SIZE_ECDSA_P256);
    return APX_NO_ERROR;
  case RMF_SIGNATURE_TYPE_ECDSA_P256:
    if (signature_data == NULL)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    self->info.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
    memcpy(self->info.signature_data, signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
    return APX_NO_ERROR;
  default:
    return APX_UNSUPPORTED_ERROR;
  }
}

apx_error_t apx_es_file_set_compression(
  apx_es_file_t *self, rmf_compression_type_t compression_type, uint32_t uncompressed_size)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  switch (compression_type)
  {
  case RMF_COMPRESSION_TYPE_NONE:
    self->info.compression_type = RMF_COMPRESSION_TYPE_NONE;
    self->info.uncompressed_size = 0u;
    return APX_NO_ERROR;
  case RMF_COMPRESSION_TYPE_ZLIB_DEFLATE:
    if ((uncompressed_size == 0u) || (uncompressed_size > RMF_CMD_AREA_START_ADDRESS))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    self->info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    self->info.uncompressed_size = uncompressed_size;
    return APX_NO_ERROR;
  default:
    return APX_UNSUPPORTED_ERROR;
  }
}

void apx_es_file_set_handlers(apx_es_file_t *self, void *cb_arg, apx_es_file_open_close_fn on_open,
  apx_es_file_open_close_fn on_close, apx_es_file_write_fn on_write, apx_es_file_read_fn on_read)
{
  if (self != NULL)
  {
    self->cb_arg = cb_arg;
    self->on_open = on_open;
    self->on_close = on_close;
    self->on_write = on_write;
    self->on_read = on_read;
  }
}

apx_error_t apx_es_file_read(apx_es_file_t *self, uint32_t offset, uint8_t *dest, uint32_t len)
{
  if ((self == NULL) || ((len > 0u) && (dest == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (len == 0u)
  {
    return APX_NO_ERROR;
  }
  if ((offset > self->info.size) || (len > (self->info.size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }
  if (self->on_read != NULL)
  {
    return self->on_read(self->cb_arg, self, offset, dest, len);
  }
  if (self->const_data != NULL)
  {
    if ((offset > self->data_cap) || (len > (self->data_cap - offset)))
    {
      return APX_BUFFER_BOUNDARY_ERROR;
    }
    memcpy(dest, self->const_data + offset, (size_t)len);
    return APX_NO_ERROR;
  }
  if (self->ram_data != NULL)
  {
    if ((offset > self->data_cap) || (len > (self->data_cap - offset)))
    {
      return APX_BUFFER_BOUNDARY_ERROR;
    }
    memcpy(dest, self->ram_data + offset, (size_t)len);
    return APX_NO_ERROR;
  }

  return APX_MISSING_BUFFER_ERROR;
}

uint32_t apx_es_file_get_address_without_flags(apx_es_file_t const *self)
{
  if (self == NULL)
  {
    return RMF_INVALID_ADDRESS;
  }
  return self->info.address & RMF_ADDRESS_MASK_INTERNAL;
}

uint32_t apx_es_file_get_end_address_without_flags(apx_es_file_t const *self)
{
  uint32_t start;

  if (self == NULL)
  {
    return RMF_INVALID_ADDRESS;
  }
  start = self->info.address & RMF_ADDRESS_MASK_INTERNAL;
  if (start == RMF_INVALID_ADDRESS)
  {
    return RMF_INVALID_ADDRESS;
  }
  return start + self->info.size;
}

bool apx_es_file_address_in_range(apx_es_file_t const *self, uint32_t address)
{
  uint32_t start;
  uint32_t masked;

  if (self == NULL)
  {
    return false;
  }
  start = self->info.address & RMF_ADDRESS_MASK_INTERNAL;
  masked = address & RMF_ADDRESS_MASK_INTERNAL;
  if ((start == RMF_INVALID_ADDRESS) || (masked == RMF_INVALID_ADDRESS))
  {
    return false;
  }
  if (self->info.size == 0u)
  {
    return masked == start;
  }
  return (masked >= start) && ((masked - start) < self->info.size);
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static bool has_suffix(char const *str, size_t str_len, char const *suffix, size_t suffix_len)
{
  if (str_len <= suffix_len)
  {
    return false;
  }
  return memcmp(str + (str_len - suffix_len), suffix, suffix_len) == 0;
}

static apx_error_t init_common(apx_es_file_t *self, char const *name, uint32_t size, bool is_remote)
{
  size_t name_len;

  if ((self == NULL) || (name == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (size > APX_MAX_FILE_SIZE)
  {
    return APX_FILE_TOO_LARGE_ERROR;
  }

  name_len = bstr_strlen(name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  if (name_len == 0u)
  {
    return APX_NAME_MISSING_ERROR;
  }
  if (name_len > APX_ES_MAX_FILE_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }

  memset(self, 0, sizeof(*self));
  apx_es_rmf_file_info_init(&self->info);
  memcpy(self->info.name, name, name_len);
  self->info.name[name_len] = '\0';
  self->info.size = size;
  self->apx_file_type = apx_es_file_classify_name(self->info.name);
  self->is_remote = is_remote;
  self->is_open = false;
  self->has_first_write = false;

  return APX_NO_ERROR;
}
