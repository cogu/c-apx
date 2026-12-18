/*****************************************************************************
 * \file      static_node.c
 * \author    Conny Gustafsson
 * \date      2026-12-18
 * \brief     Hosted static APX node descriptor validation and runtime facade
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/static_node.h"
#include "apx/cfg.h"
#include "apx/client.h"
#include "apx/node_data.h"
#include "apx/node_instance.h"
#include <stddef.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// Longest extension appended to a node name is ".cout" (5 ASCII bytes).
#define MAX_NODE_FILE_EXTENSION_LEN 5u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t validate_node_name(char const *name);
static apx_error_t validate_definition_fields(apx_static_node_desc_t const *desc);
static apx_error_t validate_port_fields(apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_static_node_validate_desc(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers)
{
  if (desc == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_error_t rc = validate_node_name(desc->name);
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
  if ((offsets == NULL) || (num_segments == 0u) || (offset >= offsets[num_segments]))
  {
    return -1;
  }
  int32_t left = 0;
  int32_t right = (int32_t)num_segments - 1;
  int32_t result = -1;
  while (left <= right)
  {
    int32_t const mid = left + (right - left) / 2;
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
  if ((offsets == NULL) || (num_segments == 0u) || (offset >= offsets[num_segments]))
  {
    return -1;
  }
  int32_t left = 0;
  int32_t right = (int32_t)num_segments - 1;
  int32_t result = -1;
  while (left <= right)
  {
    int32_t const mid = left + (right - left) / 2;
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

apx_node_instance_t *apx_node_instance_new_static(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers)
{
  apx_node_instance_t *node = NULL;
  if (apx_node_instance_create_static_node(desc, handlers, &node) != APX_NO_ERROR)
  {
    return NULL;
  }
  return node;
}

apx_error_t apx_static_node_read_require_data(
  apx_node_instance_t const *self, apx_size_t offset, uint8_t *dest, apx_size_t size)
{
  if ((self == NULL) || ((dest == NULL) && (size > 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_node_data_t *node_data = apx_node_instance_get_node_data(self);
  if (node_data == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  return apx_node_data_read_require_port_data(node_data, offset, dest, size);
}

apx_error_t apx_static_node_write_provide_data(
  apx_node_instance_t *self, apx_size_t offset, uint8_t const *src, apx_size_t size)
{
  if ((self == NULL) || ((src == NULL) && (size > 0u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apx_node_instance_write_provide_port_data(self, offset, src, size);
}

bool apx_static_node_is_connected(apx_node_instance_t const *self)
{
  return apx_node_instance_is_client_connected(self);
}

apx_port_count_t apx_static_node_get_provide_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id)
{
  return apx_node_instance_get_provide_port_connection_count(self, port_id);
}

apx_port_count_t apx_static_node_get_require_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id)
{
  return apx_node_instance_get_require_port_connection_count(self, port_id);
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static apx_error_t validate_node_name(char const *name)
{
  if ((name == NULL) || (name[0] == '\0'))
  {
    return APX_NAME_MISSING_ERROR;
  }
  size_t const len = strlen(name);
  if ((len + MAX_NODE_FILE_EXTENSION_LEN) > RMF_MAX_FILE_NAME_SIZE)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  for (size_t i = 0u; i < len; ++i)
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
    for (apx_size_t i = 0u; i < desc->num_require_ports; ++i)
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
    for (apx_size_t i = 0u; i < desc->num_require_ports; ++i)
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
