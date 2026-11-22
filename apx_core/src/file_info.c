/*****************************************************************************
 * \file      file_info.c
 * \author    Conny Gustafsson
 * \date      2020-01-03
 * \brief     Disposable file info data structure
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/file_info.h"
#include "apx/util.h"
#include "bstr.h"
#include <assert.h>
#include <malloc.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t finalize_name(rmf_file_info_t *self, adt_error_t adt_result);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

rmf_file_info_t *rmf_file_info_make_empty(void)
{
  return rmf_file_info_new(RMF_INVALID_ADDRESS, 0u, NULL, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_NONE, NULL);
}

rmf_file_info_t *rmf_file_info_make_fixed(char const *name, uint32_t size, uint32_t address)
{
  return rmf_file_info_new(address, size, name, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_NONE, NULL);
}

rmf_file_info_t *rmf_file_info_make_stream(char const *name, uint32_t max_block_size, uint32_t address)
{
  return rmf_file_info_new(address, max_block_size, name, RMF_FILE_TYPE_STREAM, RMF_DIGEST_TYPE_NONE, NULL);
}

rmf_file_info_t *rmf_file_info_make_fixed_with_digest(
  char const *name, uint32_t size, uint32_t address, rmf_digest_type_t digest_type, uint8_t const *digest_data)
{
  return rmf_file_info_new(address, size, name, RMF_FILE_TYPE_FIXED, digest_type, digest_data);
}

rmf_file_info_t *rmf_file_info_make_fixed_with_signature(char const *name, uint32_t size, uint32_t address,
  uint8_t const *digest_data, rmf_signature_type_t signature_type, uint8_t const *signature_data)
{
  rmf_digest_type_t const digest_type =
    (signature_type == RMF_SIGNATURE_TYPE_ECDSA_P256) ? RMF_DIGEST_TYPE_SHA256 : RMF_DIGEST_TYPE_NONE;
  rmf_file_info_t *self = rmf_file_info_new(address, size, name, RMF_FILE_TYPE_FIXED, digest_type, digest_data);
  if (self != NULL)
  {
    apx_error_t rc = rmf_file_info_set_signature(self, signature_type, signature_data);
    if (rc != APX_NO_ERROR)
    {
      rmf_file_info_delete(self);
      self = NULL;
    }
  }
  return self;
}

rmf_file_info_t *rmf_file_info_make_compressed(char const *name, uint32_t compressed_size, uint32_t uncompressed_size,
  uint32_t address, rmf_digest_type_t digest_type, uint8_t const *digest_data)
{
  rmf_file_info_t *self =
    rmf_file_info_new(address, compressed_size, name, RMF_FILE_TYPE_FIXED, digest_type, digest_data);
  if (self != NULL)
  {
    rmf_file_info_set_compression(self, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, uncompressed_size);
  }
  return self;
}

rmf_file_info_t *rmf_file_info_make_signed_compressed(char const *name, uint32_t compressed_size,
  uint32_t uncompressed_size, uint32_t address, uint8_t const *digest_data, rmf_signature_type_t signature_type,
  uint8_t const *signature_data)
{
  rmf_digest_type_t const digest_type =
    (signature_type == RMF_SIGNATURE_TYPE_ECDSA_P256) ? RMF_DIGEST_TYPE_SHA256 : RMF_DIGEST_TYPE_NONE;
  rmf_file_info_t *self =
    rmf_file_info_new(address, compressed_size, name, RMF_FILE_TYPE_FIXED, digest_type, digest_data);
  if (self != NULL)
  {
    apx_error_t rc = rmf_file_info_set_signature(self, signature_type, signature_data);
    if (rc != APX_NO_ERROR)
    {
      rmf_file_info_delete(self);
      return NULL;
    }
    rmf_file_info_set_compression(self, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, uncompressed_size);
  }
  return self;
}

apx_error_t rmf_file_info_create(rmf_file_info_t *self, uint32_t address, uint32_t size, const char *name,
  rmf_file_type_t file_type, rmf_digest_type_t digest_type, const uint8_t *digest_data)
{
  if (self != NULL)
  {
    self->address = address;
    self->size = size;
    self->uncompressed_size = 0u;
    self->rmf_file_type = file_type;
    self->digest_type = digest_type;
    self->signature_type = RMF_SIGNATURE_TYPE_NONE;
    memset(&self->signature_data[0], 0, sizeof(self->signature_data));
    self->compression_type = RMF_COMPRESSION_TYPE_NONE;
    adt_str_create(&self->name);
    apx_error_t rc = rmf_file_info_set_name(self, name);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    return rmf_file_info_set_digest_data(self, digest_type, digest_data);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t rmf_file_info_create_copy(rmf_file_info_t *self, rmf_file_info_t const *other)
{
  if ((self != NULL) && (other != NULL))
  {
    adt_str_create(&self->name);
    return rmf_file_info_assign(self, other);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void rmf_file_info_destroy(rmf_file_info_t *self)
{
  if (self != NULL)
  {
    adt_str_destroy(&self->name);
  }
}

rmf_file_info_t *rmf_file_info_new(uint32_t address, uint32_t size, const char *name, rmf_file_type_t file_type,
  rmf_digest_type_t digest_type, const uint8_t *digest_data)
{
  rmf_file_info_t *self = (rmf_file_info_t *)malloc(sizeof(rmf_file_info_t));
  if (self != NULL)
  {
    apx_error_t rc = rmf_file_info_create(self, address, size, name, file_type, digest_type, digest_data);
    if (rc != APX_NO_ERROR)
    {
      free(self);
      self = NULL;
    }
  }
  return self;
}

void rmf_file_info_delete(rmf_file_info_t *self)
{
  if (self != NULL)
  {
    rmf_file_info_destroy(self);
    free(self);
  }
}

void rmf_file_info_vdelete(void *arg) { rmf_file_info_delete((rmf_file_info_t *)arg); }

const char *rmf_file_info_name(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return (const char *)adt_str_data(&self->name);
  }
  return NULL;
}

uint32_t rmf_file_info_address(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->address;
  }
  return RMF_INVALID_ADDRESS;
}

uint32_t rmf_file_info_size(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->size;
  }
  return 0u;
}

rmf_file_type_t rmf_file_info_rmf_file_type(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->rmf_file_type;
  }
  return RMF_FILE_TYPE_FIXED;
}

rmf_digest_type_t rmf_file_info_digest_type(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->digest_type;
  }
  return RMF_DIGEST_TYPE_NONE;
}

uint8_t const *rmf_file_info_digest_data(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return &self->digest_data[0];
  }
  return NULL;
}

rmf_signature_type_t rmf_file_info_signature_type(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->signature_type;
  }
  return RMF_SIGNATURE_TYPE_NONE;
}

uint8_t const *rmf_file_info_signature_data(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return &self->signature_data[0];
  }
  return NULL;
}

bool rmf_file_info_is_signed(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->signature_type != RMF_SIGNATURE_TYPE_NONE;
  }
  return false;
}

bool rmf_file_info_is_compressed(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->compression_type != RMF_COMPRESSION_TYPE_NONE;
  }
  return false;
}

uint32_t rmf_file_info_uncompressed_size(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->uncompressed_size;
  }
  return 0u;
}

rmf_compression_type_t rmf_file_info_compression_type(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->compression_type;
  }
  return RMF_COMPRESSION_TYPE_NONE;
}

void rmf_file_info_set_compression(
  rmf_file_info_t *self, rmf_compression_type_t compression_type, uint32_t uncompressed_size)
{
  if (self != NULL)
  {
    self->compression_type = compression_type;
    self->uncompressed_size = uncompressed_size;
  }
}

apx_error_t rmf_file_info_assign(rmf_file_info_t *self, const rmf_file_info_t *other)
{
  if ((self != NULL) && (other != NULL))
  {
    apx_error_t rc;
    self->address = other->address;
    self->size = other->size;
    self->uncompressed_size = other->uncompressed_size;
    self->rmf_file_type = other->rmf_file_type;
    self->digest_type = other->digest_type;
    self->signature_type = other->signature_type;
    memcpy(&self->signature_data[0], &other->signature_data[0], sizeof(self->signature_data));
    self->compression_type = other->compression_type;
    rc = rmf_file_info_set_name_str(self, &other->name);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    return rmf_file_info_set_digest_data(self, other->digest_type, &other->digest_data[0]);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

rmf_file_info_t *rmf_file_info_clone(const rmf_file_info_t *other)
{
  if (other != NULL)
  {
    rmf_file_info_t *self = (rmf_file_info_t *)malloc(sizeof(rmf_file_info_t));
    if (self != NULL)
    {
      apx_error_t rc = rmf_file_info_create_copy(self, other);
      if (rc != APX_NO_ERROR)
      {
        free(self);
        self = NULL;
      }
    }
    return self;
  }
  return NULL;
}

void rmf_file_info_set_address(rmf_file_info_t *self, uint32_t address)
{
  if (self != NULL)
  {
    self->address = address;
  }
}

bool rmf_file_info_is_remote_address(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return ((self->address != RMF_INVALID_ADDRESS) && ((self->address & RMF_REMOTE_ADDRESS_BIT) != 0u));
  }
  return false;
}

bool rmf_file_info_name_ends_with(rmf_file_info_t const *self, const char *suffix)
{
  if ((self != NULL) && (suffix != NULL))
  {
    int32_t raw_len = adt_str_size(&self->name);
    if (raw_len > 0)
    {
      size_t str_len = (size_t)raw_len;
      size_t suffix_len = strlen(suffix);
      const char *name = rmf_file_info_name(self);
      return (str_len >= suffix_len) && (name != NULL) && (strcmp(name + (str_len - suffix_len), suffix) == 0);
    }
  }
  return false;
}

char *rmf_file_info_base_name(rmf_file_info_t const *self)
{
  if ((self != NULL))
  {
    char const *name = rmf_file_info_name(self);
    char *dot = strchr(name, '.');
    if (dot != NULL)
    {
      return bstr_make_cstr((const uint8_t *)name, (const uint8_t *)dot);
    }
  }
  return NULL;
}

void rmf_file_info_copy_base_name(rmf_file_info_t const *self, char *dest, uint32_t max_dest_len)
{
  if ((self != NULL) && (max_dest_len > 1))
  {
    char const *name = rmf_file_info_name(self);
    char *dot = strchr(name, '.');
    if (dot != NULL)
    {
      uint32_t len = (uint32_t)(dot - name);
      if (max_dest_len < len)
      {
        strncpy(dest, name, max_dest_len - 1);
        dest[max_dest_len - 1] = '\0';
      }
      else
      {
        strncpy(dest, name, len);
        dest[len] = '\0';
      }
    }
  }
}

uint32_t rmf_file_info_address_without_flags(rmf_file_info_t const *self)
{
  if (self != NULL)
  {
    return self->address & APX_ADDRESS_MASK_INTERNAL;
  }
  return RMF_INVALID_ADDRESS;
}

bool rmf_file_info_address_in_range(rmf_file_info_t const *self, uint32_t address)
{
  if (self != NULL)
  {
    uint32_t address_without_flags = self->address & APX_ADDRESS_MASK_INTERNAL;
    return ((address_without_flags <= address) && (address < (address_without_flags + self->size)));
  }
  return false;
}

apx_error_t rmf_file_info_set_digest_data(
  rmf_file_info_t *self, rmf_digest_type_t digest_type, const uint8_t *digest_data)
{
  if (self != NULL)
  {
    if (digest_type != RMF_DIGEST_TYPE_NONE)
    {
      if (digest_data == NULL)
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
      size_t size = (digest_type == RMF_DIGEST_TYPE_SHA1) ? RMF_SHA1_SIZE : RMF_SHA256_SIZE;
      memcpy(&self->digest_data[0], digest_data, size);
    }
    else
    {
      memset(&self->digest_data[0], 0, sizeof(self->digest_data));
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t rmf_file_info_set_signature(
  rmf_file_info_t *self, rmf_signature_type_t signature_type, const uint8_t *signature_data)
{
  if (self != NULL)
  {
    if (signature_type == RMF_SIGNATURE_TYPE_NONE)
    {
      self->signature_type = RMF_SIGNATURE_TYPE_NONE;
      memset(&self->signature_data[0], 0, sizeof(self->signature_data));
      return APX_NO_ERROR;
    }
    else if (signature_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
    {
      if (signature_data == NULL)
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
      self->signature_type = signature_type;
      memcpy(&self->signature_data[0], signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
      return APX_NO_ERROR;
    }
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t rmf_file_info_set_name(rmf_file_info_t *self, const char *name)
{
  if (self != NULL)
  {
    adt_error_t result;
    if (name != NULL)
    {
      result = adt_str_set_cstr(&self->name, name);
    }
    else
    {
      result = adt_str_set_cstr(&self->name, "");
    }
    return finalize_name(self, result);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t rmf_file_info_set_name_bstr(rmf_file_info_t *self, const uint8_t *begin, const uint8_t *end)
{
  if ((self != NULL) && (begin != NULL) && (end != NULL) && (end >= begin))
  {
    adt_error_t result = adt_str_set_bstr(&self->name, begin, end);
    return finalize_name(self, result);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t rmf_file_info_set_name_str(rmf_file_info_t *self, const adt_str_t *name)
{
  if ((self != NULL) && (name != NULL))
  {
    adt_error_t result = adt_str_set(&self->name, name);
    return finalize_name(self, result);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static apx_error_t finalize_name(rmf_file_info_t *self, adt_error_t adt_result)
{
  if (adt_result != ADT_NO_ERROR)
  {
    return convert_from_adt_to_apx_error(adt_result);
  }
  // Ensure the internal buffer is null-terminated once during creation/assignment
  // so that concurrent readers calling rmf_file_info_name() can safely access
  // adt_str_data() without mutating the string or triggering data races.
  (void)adt_str_cstr(&self->name);
  return APX_NO_ERROR;
}
