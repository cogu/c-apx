/*****************************************************************************
 * \file      file_map.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap fixed-capacity sorted virtual file map
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/file_map.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void get_region_params(apx_file_type_t file_type, uint32_t *start_address, uint32_t *alignment);
static uint32_t align_up(uint32_t value, uint32_t alignment);
static apx_error_t auto_assign_address(apx_es_file_map_t const *self, apx_es_file_t *file, uint32_t *assigned_addr);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

void apx_es_file_map_create(apx_es_file_map_t *self, bool is_remote)
{
  if (self != NULL)
  {
    memset(self, 0, sizeof(*self));
    self->last_index = -1;
    self->is_remote = is_remote;
  }
}

void apx_es_file_map_clear(apx_es_file_map_t *self)
{
  if (self != NULL)
  {
    uint16_t i;
    for (i = 0u; i < self->count; i++)
    {
      self->files[i] = NULL;
    }
    self->count = 0u;
    self->last_index = -1;
  }
}

apx_error_t apx_es_file_map_insert(apx_es_file_map_t *self, apx_es_file_t *file)
{
  uint32_t start_addr;
  uint32_t end_addr;
  uint16_t insert_pos = 0u;
  uint16_t i;

  if ((self == NULL) || (file == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (self->count >= APX_ES_MAX_FILES)
  {
    return APX_BUFFER_FULL_ERROR;
  }
  if (apx_es_file_map_find_by_name(self, file->info.name) != NULL)
  {
    return APX_FILE_ALREADY_EXISTS_ERROR;
  }

  start_addr = apx_es_file_get_address_without_flags(file);
  if (start_addr == RMF_INVALID_ADDRESS)
  {
    apx_error_t const rc = auto_assign_address(self, file, &start_addr);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }

  if ((start_addr >= RMF_CMD_AREA_START_ADDRESS) || (file->info.size > (RMF_CMD_AREA_START_ADDRESS - start_addr)))
  {
    return APX_INVALID_ADDRESS_ERROR;
  }
  end_addr = start_addr + file->info.size;

  /* Locate sorted insertion position */
  while (insert_pos < self->count)
  {
    uint32_t const existing_start = apx_es_file_get_address_without_flags(self->files[insert_pos]);
    if (existing_start < start_addr)
    {
      insert_pos++;
    }
    else
    {
      break;
    }
  }

  /* Verify no overlap with left neighbor */
  if (insert_pos > 0u)
  {
    apx_es_file_t const *left = self->files[insert_pos - 1u];
    uint32_t const left_end = apx_es_file_get_end_address_without_flags(left);
    if (left_end > start_addr)
    {
      return APX_INVALID_ADDRESS_ERROR;
    }
  }

  /* Verify no overlap with right neighbor */
  if (insert_pos < self->count)
  {
    apx_es_file_t const *right = self->files[insert_pos];
    uint32_t const right_start = apx_es_file_get_address_without_flags(right);
    if ((end_addr > right_start) || (start_addr == right_start))
    {
      return APX_INVALID_ADDRESS_ERROR;
    }
  }

  file->info.address = self->is_remote ? (start_addr | RMF_REMOTE_ADDRESS_BIT) : start_addr;
  file->is_remote = self->is_remote;

  for (i = self->count; i > insert_pos; i--)
  {
    self->files[i] = self->files[i - 1u];
  }
  self->files[insert_pos] = file;
  self->count++;
  self->last_index = (int32_t)insert_pos;

  return APX_NO_ERROR;
}

apx_error_t apx_es_file_map_remove(apx_es_file_map_t *self, apx_es_file_t *file)
{
  uint16_t i;

  if ((self == NULL) || (file == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  for (i = 0u; i < self->count; i++)
  {
    if (self->files[i] == file)
    {
      uint16_t j;
      for (j = i; (j + 1u) < self->count; j++)
      {
        self->files[j] = self->files[j + 1u];
      }
      self->count--;
      self->files[self->count] = NULL;
      self->last_index = -1;
      return APX_NO_ERROR;
    }
  }

  return APX_NOT_FOUND_ERROR;
}

apx_es_file_t *apx_es_file_map_find_by_address(apx_es_file_map_t *self, uint32_t address)
{
  uint16_t low;
  uint16_t high;
  uint32_t masked;

  if ((self == NULL) || (self->count == 0u))
  {
    return NULL;
  }

  masked = address & RMF_ADDRESS_MASK_INTERNAL;
  if (masked == RMF_INVALID_ADDRESS)
  {
    return NULL;
  }

  if ((self->last_index >= 0) && ((uint16_t)self->last_index < self->count))
  {
    apx_es_file_t *cached = self->files[self->last_index];
    if (apx_es_file_address_in_range(cached, masked))
    {
      return cached;
    }
  }

  low = 0u;
  high = self->count;
  while (low < high)
  {
    uint16_t const mid = (uint16_t)(low + ((high - low) / 2u));
    apx_es_file_t *candidate = self->files[mid];
    uint32_t const start = apx_es_file_get_address_without_flags(candidate);
    if (apx_es_file_address_in_range(candidate, masked))
    {
      self->last_index = (int32_t)mid;
      return candidate;
    }
    if (masked < start)
    {
      high = mid;
    }
    else
    {
      low = (uint16_t)(mid + 1u);
    }
  }

  return NULL;
}

apx_es_file_t *apx_es_file_map_find_by_name(apx_es_file_map_t *self, char const *name)
{
  uint16_t i;

  if ((self == NULL) || (name == NULL) || (self->count == 0u))
  {
    return NULL;
  }

  if ((self->last_index >= 0) && ((uint16_t)self->last_index < self->count))
  {
    apx_es_file_t *cached = self->files[self->last_index];
    if (strcmp(cached->info.name, name) == 0)
    {
      return cached;
    }
  }

  for (i = 0u; i < self->count; i++)
  {
    if (strcmp(self->files[i]->info.name, name) == 0)
    {
      self->last_index = (int32_t)i;
      return self->files[i];
    }
  }

  return NULL;
}

apx_es_file_t *apx_es_file_map_get(apx_es_file_map_t const *self, uint16_t index)
{
  if ((self == NULL) || (index >= self->count))
  {
    return NULL;
  }
  return self->files[index];
}

uint16_t apx_es_file_map_length(apx_es_file_map_t const *self)
{
  if (self == NULL)
  {
    return 0u;
  }
  return self->count;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void get_region_params(apx_file_type_t file_type, uint32_t *start_address, uint32_t *alignment)
{
  switch (file_type)
  {
  case APX_DEFINITION_FILE_TYPE:
    *start_address = APX_DEFINITION_ADDRESS_START;
    *alignment = APX_DEFINITION_ADDRESS_ALIGNMENT;
    break;
  case APX_PROVIDE_PORT_DATA_FILE_TYPE:
  case APX_REQUIRE_PORT_DATA_FILE_TYPE:
    *start_address = APX_PORT_DATA_ADDRESS_START;
    *alignment = APX_PORT_DATA_ADDRESS_ALIGNMENT;
    break;
  case APX_PROVIDE_PORT_COUNT_FILE_TYPE:
  case APX_REQUIRE_PORT_COUNT_FILE_TYPE:
    *start_address = APX_PORT_COUNT_ADDRESS_START;
    *alignment = APX_PORT_COUNT_ADDRESS_ALIGNMENT;
    break;
  default:
    *start_address = APX_USER_DEFINED_ADDRESS_START;
    *alignment = APX_USER_DEFINED_ADDRESS_ALIGNMENT;
    break;
  }
}

static uint32_t align_up(uint32_t value, uint32_t alignment)
{
  if (alignment <= 1u)
  {
    return value;
  }
  if ((alignment & (alignment - 1u)) == 0u)
  {
    return (value + (alignment - 1u)) & (~(alignment - 1u));
  }
  else
  {
    uint32_t const rem = value % alignment;
    return (rem == 0u) ? value : (value + (alignment - rem));
  }
}

static apx_error_t auto_assign_address(apx_es_file_map_t const *self, apx_es_file_t *file, uint32_t *assigned_addr)
{
  uint32_t region_start = 0u;
  uint32_t alignment = 0u;
  uint32_t candidate;
  uint16_t i;
  apx_es_file_t const *last_in_group = NULL;

  get_region_params(file->apx_file_type, &region_start, &alignment);

  for (i = 0u; i < self->count; i++)
  {
    uint32_t existing_region = 0u;
    uint32_t existing_align = 0u;
    get_region_params(self->files[i]->apx_file_type, &existing_region, &existing_align);
    if (existing_region == region_start)
    {
      last_in_group = self->files[i];
    }
  }

  if (last_in_group == NULL)
  {
    candidate = region_start;
  }
  else
  {
    uint32_t const prev_end = apx_es_file_get_end_address_without_flags(last_in_group);
    uint32_t const min_next = (prev_end == apx_es_file_get_address_without_flags(last_in_group)) ?
      (prev_end + alignment) :
      align_up(prev_end, alignment);
    if (min_next < prev_end)
    {
      return APX_INVALID_ADDRESS_ERROR;
    }
    candidate = min_next;
  }

  if ((candidate >= RMF_CMD_AREA_START_ADDRESS) || (file->info.size > (RMF_CMD_AREA_START_ADDRESS - candidate)))
  {
    return APX_INVALID_ADDRESS_ERROR;
  }

  *assigned_addr = candidate;
  return APX_NO_ERROR;
}
