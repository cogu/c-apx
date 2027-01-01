/*****************************************************************************
 * \file      node.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap APX-ES static node runtime and apx/static_node.h facade
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/node.h"
#include "bstr.h"
#include "pack.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define MAX_NODE_FILE_EXTENSION_LEN 5u /* ".cout" */

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t validate_node_name(char const *name);
static apx_error_t validate_definition_fields(apx_static_node_desc_t const *desc);
static apx_error_t validate_port_fields(apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers);
static apx_error_t build_file_name(char *dest, size_t dest_cap, char const *base_name, char const *ext);
static apx_error_t on_out_file_read(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t *dest, uint32_t len);
static apx_error_t on_in_file_write(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len);
static apx_error_t on_cout_file_write(
  void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len);
static apx_error_t on_cin_file_write(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len);
static apx_error_t dispatch_require_write(apx_es_node_t *self, uint32_t offset, uint8_t const *data, apx_size_t size);
static apx_error_t apply_port_count_write(apx_es_node_t *self, apx_port_count_t *count_buf, apx_size_t num_ports_total,
  apx_static_port_count_written_func_t *cb, uint32_t offset, uint8_t const *src, uint32_t len);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS: apx/static_node.h COMPATIBILITY FACADE
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_static_node_validate_desc(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers)
{
  apx_error_t rc;

  if (desc == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  rc = validate_node_name(desc->name);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if ((desc->major_version != 1) || ((desc->minor_version != 2) && (desc->minor_version != 3)))
  {
    return APX_VERSION_ERROR;
  }
  if ((desc->signature_type != RMF_SIGNATURE_TYPE_NONE) && (desc->signature_type != RMF_SIGNATURE_TYPE_ECDSA_P256))
  {
    return APX_UNSUPPORTED_ERROR;
  }
  rc = validate_definition_fields(desc);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return validate_port_fields(desc, handlers);
}

int32_t apx_static_partition_find_u16(uint16_t const *offsets, uint32_t num_segments, uint16_t offset)
{
  int32_t left;
  int32_t right;
  int32_t result = -1;

  if ((offsets == NULL) || (num_segments == 0u) || (offset >= offsets[num_segments]))
  {
    return -1;
  }
  left = 0;
  right = (int32_t)num_segments - 1;
  while (left <= right)
  {
    int32_t const mid = left + ((right - left) / 2);
    if (offsets[mid] <= offset)
    {
      result = mid;
      left = mid + 1;
    }
    else
    {
      right = mid - 1;
    }
  }
  return result;
}

int32_t apx_static_partition_find_u32(uint32_t const *offsets, uint32_t num_segments, uint32_t offset)
{
  int32_t left;
  int32_t right;
  int32_t result = -1;

  if ((offsets == NULL) || (num_segments == 0u) || (offset >= offsets[num_segments]))
  {
    return -1;
  }
  left = 0;
  right = (int32_t)num_segments - 1;
  while (left <= right)
  {
    int32_t const mid = left + ((right - left) / 2);
    if (offsets[mid] <= offset)
    {
      result = mid;
      left = mid + 1;
    }
    else
    {
      right = mid - 1;
    }
  }
  return result;
}

apx_error_t apx_static_node_read_require_data(
  struct apx_node_instance_tag const *self, apx_size_t offset, uint8_t *dest, apx_size_t size)
{
  apx_es_node_t const *node = (apx_es_node_t const *)self;

  if ((node == NULL) || (node->desc == NULL) || ((dest == NULL) && (size > 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (size == 0u)
  {
    return APX_NO_ERROR;
  }
  if ((node->buffers.require_data == NULL) || (offset > node->desc->require_data_size) ||
    (size > (node->desc->require_data_size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  apx_es_lock_acquire(node->lock);
  memcpy(dest, node->buffers.require_data + offset, (size_t)size);
  apx_es_lock_release(node->lock);

  return APX_NO_ERROR;
}

apx_error_t apx_static_node_write_provide_data(
  struct apx_node_instance_tag *self, apx_size_t offset, uint8_t const *src, apx_size_t size)
{
  apx_es_node_t *node = (apx_es_node_t *)self;

  if ((node == NULL) || (node->desc == NULL) || ((src == NULL) && (size > 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (size == 0u)
  {
    return APX_NO_ERROR;
  }
  if ((node->buffers.provide_data == NULL) || (offset > node->desc->provide_data_size) ||
    (size > (node->desc->provide_data_size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  apx_es_lock_acquire(node->lock);
  memcpy(node->buffers.provide_data + offset, src, (size_t)size);
  apx_es_lock_release(node->lock);

  if ((node->file_manager != NULL) && node->has_out_file)
  {
    return apx_es_file_manager_write_local_file(node->file_manager, &node->out_file, offset, size);
  }

  return APX_NO_ERROR;
}

bool apx_static_node_is_connected(struct apx_node_instance_tag const *self)
{
  apx_es_node_t const *node = (apx_es_node_t const *)self;
  bool connected;

  if (node == NULL)
  {
    return false;
  }

  apx_es_lock_acquire(node->lock);
  connected = node->is_connected;
  apx_es_lock_release(node->lock);

  return connected;
}

apx_port_count_t apx_static_node_get_provide_port_connection_count(
  struct apx_node_instance_tag const *self, apx_port_id_t port_id)
{
  apx_es_node_t const *node = (apx_es_node_t const *)self;
  apx_port_count_t count = 0u;

  if ((node == NULL) || (node->desc == NULL) || (node->buffers.provide_counts == NULL) ||
    (port_id >= node->desc->num_provide_ports))
  {
    return 0u;
  }

  apx_es_lock_acquire(node->lock);
  count = node->buffers.provide_counts[port_id];
  apx_es_lock_release(node->lock);

  return count;
}

apx_port_count_t apx_static_node_get_require_port_connection_count(
  struct apx_node_instance_tag const *self, apx_port_id_t port_id)
{
  apx_es_node_t const *node = (apx_es_node_t const *)self;
  apx_port_count_t count = 0u;

  if ((node == NULL) || (node->desc == NULL) || (node->buffers.require_counts == NULL) ||
    (port_id >= node->desc->num_require_ports))
  {
    return 0u;
  }

  apx_es_lock_acquire(node->lock);
  count = node->buffers.require_counts[port_id];
  apx_es_lock_release(node->lock);

  return count;
}

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS: NATIVE APX-ES NODE API
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_es_node_init(apx_es_node_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_es_node_buffers_t const *buffers, apx_es_file_manager_t *file_manager,
  apx_es_lock_t const *lock)
{
  apx_error_t rc;
  char name_buf[APX_ES_MAX_FILE_NAME_LEN + 1u];

  if ((self == NULL) || (desc == NULL) || (buffers == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  rc = apx_static_node_validate_desc(desc, handlers);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  /* Validate caller-provided RAM buffers */
  if (desc->provide_data_size > 0u)
  {
    if (buffers->provide_data == NULL)
    {
      return APX_MISSING_BUFFER_ERROR;
    }
    if (buffers->provide_data_cap < desc->provide_data_size)
    {
      return APX_BUFFER_BOUNDARY_ERROR;
    }
  }
  if (desc->require_data_size > 0u)
  {
    if (buffers->require_data == NULL)
    {
      return APX_MISSING_BUFFER_ERROR;
    }
    if (buffers->require_data_cap < desc->require_data_size)
    {
      return APX_BUFFER_BOUNDARY_ERROR;
    }
  }
  if ((buffers->provide_counts == NULL) && (buffers->provide_counts_cap != 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((buffers->provide_counts != NULL) && (desc->num_provide_ports > 0u) &&
    (buffers->provide_counts_cap < desc->num_provide_ports))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }
  if ((buffers->require_counts == NULL) && (buffers->require_counts_cap != 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((buffers->require_counts != NULL) && (desc->num_require_ports > 0u) &&
    (buffers->require_counts_cap < desc->num_require_ports))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  memset(self, 0, sizeof(*self));
  self->desc = desc;
  self->file_manager = file_manager;
  self->lock = lock;
  self->buffers = *buffers;
  if (handlers != NULL)
  {
    self->handlers = *handlers;
  }

  /* Populate init values before link opens (two-phase AUTOSAR startup safety) */
  if (desc->provide_data_size > 0u)
  {
    if (desc->provide_init_data != NULL)
    {
      memcpy(self->buffers.provide_data, desc->provide_init_data, (size_t)desc->provide_data_size);
    }
    else
    {
      memset(self->buffers.provide_data, 0, (size_t)desc->provide_data_size);
    }
  }
  if (desc->require_data_size > 0u)
  {
    if (desc->require_init_data != NULL)
    {
      memcpy(self->buffers.require_data, desc->require_init_data, (size_t)desc->require_data_size);
    }
    else
    {
      memset(self->buffers.require_data, 0, (size_t)desc->require_data_size);
    }
  }
  if ((self->buffers.provide_counts != NULL) && (desc->num_provide_ports > 0u))
  {
    memset(self->buffers.provide_counts, 0, (size_t)desc->num_provide_ports * sizeof(apx_port_count_t));
  }
  if ((self->buffers.require_counts != NULL) && (desc->num_require_ports > 0u))
  {
    memset(self->buffers.require_counts, 0, (size_t)desc->num_require_ports * sizeof(apx_port_count_t));
  }

  /* 1. Local .apx definition file (ROM const, plain or pre-compressed + optional SHA-256 / ECDSA P-256) */
  rc = build_file_name(name_buf, sizeof(name_buf), desc->name, APX_DEFINITION_FILE_EXT);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (desc->compressed_definition_data != NULL)
  {
    uint32_t const uncompressed_len =
      (desc->uncompressed_definition_size > 0u) ? desc->uncompressed_definition_size : desc->definition_size;
    rc = apx_es_file_create_local_const(
      &self->def_file, name_buf, desc->compressed_definition_data, desc->compressed_definition_size);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    rc = apx_es_file_set_compression(&self->def_file, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, uncompressed_len);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  else
  {
    rc = apx_es_file_create_local_const(&self->def_file, name_buf, desc->definition_data, desc->definition_size);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  if (desc->has_definition_sha256)
  {
    rc = apx_es_file_set_digest(&self->def_file, RMF_DIGEST_TYPE_SHA256, desc->definition_sha256);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  if (desc->signature_type != RMF_SIGNATURE_TYPE_NONE)
  {
    rc = apx_es_file_set_signature(&self->def_file, desc->signature_type, desc->signature_data);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }

  /* 2. Local .out provide-data file */
  if (desc->provide_data_size > 0u)
  {
    rc = build_file_name(name_buf, sizeof(name_buf), desc->name, APX_PROVIDE_PORT_DATA_EXT);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    rc = apx_es_file_create_local_ram(&self->out_file, name_buf, self->buffers.provide_data, desc->provide_data_size);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    apx_es_file_set_handlers(&self->out_file, self, NULL, NULL, NULL, on_out_file_read);
    self->has_out_file = true;
  }

  /* 3. Remote .in require-data file */
  if (desc->require_data_size > 0u)
  {
    rc = build_file_name(name_buf, sizeof(name_buf), desc->name, APX_REQUIRE_PORT_DATA_EXT);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    rc = apx_es_file_create_remote(&self->in_file, name_buf, NULL, desc->require_data_size, 0u);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    apx_es_file_set_handlers(&self->in_file, self, NULL, NULL, on_in_file_write, NULL);
    self->has_in_file = true;
  }

  /* 4. Remote .cout provide-port connection-count file (APX/1.3) */
  if ((desc->minor_version >= 3) && (desc->num_provide_ports > 0u) && (self->buffers.provide_counts != NULL))
  {
    uint32_t const cout_bytes = desc->num_provide_ports * (uint32_t)sizeof(apx_port_count_t);
    rc = build_file_name(name_buf, sizeof(name_buf), desc->name, APX_PROVIDE_PORT_COUNT_EXT);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    rc = apx_es_file_create_remote(&self->cout_file, name_buf, NULL, cout_bytes, 0u);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    apx_es_file_set_handlers(&self->cout_file, self, NULL, NULL, on_cout_file_write, NULL);
    self->has_cout_file = true;
  }

  /* 5. Remote .cin require-port connection-count file (APX/1.3) */
  if ((desc->minor_version >= 3) && (desc->num_require_ports > 0u) && (self->buffers.require_counts != NULL))
  {
    uint32_t const cin_bytes = desc->num_require_ports * (uint32_t)sizeof(apx_port_count_t);
    rc = build_file_name(name_buf, sizeof(name_buf), desc->name, APX_REQUIRE_PORT_COUNT_EXT);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    rc = apx_es_file_create_remote(&self->cin_file, name_buf, NULL, cin_bytes, 0u);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
    apx_es_file_set_handlers(&self->cin_file, self, NULL, NULL, on_cin_file_write, NULL);
    self->has_cin_file = true;
  }

  return APX_NO_ERROR;
}

apx_error_t apx_es_node_attach_files(apx_es_node_t *self, apx_es_file_manager_t *file_manager)
{
  apx_error_t rc;

  if ((self == NULL) || (file_manager == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  self->file_manager = file_manager;

  rc = apx_es_file_manager_attach_local_file(file_manager, &self->def_file);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (self->has_out_file)
  {
    rc = apx_es_file_manager_attach_local_file(file_manager, &self->out_file);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  if (self->has_in_file)
  {
    rc = apx_es_file_manager_request_remote_file(file_manager, &self->in_file);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  if (self->has_cout_file)
  {
    rc = apx_es_file_manager_request_remote_file(file_manager, &self->cout_file);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
  if (self->has_cin_file)
  {
    rc = apx_es_file_manager_request_remote_file(file_manager, &self->cin_file);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }

  return APX_NO_ERROR;
}

void apx_es_node_on_connected(apx_es_node_t *self)
{
  if (self != NULL)
  {
    apx_es_lock_acquire(self->lock);
    self->is_connected = true;
    apx_es_lock_release(self->lock);
  }
}

void apx_es_node_on_disconnected(apx_es_node_t *self)
{
  apx_size_t i;

  if ((self == NULL) || (self->desc == NULL))
  {
    return;
  }

  apx_es_lock_acquire(self->lock);
  self->is_connected = false;
  apx_es_lock_release(self->lock);

  /* Reset .cout counts to 0 and notify outside lock */
  if (self->has_cout_file && (self->buffers.provide_counts != NULL))
  {
    for (i = 0u; i < self->desc->num_provide_ports; i++)
    {
      apx_port_count_t prev;
      apx_es_lock_acquire(self->lock);
      prev = self->buffers.provide_counts[i];
      self->buffers.provide_counts[i] = 0u;
      apx_es_lock_release(self->lock);
      if ((prev != 0u) && (self->handlers.on_provide_port_count_written != NULL))
      {
        self->handlers.on_provide_port_count_written(self->handlers.arg, (apx_port_id_t)i, 1u);
      }
    }
  }

  /* Reset .cin counts to 0 and notify outside lock */
  if (self->has_cin_file && (self->buffers.require_counts != NULL))
  {
    for (i = 0u; i < self->desc->num_require_ports; i++)
    {
      apx_port_count_t prev;
      apx_es_lock_acquire(self->lock);
      prev = self->buffers.require_counts[i];
      self->buffers.require_counts[i] = 0u;
      apx_es_lock_release(self->lock);
      if ((prev != 0u) && (self->handlers.on_require_port_count_written != NULL))
      {
        self->handlers.on_require_port_count_written(self->handlers.arg, (apx_port_id_t)i, 1u);
      }
    }
  }
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static apx_error_t validate_node_name(char const *name)
{
  size_t len;
  size_t i;

  if ((name == NULL) || (name[0] == '\0'))
  {
    return APX_NAME_MISSING_ERROR;
  }
  len = bstr_strlen(name, APX_ES_MAX_FILE_NAME_LEN + 1u);
  if ((len + MAX_NODE_FILE_EXTENSION_LEN) > APX_ES_MAX_FILE_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  for (i = 0u; i < len; ++i)
  {
    unsigned char const ch = (unsigned char)name[i];
    bool const is_alpha = ((ch >= (unsigned char)'A') && (ch <= (unsigned char)'Z')) ||
      ((ch >= (unsigned char)'a') && (ch <= (unsigned char)'z'));
    bool const is_digit = (ch >= (unsigned char)'0') && (ch <= (unsigned char)'9');
    if (!is_alpha && !is_digit && (ch != (unsigned char)'_') && (ch != (unsigned char)'-'))
    {
      return APX_INVALID_NAME_ERROR;
    }
  }
  return APX_NO_ERROR;
}

static apx_error_t validate_definition_fields(apx_static_node_desc_t const *desc)
{
  bool const has_raw_ptr = (desc->definition_data != NULL);
  bool const has_raw_len = (desc->definition_size > 0u);
  bool const has_comp_ptr = (desc->compressed_definition_data != NULL);
  bool const has_comp_len = (desc->compressed_definition_size > 0u);

  if ((has_raw_ptr != has_raw_len) || (has_comp_ptr != has_comp_len) || (!has_raw_ptr && !has_comp_ptr))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (has_raw_ptr && (desc->definition_size > APX_MAX_FILE_SIZE))
  {
    return APX_FILE_TOO_LARGE_ERROR;
  }
  if (has_comp_ptr)
  {
    if (desc->compressed_definition_size > APX_MAX_FILE_SIZE)
    {
      return APX_FILE_TOO_LARGE_ERROR;
    }
    if (has_raw_ptr)
    {
      if ((desc->uncompressed_definition_size != 0u) && (desc->uncompressed_definition_size != desc->definition_size))
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
    }
    else
    {
      if ((desc->uncompressed_definition_size == 0u) || !desc->has_definition_sha256)
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
      if (desc->uncompressed_definition_size > APX_MAX_FILE_SIZE)
      {
        return APX_FILE_TOO_LARGE_ERROR;
      }
    }
  }
  else if ((desc->uncompressed_definition_size != 0u) && (desc->uncompressed_definition_size != desc->definition_size))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return APX_NO_ERROR;
}

static apx_error_t validate_port_fields(apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers)
{
  apx_size_t i;

  if (((desc->num_provide_ports == 0u) && (desc->provide_data_size > 0u)) ||
    ((desc->num_provide_ports > 0u) && (desc->provide_data_size == 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (((desc->num_require_ports == 0u) && (desc->require_data_size > 0u)) ||
    ((desc->num_require_ports > 0u) && (desc->require_data_size == 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((desc->provide_data_size > APX_MAX_FILE_SIZE) || (desc->require_data_size > APX_MAX_FILE_SIZE))
  {
    return APX_FILE_TOO_LARGE_ERROR;
  }
  if ((desc->require_port_offsets_u16 != NULL) && (desc->require_port_offsets_u32 != NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (desc->require_port_offsets_u16 != NULL)
  {
    if ((desc->num_require_ports == 0u) || (desc->require_data_size > UINT16_MAX) ||
      (desc->require_port_offsets_u16[0] != 0u) ||
      (desc->require_port_offsets_u16[desc->num_require_ports] != (uint16_t)desc->require_data_size))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    for (i = 0u; i < desc->num_require_ports; ++i)
    {
      if (desc->require_port_offsets_u16[i] >= desc->require_port_offsets_u16[i + 1u])
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
    }
  }
  if (desc->require_port_offsets_u32 != NULL)
  {
    if ((desc->num_require_ports == 0u) || (desc->require_port_offsets_u32[0] != 0u) ||
      (desc->require_port_offsets_u32[desc->num_require_ports] != desc->require_data_size))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    for (i = 0u; i < desc->num_require_ports; ++i)
    {
      if (desc->require_port_offsets_u32[i] >= desc->require_port_offsets_u32[i + 1u])
      {
        return APX_INVALID_ARGUMENT_ERROR;
      }
    }
  }
  if ((handlers != NULL) && (handlers->require_port_dispatch != NULL) && (desc->num_require_ports > 0u) &&
    (desc->require_port_offsets_u16 == NULL) && (desc->require_port_offsets_u32 == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return APX_NO_ERROR;
}

static apx_error_t build_file_name(char *dest, size_t dest_cap, char const *base_name, char const *ext)
{
  size_t const base_len = bstr_strlen(base_name, dest_cap);
  size_t const ext_len = bstr_strlen(ext, dest_cap);

  if ((base_len + ext_len + 1u) > dest_cap)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  memcpy(dest, base_name, base_len);
  memcpy(dest + base_len, ext, ext_len);
  dest[base_len + ext_len] = '\0';
  return APX_NO_ERROR;
}

static apx_error_t on_out_file_read(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t *dest, uint32_t len)
{
  apx_es_node_t *self = (apx_es_node_t *)arg;
  (void)file;

  if ((self == NULL) || (self->buffers.provide_data == NULL))
  {
    return APX_MISSING_BUFFER_ERROR;
  }
  if ((offset > self->desc->provide_data_size) || (len > (self->desc->provide_data_size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  apx_es_lock_acquire(self->lock);
  memcpy(dest, self->buffers.provide_data + offset, (size_t)len);
  apx_es_lock_release(self->lock);

  return APX_NO_ERROR;
}

static apx_error_t on_in_file_write(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len)
{
  apx_es_node_t *self = (apx_es_node_t *)arg;
  (void)file;

  if ((self == NULL) || (self->buffers.require_data == NULL))
  {
    return APX_MISSING_BUFFER_ERROR;
  }
  if ((offset > self->desc->require_data_size) || (len > (self->desc->require_data_size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  apx_es_lock_acquire(self->lock);
  if (len > 0u)
  {
    memcpy(self->buffers.require_data + offset, src, (size_t)len);
  }
  apx_es_lock_release(self->lock);

  return dispatch_require_write(self, offset, src, (apx_size_t)len);
}

static apx_error_t on_cout_file_write(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len)
{
  apx_es_node_t *self = (apx_es_node_t *)arg;
  (void)file;

  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apply_port_count_write(self, self->buffers.provide_counts, self->desc->num_provide_ports,
    self->handlers.on_provide_port_count_written, offset, src, len);
}

static apx_error_t on_cin_file_write(void *arg, apx_es_file_t *file, uint32_t offset, uint8_t const *src, uint32_t len)
{
  apx_es_node_t *self = (apx_es_node_t *)arg;
  (void)file;

  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apply_port_count_write(self, self->buffers.require_counts, self->desc->num_require_ports,
    self->handlers.on_require_port_count_written, offset, src, len);
}

static apx_error_t dispatch_require_write(apx_es_node_t *self, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  int32_t start_index = -1;
  bool use_u16;
  uint32_t end_offset;
  apx_port_id_t port_id;

  if (self->handlers.on_require_data_written != NULL)
  {
    self->handlers.on_require_data_written(self->handlers.arg, offset, data, size);
  }
  if ((self->handlers.require_port_dispatch == NULL) || (self->desc->num_require_ports == 0u) || (size == 0u))
  {
    return APX_NO_ERROR;
  }

  use_u16 = (self->desc->require_port_offsets_u16 != NULL);
  if (use_u16)
  {
    if (offset > UINT16_MAX)
    {
      return APX_INVALID_WRITE_ERROR;
    }
    start_index = apx_static_partition_find_u16(
      self->desc->require_port_offsets_u16, self->desc->num_require_ports, (uint16_t)offset);
  }
  else if (self->desc->require_port_offsets_u32 != NULL)
  {
    start_index =
      apx_static_partition_find_u32(self->desc->require_port_offsets_u32, self->desc->num_require_ports, offset);
  }

  if (start_index < 0)
  {
    return APX_INVALID_WRITE_ERROR;
  }

  end_offset = offset + (uint32_t)size;
  for (port_id = (apx_port_id_t)start_index; port_id < self->desc->num_require_ports; ++port_id)
  {
    uint32_t const port_start =
      use_u16 ? (uint32_t)self->desc->require_port_offsets_u16[port_id] : self->desc->require_port_offsets_u32[port_id];
    uint32_t port_end;
    uint32_t port_size;
    apx_static_require_port_dispatch_func_t *dispatch_fn;

    if (port_start >= end_offset)
    {
      break;
    }
    port_end = use_u16 ? (uint32_t)self->desc->require_port_offsets_u16[port_id + 1u] :
                         self->desc->require_port_offsets_u32[port_id + 1u];
    port_size = port_end - port_start;
    dispatch_fn = self->handlers.require_port_dispatch[port_id];
    if (dispatch_fn != NULL)
    {
      if ((port_start >= offset) && (port_end <= end_offset))
      {
        dispatch_fn(self->handlers.arg, data + (port_start - offset), (apx_size_t)port_size);
      }
      else
      {
        /* Partial-port update: require_data was already updated under lock */
        dispatch_fn(self->handlers.arg, self->buffers.require_data + port_start, (apx_size_t)port_size);
      }
    }
  }

  return APX_NO_ERROR;
}

static apx_error_t apply_port_count_write(apx_es_node_t *self, apx_port_count_t *count_buf, apx_size_t num_ports_total,
  apx_static_port_count_written_func_t *cb, uint32_t offset, uint8_t const *src, uint32_t len)
{
  uint32_t const entry_size = (uint32_t)sizeof(apx_port_count_t);
  apx_port_id_t first_port;
  apx_size_t num_ports;
  apx_size_t i;

  if ((count_buf == NULL) || ((offset % entry_size) != 0u) || ((len % entry_size) != 0u))
  {
    return APX_INVALID_WRITE_ERROR;
  }

  first_port = (apx_port_id_t)(offset / entry_size);
  num_ports = (apx_size_t)(len / entry_size);
  if ((first_port > num_ports_total) || (num_ports > (num_ports_total - first_port)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  apx_es_lock_acquire(self->lock);
  for (i = 0u; i < num_ports; ++i)
  {
    uint8_t const *p = src + ((size_t)i * (size_t)entry_size);
    if (entry_size == 2u)
    {
      count_buf[first_port + i] = (apx_port_count_t)cutil_unpack_u16_le(p);
    }
    else
    {
      count_buf[first_port + i] = (apx_port_count_t)(*p);
    }
  }
  apx_es_lock_release(self->lock);

  if ((cb != NULL) && (num_ports > 0u))
  {
    cb(self->handlers.arg, first_port, num_ports);
  }

  return APX_NO_ERROR;
}
