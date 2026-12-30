/*****************************************************************************
 * \file      node_instance.c
 * \author    Conny Gustafsson
 * \date      2019-12-02
 * \brief     Parent container for all things node-related.
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/node_instance.h"
#include "apx/connection_base.h"
#include "apx/crypto.h"
#include "apx/file_manager.h"
#include "apx/node_manager.h"
#include "apx/port_connector_change_ref.h"
#include "apx/server.h"
#include "apx/util.h"
#include <assert.h>
#include <malloc.h>
#include <stdio.h> //DEBUG ONLY
#include <string.h>

#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define STACK_DATA_BUF_SIZE 256 // Bytes to allocate on stack before attempting malloc
#define APX_ROUTING_COALESCE_MAX_GAP 6u

typedef enum apx_batch_file_type_tag
{
  APX_BATCH_FILE_REQUIRE_PORT_DATA,
  APX_BATCH_FILE_REQUIRE_PORT_COUNT,
  APX_BATCH_FILE_PROVIDE_PORT_COUNT,
} apx_batch_file_type_t;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t calc_init_data_size(apx_port_instance_t *port_list, apx_size_t num_ports, apx_size_t *total_size);
static apx_error_t create_definition_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info);
static apx_error_t create_provide_port_data_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info);
static apx_error_t create_require_port_data_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info);
static apx_error_t create_provide_port_count_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info);
static apx_error_t create_require_port_count_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info);
static apx_error_t file_open_notify(apx_node_instance_t *self, apx_file_t *file);
static apx_error_t send_definition_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address);
static apx_error_t send_provide_port_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address);
static apx_error_t send_require_port_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address);
static apx_error_t send_provide_port_count_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address);
static apx_error_t send_require_port_count_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address);
static void set_file_notification_handler(apx_node_instance_t *self, apx_file_t *file);
static apx_error_t file_write_notify(
  apx_node_instance_t *self, apx_file_t *file, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t process_remote_write_definition_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t process_remote_write_require_port_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t process_remote_write_provide_port_data(
  apx_node_instance_t *self, apx_file_t *file, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t process_remote_write_provide_port_count_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t process_remote_write_require_port_count_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t apx_node_instance_attach_to_file_manager_client_mode(
  apx_node_instance_t *self, apx_file_manager_t *file_manager);
static apx_error_t apx_node_instance_attach_to_file_manager_server_mode(
  apx_node_instance_t *self, apx_file_manager_t *file_manager);
static apx_error_t search_for_remote_provide_port_data_file(
  apx_node_instance_t const *self, apx_file_manager_t *file_manager, apx_file_t **file_out);
static apx_error_t check_and_request_remote_port_count_file(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, const char *ext, apx_file_t **target_file_ptr);
static apx_error_t request_remote_file_open(apx_file_t *file);
static apx_error_t request_remote_require_port_data(apx_node_instance_t *self, apx_file_t *file);
static apx_error_t connect_require_ports_to_server(apx_node_instance_t *self);
static apx_error_t connect_provide_ports_to_server(apx_node_instance_t *self);
static apx_error_t remove_provide_port_connector(
  apx_node_instance_t *self, apx_port_id_t provide_port_id, apx_port_instance_t *require_port);
static apx_error_t route_provide_port_data_change_to_receivers(
  apx_node_instance_t *self, uint32_t provide_data_offset, const uint8_t *provide_data, apx_size_t provide_data_size);
static apx_error_t route_provide_port_data_to_require_port(
  apx_port_instance_t *provide_port, apx_port_instance_t *require_port, bool do_remote_routing);
static apx_error_t remote_route_require_port_data(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size);
static apx_error_t remote_route_provide_port_data(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size);
static apx_error_t remote_route_data_to_file(apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size);
static apx_error_t trigger_require_port_write_callbacks(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size);
static apx_error_t publish_server_files(apx_node_instance_t *self, apx_file_manager_t *file_manager);
static apx_file_manager_t *apx_node_instance_get_file_manager(apx_node_instance_t const *self);
static apx_error_t flush_dirty_range_list(
  apx_node_instance_t *self, adt_u32_range_list_t const *range_list, apx_file_t *file, apx_batch_file_type_t file_type);
static uint8_t const *get_compressed_definition_data(apx_node_instance_t const *self);
static void set_provide_port_count_data_state(apx_node_instance_t *self, apx_data_state_t state);
static void set_require_port_count_data_state(apx_node_instance_t *self, apx_data_state_t state);
static apx_error_t dispatch_static_require_port_write(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size);
static void dispatch_static_port_count_write(
  apx_static_port_count_written_func_t *callback, void *arg, uint32_t offset, apx_size_t size);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

void apx_node_instance_create(apx_node_instance_t *self, apx_mode_t mode, char const *name)
{
  if ((self != NULL) && ((mode == APX_CLIENT_MODE) || (mode == APX_SERVER_MODE)))
  {
    memset(self, 0, sizeof(apx_node_instance_t));
    self->mode = mode;
    self->definition_data_state = APX_DATA_STATE_INIT;
    self->provide_port_data_state = APX_DATA_STATE_INIT;
    self->require_port_data_state = APX_DATA_STATE_INIT;
    self->provide_port_count_data_state = APX_DATA_STATE_INIT;
    self->require_port_count_data_state = APX_DATA_STATE_INIT;
    self->name = STRDUP(name);
    self->num_provide_ports = 0u;
    self->num_require_ports = 0u;
    self->num_data_elements = 0u;
    self->num_computation_lists = 0u;
    self->require_port_init_data_size = 0u;
    self->provide_port_init_data_size = 0u;
    self->provide_ports = NULL;
    self->require_ports = NULL;
    self->data_elements = NULL;
    self->computation_lists = NULL;
    self->require_port_init_data = NULL;
    self->provide_port_init_data = NULL;
    self->require_port_changes = NULL;
    self->provide_port_changes = NULL;
    self->node_data = NULL;
    self->provide_byte_port_map = NULL;
    self->require_byte_port_map = NULL;
    self->parent = NULL;
    self->connector_table = NULL;
    self->server = NULL;
    self->definition_file = NULL;
    self->provide_port_data_file = NULL;
    self->require_port_data_file = NULL;
    self->is_closing = false;
    self->server_files_published = false;
    self->require_ports_connected = false;
    self->batch_depth = 0u;
    adt_u32_range_list_create(&self->dirty_in);
    adt_u32_range_list_create(&self->dirty_cin);
    adt_u32_range_list_create(&self->dirty_cout);
    MUTEX_INIT(self->lock);
    MUTEX_INIT(self->batch_lock);
  }
}

void apx_node_instance_destroy(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    if (self->name != NULL)
      free(self->name);
    if (self->connector_table != NULL)
    {
      apx_size_t i;
      MUTEX_LOCK(self->lock);
      for (i = 0u; i < self->num_provide_ports; i++)
      {
        apx_port_connector_list_destroy(&self->connector_table[i]);
      }
      free(self->connector_table);
      self->connector_table = NULL;
      MUTEX_UNLOCK(self->lock);
    }
    adt_u32_range_list_destroy(&self->dirty_in);
    adt_u32_range_list_destroy(&self->dirty_cin);
    adt_u32_range_list_destroy(&self->dirty_cout);
    MUTEX_DESTROY(self->lock);
    MUTEX_DESTROY(self->batch_lock);
    if (self->provide_ports != NULL)
    {
      apx_size_t i;
      for (i = 0u; i < self->num_provide_ports; i++)
      {
        apx_port_instance_destroy(&self->provide_ports[i]);
      }
      free(self->provide_ports);
    }
    if (self->require_ports != NULL)
    {
      apx_size_t i;
      for (i = 0u; i < self->num_require_ports; i++)
      {
        apx_port_instance_destroy(&self->require_ports[i]);
      }
      free(self->require_ports);
    }
    if (self->data_elements != NULL)
    {
      apx_size_t i;
      for (i = 0u; i < self->num_data_elements; i++)
      {
        apx_data_element_delete(self->data_elements[i]);
      }
      free(self->data_elements);
    }
    if (self->computation_lists != NULL)
    {
      apx_size_t i;
      for (i = 0u; i < self->num_computation_lists; i++)
      {
        apx_computation_list_delete(self->computation_lists[i]);
      }
      free(self->computation_lists);
    }
    if (self->require_port_changes != NULL)
    {
      apx_port_connector_change_table_delete(self->require_port_changes);
    }

    if (self->provide_port_changes != NULL)
    {
      apx_port_connector_change_table_delete(self->provide_port_changes);
    }
    if (self->require_port_init_data != NULL)
      free(self->require_port_init_data);
    if (self->provide_port_init_data != NULL)
      free(self->provide_port_init_data);
    if (self->node_data != NULL)
      apx_node_data_delete(self->node_data);
    free(self->compressed_definition_data);
    if (self->provide_byte_port_map != NULL)
      apx_byte_port_map_delete(self->provide_byte_port_map);
    if (self->require_byte_port_map != NULL)
      apx_byte_port_map_delete(self->require_byte_port_map);
    if (self->server != NULL && self->definition_memory_reservation != 0u)
    {
      apx_server_release_definition_memory(self->server, self->definition_memory_reservation);
      self->definition_memory_reservation = 0u;
    }
  }
}

apx_node_instance_t *apx_node_instance_new(apx_mode_t mode, char const *name)
{
  apx_node_instance_t *self = (apx_node_instance_t *)malloc(sizeof(apx_node_instance_t));
  if (self != NULL)
  {
    apx_node_instance_create(self, mode, name);
  }
  return self;
}

void apx_node_instance_delete(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    apx_node_instance_destroy(self);
    free(self);
  }
}

void apx_node_instance_vdelete(void *arg) { apx_node_instance_delete((apx_node_instance_t *)arg); }

apx_error_t apx_node_instance_set_signature(
  apx_node_instance_t *self, rmf_signature_type_t sig_type, uint8_t const *sig_data)
{
  if (self != NULL)
  {
    if (sig_type == RMF_SIGNATURE_TYPE_NONE)
    {
      self->signature_type = RMF_SIGNATURE_TYPE_NONE;
      memset(self->signature_data, 0, sizeof(self->signature_data));
      return APX_NO_ERROR;
    }
    if (sig_data != NULL && sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
    {
      self->signature_type = sig_type;
      memcpy(self->signature_data, sig_data, RMF_SIGNATURE_SIZE_ECDSA_P256);
      return APX_NO_ERROR;
    }
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return APX_NULL_PTR_ERROR;
}

char const *apx_node_instance_get_name(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->name;
  }
  return NULL;
}
apx_size_t apx_node_instance_get_num_data_elements(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->num_data_elements;
  }
  return 0u;
}

apx_size_t apx_node_instance_get_num_computation_lists(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->num_computation_lists;
  }
  return 0u;
}

apx_size_t apx_node_instance_get_num_provide_ports(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    apx_size_t val;
    MUTEX_LOCK(((apx_node_instance_t *)self)->lock);
    val = self->num_provide_ports;
    MUTEX_UNLOCK(((apx_node_instance_t *)self)->lock);
    return val;
  }
  return 0;
}

apx_size_t apx_node_instance_get_num_require_ports(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    apx_size_t val;
    MUTEX_LOCK(((apx_node_instance_t *)self)->lock);
    val = self->num_require_ports;
    MUTEX_UNLOCK(((apx_node_instance_t *)self)->lock);
    return val;
  }
  return 0u;
}

apx_size_t apx_node_instance_get_provide_port_init_data_size(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->provide_port_init_data_size;
  }
  return 0u;
}

apx_size_t apx_node_instance_get_require_port_init_data_size(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->require_port_init_data_size;
  }
  return 0u;
}

uint8_t const *apx_node_instance_get_provide_port_init_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return (uint8_t const *)self->provide_port_init_data;
  }
  return NULL;
}

uint8_t const *apx_node_instance_get_require_port_init_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return (uint8_t const *)self->require_port_init_data;
  }
  return NULL;
}

apx_port_instance_t *apx_node_instance_get_provide_port(apx_node_instance_t const *self, apx_port_id_t port_id)
{
  if ((self != NULL) && (port_id < (apx_port_id_t)self->num_provide_ports))
  {
    return &self->provide_ports[port_id];
  }
  return NULL;
}

apx_port_instance_t *apx_node_instance_get_require_port(apx_node_instance_t const *self, apx_port_id_t port_id)
{
  if ((self != NULL) && (port_id < (apx_port_id_t)self->num_require_ports))
  {
    return &self->require_ports[port_id];
  }
  return NULL;
}

apx_data_element_t const *apx_node_instance_get_data_element(apx_node_instance_t const *self, apx_element_id_t id)
{
  if ((self != NULL) && (id < self->num_data_elements))
  {
    return self->data_elements[id];
  }
  return NULL;
}

apx_computation_list_t const *apx_node_instance_get_computation_list(
  apx_node_instance_t *self, apx_computation_list_id_t id)
{
  if ((self != NULL) && (id < self->num_computation_lists))
  {
    return self->computation_lists[id];
  }
  return NULL;
}

apx_error_t apx_node_instance_alloc_port_instance_memory(
  apx_node_instance_t *self, apx_size_t num_provide_ports, apx_size_t num_require_ports)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->num_provide_ports = num_provide_ports;
    self->num_require_ports = num_require_ports;
    if (num_provide_ports > 0u)
    {
      self->provide_ports = (apx_port_instance_t *)calloc(num_provide_ports, sizeof(apx_port_instance_t));
      if (self->provide_ports == NULL)
      {
        MUTEX_UNLOCK(self->lock);
        return APX_MEM_ERROR;
      }
    }
    if (num_require_ports > 0u)
    {
      self->require_ports = (apx_port_instance_t *)calloc(num_require_ports, sizeof(apx_port_instance_t));
      if (self->require_ports == NULL)
      {
        MUTEX_UNLOCK(self->lock);
        return APX_MEM_ERROR;
      }
    }
    MUTEX_UNLOCK(self->lock);
  }
  return APX_NO_ERROR;
}

apx_error_t apx_node_instance_create_provide_port(apx_node_instance_t *self, apx_port_id_t port_id, char const *name,
  apx_program_t const *pack_program, uint32_t data_offset, uint32_t *data_size)
{
  if ((self != NULL) && (port_id < (apx_port_id_t)self->num_provide_ports))
  {
    apx_error_t result = apx_port_instance_create(
      &self->provide_ports[port_id], self, APX_PROVIDE_PORT, port_id, name, pack_program, NULL);
    if (result != APX_NO_ERROR)
    {
      apx_port_instance_destroy(&self->provide_ports[port_id]);
      memset(&self->provide_ports[port_id], 0, sizeof(apx_port_instance_t));
      return result;
    }
    result = apx_port_instance_derive_properties(&self->provide_ports[port_id], data_offset, data_size);
    if (result != APX_NO_ERROR)
    {
      apx_port_instance_destroy(&self->provide_ports[port_id]);
      memset(&self->provide_ports[port_id], 0, sizeof(apx_port_instance_t));
      return result;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_create_require_port(apx_node_instance_t *self, apx_port_id_t port_id, char const *name,
  apx_program_t const *pack_program, apx_program_t const *unpack_program, uint32_t data_offset, uint32_t *data_size)
{
  if ((self != NULL) && (port_id < (apx_port_id_t)self->num_require_ports))
  {
    apx_error_t result = apx_port_instance_create(
      &self->require_ports[port_id], self, APX_REQUIRE_PORT, port_id, name, pack_program, unpack_program);
    if (result != APX_NO_ERROR)
    {
      apx_port_instance_destroy(&self->require_ports[port_id]);
      memset(&self->require_ports[port_id], 0, sizeof(apx_port_instance_t));
      return result;
    }
    result = apx_port_instance_derive_properties(&self->require_ports[port_id], data_offset, data_size);
    if (result != APX_NO_ERROR)
    {
      apx_port_instance_destroy(&self->require_ports[port_id]);
      memset(&self->require_ports[port_id], 0, sizeof(apx_port_instance_t));
      return result;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_alloc_init_data_memory(apx_node_instance_t *self, uint8_t **provide_port_data,
  apx_size_t *provide_port_data_size, uint8_t **require_port_data, apx_size_t *require_port_data_size)
{
  if ((self != NULL) && (provide_port_data != NULL) && (provide_port_data_size != NULL) &&
    (require_port_data != NULL) && (require_port_data_size != NULL))
  {
    apx_error_t result = APX_NO_ERROR;
    apx_size_t provide_port_init_data_size = 0u;
    apx_size_t require_port_init_data_size = 0u;

    if (self->num_provide_ports > 0u)
    {
      result = calc_init_data_size(self->provide_ports, self->num_provide_ports, &provide_port_init_data_size);
      if (result != APX_NO_ERROR)
      {
        return result;
      }
      assert(provide_port_init_data_size > 0u);
      self->provide_port_init_data_size = provide_port_init_data_size;
      self->provide_port_init_data = (uint8_t *)malloc(provide_port_init_data_size);
      if (self->provide_port_init_data == NULL)
      {
        return APX_MEM_ERROR;
      }
      memset(self->provide_port_init_data, 0u, provide_port_init_data_size);
      *provide_port_data = self->provide_port_init_data;
      *provide_port_data_size = provide_port_init_data_size;
    }
    if (self->num_require_ports > 0u)
    {
      result = calc_init_data_size(self->require_ports, self->num_require_ports, &require_port_init_data_size);
      if (result != APX_NO_ERROR)
      {
        return result;
      }
      self->require_port_init_data_size = require_port_init_data_size;
      self->require_port_init_data = (uint8_t *)malloc(require_port_init_data_size);
      if (self->require_port_init_data == NULL)
      {
        return APX_MEM_ERROR;
      }
      memset(self->require_port_init_data, 0u, require_port_init_data_size);
      *require_port_data = self->require_port_init_data;
      *require_port_data_size = require_port_init_data_size;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_set_init_data_from_cache(apx_node_instance_t *self, uint8_t const *provide_data,
  apx_size_t provide_data_size, uint8_t const *require_data, apx_size_t require_data_size)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((provide_data_size > 0u && provide_data == NULL) || (require_data_size > 0u && require_data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  uint8_t *prov_copy = NULL;
  uint8_t *req_copy = NULL;
  if (provide_data_size > 0u)
  {
    prov_copy = (uint8_t *)malloc(provide_data_size);
    if (prov_copy == NULL)
    {
      return APX_MEM_ERROR;
    }
    memcpy(prov_copy, provide_data, provide_data_size);
  }
  if (require_data_size > 0u)
  {
    req_copy = (uint8_t *)malloc(require_data_size);
    if (req_copy == NULL)
    {
      free(prov_copy);
      return APX_MEM_ERROR;
    }
    memcpy(req_copy, require_data, require_data_size);
  }
  free(self->provide_port_init_data);
  free(self->require_port_init_data);
  self->provide_port_init_data = prov_copy;
  self->provide_port_init_data_size = provide_data_size;
  self->require_port_init_data = req_copy;
  self->require_port_init_data_size = require_data_size;
  return APX_NO_ERROR;
}

apx_error_t apx_node_instance_init_node_data(
  apx_node_instance_t *self, uint8_t const *definition_data, apx_size_t definition_size)
{
  if (self != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_node_data_t *node_data = apx_node_data_new();
    if (node_data != NULL)
    {
      retval = apx_node_data_create_definition_data(node_data, definition_data, definition_size);
      if (retval == APX_NO_ERROR)
      {
        apx_node_data_set_parent(node_data, self);
        self->node_data = node_data;
      }
      else
      {
        apx_node_data_delete(node_data);
      }
    }
    else
    {
      retval = APX_MEM_ERROR;
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_init_empty_node_data(apx_node_instance_t *self)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_node_data_t *node_data = apx_node_data_new();
  if (node_data == NULL)
  {
    return APX_MEM_ERROR;
  }
  if (self->node_data != NULL)
  {
    apx_node_data_delete(self->node_data);
  }
  apx_node_data_set_parent(node_data, self);
  self->node_data = node_data;
  return APX_NO_ERROR;
}

void apx_node_instance_set_cache_hit_type(apx_node_instance_t *self, apx_cache_hit_type_t hit_type)
{
  if (self != NULL)
  {
    self->cache_hit_type = hit_type;
  }
}

apx_cache_hit_type_t apx_node_instance_get_cache_hit_type(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->cache_hit_type;
  }
  return APX_CACHE_HIT_NONE;
}

apx_error_t apx_node_instance_finalize_node_data(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_node_data_t *node_data = self->node_data;
    if (node_data != NULL)
    {
      if (apx_node_instance_has_provide_port_data(self))
      {
        retval = apx_node_data_create_provide_port_data(
          node_data, self->num_provide_ports, self->provide_port_init_data, self->provide_port_init_data_size);
      }
      if ((retval == APX_NO_ERROR) && apx_node_instance_has_require_port_data(self))
      {
        retval = apx_node_data_create_require_port_data(
          node_data, self->num_require_ports, self->require_port_init_data, self->require_port_init_data_size);
      }
      if ((retval == APX_NO_ERROR) && (self->major_version == 1 && self->minor_version >= 3))
      {
        if (self->num_provide_ports > 0u)
        {
          retval = apx_node_data_create_provide_port_connection_count_buffer(node_data, self->num_provide_ports);
        }
        if ((retval == APX_NO_ERROR) && (self->num_require_ports > 0u))
        {
          retval = apx_node_data_create_require_port_connection_count_buffer(node_data, self->num_require_ports);
        }
      }
    }
    else
    {
      retval = APX_NULL_PTR_ERROR;
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

bool apx_node_instance_has_provide_port_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    if (self->provide_port_init_data != NULL)
    {
      return true;
    }
    if ((self->node_data != NULL) && (apx_node_data_provide_port_data_size(self->node_data) > 0u))
    {
      return true;
    }
  }
  return false;
}

bool apx_node_instance_has_require_port_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    if (self->require_port_init_data != NULL)
    {
      return true;
    }
    if ((self->node_data != NULL) && (apx_node_data_require_port_data_size(self->node_data) > 0u))
    {
      return true;
    }
  }
  return false;
}

bool apx_node_instance_has_provide_port_count_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return (self->major_version == 1 && self->minor_version >= 3) && (self->num_provide_ports > 0u);
  }
  return false;
}

bool apx_node_instance_has_require_port_count_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return (self->major_version == 1 && self->minor_version >= 3) && (self->num_require_ports > 0u);
  }
  return false;
}

apx_node_data_t const *apx_node_instance_get_const_node_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->node_data;
  }
  return NULL;
}

apx_node_data_t *apx_node_instance_get_node_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->node_data;
  }
  return NULL;
}

bool apx_node_instance_has_node_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return (bool)(self->node_data != NULL);
  }
  return false;
}

apx_size_t apx_node_instance_get_definition_size(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    if (self->node_data != NULL)
    {
      apx_size_t const data_size = apx_node_data_definition_data_size(self->node_data);
      if (data_size > 0u)
      {
        return data_size;
      }
    }
    return self->uncompressed_definition_size;
  }
  return 0u;
}

uint8_t const *apx_node_instance_get_definition_data(apx_node_instance_t const *self)
{
  if ((self != NULL) && (self->node_data != NULL))
  {
    return apx_node_data_get_definition_data(self->node_data);
  }
  return NULL;
}

apx_error_t apx_node_instance_create_data_element_list(apx_node_instance_t *self, adt_ary_t *data_element_list)
{
  if (self != NULL)
  {
    self->num_data_elements = (apx_size_t)adt_ary_length(data_element_list);
    if (self->num_data_elements > 0u)
    {
      self->data_elements = (apx_data_element_t **)malloc(self->num_data_elements * sizeof(apx_data_element_t *));
      if (self->data_elements != NULL)
      {
        apx_size_t i;
        for (i = 0; i < self->num_data_elements; i++)
        {
          self->data_elements[i] = adt_ary_value(data_element_list, (int32_t)i);
        }
            // Take memory owmership of the copied pointers
        adt_ary_destructor_enable(data_element_list, false);
        adt_ary_clear(data_element_list);
        adt_ary_destructor_enable(data_element_list, true);
      }
      else
      {
        return APX_MEM_ERROR;
      }
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_create_computation_lists(apx_node_instance_t *self, adt_ary_t *computation_lists)
{
  if (self != NULL)
  {
    self->num_computation_lists = (apx_size_t)adt_ary_length(computation_lists);
    if (self->num_computation_lists > 0u)
    {
      self->computation_lists =
        (apx_computation_list_t **)malloc(self->num_computation_lists * sizeof(apx_computation_list_t *));
      if (self->computation_lists != NULL)
      {
        apx_size_t i;
        for (i = 0; i < self->num_computation_lists; i++)
        {
          self->computation_lists[i] = adt_ary_value(computation_lists, (int32_t)i);
        }
            // Take memory owmership of the copied pointers
        adt_ary_destructor_enable(computation_lists, false);
        adt_ary_clear(computation_lists);
      }
      else
      {
        return APX_MEM_ERROR;
      }
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_create_byte_port_map(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    if (((self->mode == APX_CLIENT_MODE) || (self->mode == APX_MONITOR_MODE)) &&
      apx_node_instance_has_require_port_data(self))
    {
      self->require_byte_port_map =
        apx_byte_port_map_new(self->require_port_init_data_size, self->require_ports, self->num_require_ports, &retval);
      if (self->require_byte_port_map == NULL)
      {
        retval = APX_MEM_ERROR;
      }
    }
    if ((retval == APX_NO_ERROR) && ((self->mode == APX_SERVER_MODE) || (self->mode == APX_MONITOR_MODE)) &&
      apx_node_instance_has_provide_port_data(self))
    {
      self->provide_byte_port_map =
        apx_byte_port_map_new(self->provide_port_init_data_size, self->provide_ports, self->num_provide_ports, &retval);
      if (self->provide_byte_port_map == NULL)
      {
        retval = APX_MEM_ERROR;
      }
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_byte_port_map_t const *apx_node_instance_get_provide_byte_port_map(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->provide_byte_port_map;
  }
  return NULL;
}

apx_byte_port_map_t const *apx_node_instance_get_require_byte_port_map(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->require_byte_port_map;
  }
  return NULL;
}

apx_data_state_t apx_node_instance_get_definition_data_state(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    apx_node_instance_t *mutable_self = (apx_node_instance_t *)self;
    MUTEX_LOCK(mutable_self->lock);
    apx_data_state_t const state = self->definition_data_state;
    MUTEX_UNLOCK(mutable_self->lock);
    return state;
  }
  return APX_DATA_STATE_DISCONNECTED;
}

apx_data_state_t apx_node_instance_get_require_port_data_state(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    apx_node_instance_t *mutable_self = (apx_node_instance_t *)self;
    MUTEX_LOCK(mutable_self->lock);
    apx_data_state_t const state = self->require_port_data_state;
    MUTEX_UNLOCK(mutable_self->lock);
    return state;
  }
  return APX_DATA_STATE_INIT;
}

apx_data_state_t apx_node_instance_get_provide_port_data_state(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    apx_node_instance_t *mutable_self = (apx_node_instance_t *)self;
    MUTEX_LOCK(mutable_self->lock);
    apx_data_state_t const state = self->provide_port_data_state;
    MUTEX_UNLOCK(mutable_self->lock);
    return state;
  }
  return APX_DATA_STATE_INIT;
}

void apx_node_instance_set_definition_data_state(apx_node_instance_t *self, apx_data_state_t state)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->definition_data_state = state;
    MUTEX_UNLOCK(self->lock);
  }
}

void apx_node_instance_set_require_port_data_state(apx_node_instance_t *self, apx_data_state_t state)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->require_port_data_state = state;
    MUTEX_UNLOCK(self->lock);
  }
}

void apx_node_instance_set_provide_port_data_state(apx_node_instance_t *self, apx_data_state_t state)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->provide_port_data_state = state;
    MUTEX_UNLOCK(self->lock);
  }
}

void apx_node_instance_set_parent(apx_node_instance_t *self, struct apx_node_manager_tag *parent)
{
  if (self != NULL)
  {
    self->parent = parent;
  }
}

struct apx_node_manager_tag *apx_node_instance_get_parent(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->parent;
  }
  return NULL;
}

apx_port_id_t apx_node_instance_lookup_require_port_id(apx_node_instance_t const *self, apx_size_t byte_offset)
{
  if ((self != NULL) && (self->require_byte_port_map != NULL))
  {
    return apx_byte_port_map_lookup(self->require_byte_port_map, byte_offset);
  }
  return APX_INVALID_PORT_ID;
}

apx_port_id_t apx_node_instance_lookup_provide_port_id(apx_node_instance_t const *self, apx_size_t byte_offset)
{
  if ((self != NULL) && (self->provide_byte_port_map != NULL))
  {
    return apx_byte_port_map_lookup(self->provide_byte_port_map, byte_offset);
  }
  return APX_INVALID_PORT_ID;
}

apx_port_instance_t *apx_node_instance_find(apx_node_instance_t const *self, char const *name)
{
  if (self != NULL)
  {
    apx_size_t i;
    if (self->num_provide_ports > 0)
    {
      for (i = 0; i < self->num_provide_ports; i++)
      {
        apx_port_instance_t *port_instance = &self->provide_ports[i];
        if (strcmp(name, apx_port_instance_name(port_instance)) == 0)
        {
          return port_instance;
        }
      }
    }
    if (self->num_require_ports > 0)
    {
      for (i = 0; i < self->num_require_ports; i++)
      {
        apx_port_instance_t *port_instance = &self->require_ports[i];
        if (strcmp(name, apx_port_instance_name(port_instance)) == 0)
        {
          return port_instance;
        }
      }
    }
  }
  return NULL;
}


apx_error_t apx_node_instance_attach_to_file_manager(
  apx_node_instance_t *self, struct apx_file_manager_tag *file_manager)
{
  if (self != NULL)
  {
    if (self->mode == APX_CLIENT_MODE)
    {
      return apx_node_instance_attach_to_file_manager_client_mode(self, file_manager);
    }
    else
    {
      return apx_node_instance_attach_to_file_manager_server_mode(self, file_manager);
    }
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_remote_file_published_notification(apx_node_instance_t *self, apx_file_t *file)
{
  if ((self != NULL) && (file != NULL))
  {
    apx_error_t retval = APX_NO_ERROR;
    switch (apx_file_get_apx_file_type(file))
    {
    case APX_DEFINITION_FILE_TYPE:
      set_file_notification_handler(self, file);
      self->definition_file = file;
      break;
    case APX_PROVIDE_PORT_DATA_FILE_TYPE:
      if (apx_node_instance_get_provide_port_data_state(self) == APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION)
      {
        set_file_notification_handler(self, file);
        apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_DATA);
        retval = request_remote_file_open(file);
      }
      break;
    case APX_REQUIRE_PORT_DATA_FILE_TYPE:
      set_file_notification_handler(self, file);
      retval = request_remote_require_port_data(self, file);
      break;
    case APX_PROVIDE_PORT_COUNT_FILE_TYPE:
      set_file_notification_handler(self, file);
      MUTEX_LOCK(self->lock);
      self->provide_port_count_file = file;
      if (self->mode == APX_CLIENT_MODE)
      {
        self->provide_port_count_data_state = APX_DATA_STATE_WAITING_FOR_FILE_DATA;
      }
      MUTEX_UNLOCK(self->lock);
      retval = request_remote_file_open(file);
      break;
    case APX_REQUIRE_PORT_COUNT_FILE_TYPE:
      set_file_notification_handler(self, file);
      MUTEX_LOCK(self->lock);
      self->require_port_count_file = file;
      if (self->mode == APX_CLIENT_MODE)
      {
        self->require_port_count_data_state = APX_DATA_STATE_WAITING_FOR_FILE_DATA;
      }
      MUTEX_UNLOCK(self->lock);
      retval = request_remote_file_open(file);
      break;
    default:
      retval = APX_NOT_IMPLEMENTED_ERROR;
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_node_instance_set_server(apx_node_instance_t *self, struct apx_server_tag *server)
{
  if (self != NULL)
  {
    self->server = server;
  }
}

struct apx_server_tag *apx_node_instance_get_server(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->server;
  }
  return NULL;
}

apx_file_t *apx_node_instance_get_definition_file(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    return self->definition_file;
  }
  return NULL;
}

apx_error_t apx_node_instance_write_provide_port_data(
  apx_node_instance_t *self, apx_size_t offset, uint8_t const *data, apx_size_t size)
{
  if (self != NULL)
  {
    return remote_route_provide_port_data(self, offset, data, size);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_create_static_node(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node)
{
  if (out_node == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *out_node = NULL;
  apx_error_t rc = apx_static_node_validate_desc(desc, handlers);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  apx_node_instance_t *node = apx_node_instance_new(APX_CLIENT_MODE, desc->name);
  if (node == NULL)
  {
    return APX_MEM_ERROR;
  }
  if (node->name == NULL)
  {
    apx_node_instance_delete(node);
    return APX_MEM_ERROR;
  }
  node->is_static = true;
  apx_node_instance_set_version(node, desc->major_version, desc->minor_version);
  node->num_provide_ports = desc->num_provide_ports;
  node->num_require_ports = desc->num_require_ports;
  node->static_require_offsets_u16 = desc->require_port_offsets_u16;
  node->static_require_offsets_u32 = desc->require_port_offsets_u32;
  if (handlers != NULL)
  {
    node->static_handlers = *handlers;
  }
  if (desc->signature_type != RMF_SIGNATURE_TYPE_NONE)
  {
    rc = apx_node_instance_set_signature(node, desc->signature_type, desc->signature_data);
  }
  if (rc == APX_NO_ERROR)
  {
    if (desc->compressed_definition_data != NULL)
    {
      node->const_compressed_definition_data = desc->compressed_definition_data;
      node->compressed_definition_size = desc->compressed_definition_size;
      node->uncompressed_definition_size =
        (desc->definition_data != NULL) ? desc->definition_size : desc->uncompressed_definition_size;
    }
    else
    {
      node->uncompressed_definition_size = desc->definition_size;
    }
    rc = apx_node_instance_init_empty_node_data(node);
  }
  if ((rc == APX_NO_ERROR) && (desc->definition_data != NULL))
  {
    rc = apx_node_data_set_const_definition_data(node->node_data, desc->definition_data, desc->definition_size);
  }
  if ((rc == APX_NO_ERROR) && desc->has_definition_sha256)
  {
    apx_node_data_set_checksum_data(node->node_data, RMF_DIGEST_TYPE_SHA256, &desc->definition_sha256[0]);
  }
  if ((rc == APX_NO_ERROR) && (desc->provide_data_size > 0u))
  {
    rc = apx_node_data_create_provide_port_data(
      node->node_data, desc->num_provide_ports, desc->provide_init_data, desc->provide_data_size);
  }
  if ((rc == APX_NO_ERROR) && (desc->require_data_size > 0u))
  {
    rc = apx_node_data_create_require_port_data(
      node->node_data, desc->num_require_ports, desc->require_init_data, desc->require_data_size);
  }
  if ((rc == APX_NO_ERROR) && (desc->major_version == 1) && (desc->minor_version >= 3))
  {
    if (desc->num_provide_ports > 0u)
    {
      rc = apx_node_data_create_provide_port_connection_count_buffer(node->node_data, desc->num_provide_ports);
    }
    if ((rc == APX_NO_ERROR) && (desc->num_require_ports > 0u))
    {
      rc = apx_node_data_create_require_port_connection_count_buffer(node->node_data, desc->num_require_ports);
    }
  }
  if (rc != APX_NO_ERROR)
  {
    apx_node_instance_delete(node);
    return rc;
  }
  *out_node = node;
  return APX_NO_ERROR;
}

bool apx_node_instance_is_static(apx_node_instance_t const *self) { return (self != NULL) ? self->is_static : false; }

bool apx_node_instance_has_compressed_definition(apx_node_instance_t const *self)
{
  return get_compressed_definition_data(self) != NULL;
}

bool apx_node_instance_is_client_connected(apx_node_instance_t const *self)
{
  if ((self == NULL) || (self->mode != APX_CLIENT_MODE))
  {
    return false;
  }
  apx_node_instance_t *mutable_self = (apx_node_instance_t *)self;
  MUTEX_LOCK(mutable_self->lock);
  apx_file_t *def_file = self->definition_file;
  apx_file_t *prov_file = self->provide_port_data_file;
  apx_data_state_t const def_state = self->definition_data_state;
  apx_data_state_t const prov_state = self->provide_port_data_state;
  apx_data_state_t const req_state = self->require_port_data_state;
  apx_data_state_t const prov_cnt_state = self->provide_port_count_data_state;
  apx_data_state_t const req_cnt_state = self->require_port_count_data_state;
  MUTEX_UNLOCK(mutable_self->lock);

  if ((def_file == NULL) || (def_state == APX_DATA_STATE_DISCONNECTED))
  {
    return false;
  }
  if (apx_node_instance_has_provide_port_data(self))
  {
    if ((prov_file == NULL) || !apx_file_is_open(prov_file) || (prov_state != APX_DATA_STATE_SYNCHRONIZED))
    {
      return false;
    }
  }
  if (apx_node_instance_has_require_port_data(self))
  {
    if (req_state != APX_DATA_STATE_SYNCHRONIZED)
    {
      return false;
    }
  }
  if (apx_node_instance_has_provide_port_count_data(self))
  {
    if (prov_cnt_state != APX_DATA_STATE_SYNCHRONIZED)
    {
      return false;
    }
  }
  if (apx_node_instance_has_require_port_count_data(self))
  {
    if (req_cnt_state != APX_DATA_STATE_SYNCHRONIZED)
    {
      return false;
    }
  }
  if (!apx_node_instance_has_provide_port_data(self) && !apx_node_instance_has_require_port_data(self))
  {
    apx_file_manager_t *fm = apx_file_get_file_manager(def_file);
    if ((fm == NULL) || !apx_file_manager_shared_is_connected(&fm->shared))
    {
      return false;
    }
  }
  return true;
}

void apx_node_instance_on_client_disconnected(apx_node_instance_t *self)
{
  if ((self != NULL) && (self->mode == APX_CLIENT_MODE))
  {
    apx_size_t const num_provide = self->num_provide_ports;
    apx_size_t const num_require = self->num_require_ports;
    bool prov_stack[64];
    bool req_stack[64];
    bool *prov_was_nonzero = NULL;
    bool *req_was_nonzero = NULL;
    bool prov_heap = false;
    bool req_heap = false;

    if ((self->node_data != NULL) && (num_provide > 0u))
    {
      if (num_provide <= 64u)
      {
        prov_was_nonzero = &prov_stack[0];
      }
      else
      {
        prov_was_nonzero = (bool *)malloc(sizeof(bool) * num_provide);
        prov_heap = (prov_was_nonzero != NULL);
      }
      if (prov_was_nonzero != NULL)
      {
        for (apx_size_t i = 0u; i < num_provide; ++i)
        {
          prov_was_nonzero[i] =
            (apx_node_data_get_provide_port_connection_count(self->node_data, (apx_port_id_t)i) > 0u);
        }
      }
    }
    if ((self->node_data != NULL) && (num_require > 0u))
    {
      if (num_require <= 64u)
      {
        req_was_nonzero = &req_stack[0];
      }
      else
      {
        req_was_nonzero = (bool *)malloc(sizeof(bool) * num_require);
        req_heap = (req_was_nonzero != NULL);
      }
      if (req_was_nonzero != NULL)
      {
        for (apx_size_t i = 0u; i < num_require; ++i)
        {
          req_was_nonzero[i] =
            (apx_node_data_get_require_port_connection_count(self->node_data, (apx_port_id_t)i) > 0u);
        }
      }
    }

    MUTEX_LOCK(self->lock);
    self->definition_file = NULL;
    self->provide_port_data_file = NULL;
    self->require_port_data_file = NULL;
    self->provide_port_count_file = NULL;
    self->require_port_count_file = NULL;
    self->definition_data_state = APX_DATA_STATE_DISCONNECTED;
    self->provide_port_data_state = APX_DATA_STATE_DISCONNECTED;
    self->require_port_data_state = APX_DATA_STATE_DISCONNECTED;
    self->provide_port_count_data_state = APX_DATA_STATE_DISCONNECTED;
    self->require_port_count_data_state = APX_DATA_STATE_DISCONNECTED;
    MUTEX_UNLOCK(self->lock);

    if (self->node_data != NULL)
    {
      apx_node_data_clear_port_connection_counts(self->node_data);
    }

    apx_connection_base_t *parent_conn = (self->parent != NULL) ? apx_node_manager_get_connection(self->parent) : NULL;

    if (prov_was_nonzero != NULL)
    {
      for (apx_size_t i = 0u; i < num_provide; ++i)
      {
        if (prov_was_nonzero[i])
        {
          if (self->is_static)
          {
            if (self->static_handlers.on_provide_port_count_written != NULL)
            {
              self->static_handlers.on_provide_port_count_written(self->static_handlers.arg, (apx_port_id_t)i, 1u);
            }
          }
          else if ((parent_conn != NULL) && (self->provide_ports != NULL))
          {
            apx_connection_base_port_count_change_notification(parent_conn, &self->provide_ports[i], 0u);
          }
        }
      }
    }

    if (req_was_nonzero != NULL)
    {
      for (apx_size_t i = 0u; i < num_require; ++i)
      {
        if (req_was_nonzero[i])
        {
          if (self->is_static)
          {
            if (self->static_handlers.on_require_port_count_written != NULL)
            {
              self->static_handlers.on_require_port_count_written(self->static_handlers.arg, (apx_port_id_t)i, 1u);
            }
          }
          else if ((parent_conn != NULL) && (self->require_ports != NULL))
          {
            apx_connection_base_port_count_change_notification(parent_conn, &self->require_ports[i], 0u);
          }
        }
      }
    }

    if (prov_heap)
    {
      free(prov_was_nonzero);
    }
    if (req_heap)
    {
      free(req_was_nonzero);
    }
  }
}

// FileNotificationHandler API

apx_error_t apx_node_instance_vfile_open_notify(void *arg, apx_file_t *file)
{
  return file_open_notify((apx_node_instance_t *)arg, file);
}

apx_error_t apx_node_instance_vfile_close_notify(void *arg, apx_file_t *file)
{
  apx_node_instance_t *self = (apx_node_instance_t *)arg;
  if (file == self->definition_file && apx_node_instance_get_definition_data_state(self) != APX_DATA_STATE_SYNCHRONIZED)
  {
    apx_node_manager_reject_definition(
      self->parent, file, APX_DEFINITION_STAGE_TRANSFER, APX_DATA_NOT_COMPLETE_ERROR, APX_DATA_NOT_COMPLETE_ERROR);
    return APX_NO_ERROR;
  }
  return APX_NOT_IMPLEMENTED_ERROR;
}

apx_error_t apx_node_instance_vfile_write_notify(
  void *arg, apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  return file_write_notify((apx_node_instance_t *)arg, file, offset, data, size);
}

// Port Connector Change API
apx_port_connector_change_table_t *apx_node_instance_get_require_port_connector_changes(
  apx_node_instance_t *self, bool auto_create)
{
  if ((self != NULL) && (self->num_require_ports > 0))
  {
    if ((self->require_port_changes == NULL) && (auto_create))
    {
      self->require_port_changes = apx_port_connector_change_table_new((int32_t)self->num_require_ports);
      if ((self->require_port_changes != NULL) && (self->server != NULL))
      {
        apx_server_insert_modified_node_instance(self->server, self);
      }
    }
    return self->require_port_changes;
  }
  return (apx_port_connector_change_table_t *)NULL;
}

apx_port_connector_change_table_t *apx_node_instance_get_provide_port_connector_changes(
  apx_node_instance_t *self, bool auto_create)
{
  if ((self != NULL) && (self->num_provide_ports > 0))
  {
    if ((self->provide_port_changes == NULL) && (auto_create))
    {
      self->provide_port_changes = apx_port_connector_change_table_new((int32_t)self->num_provide_ports);
      if ((self->provide_port_changes != NULL) && (self->server != NULL))
      {
        apx_server_insert_modified_node_instance(self->server, self);
      }
    }
    return self->provide_port_changes;
  }
  return (apx_port_connector_change_table_t *)NULL;
}

void apx_node_instance_clear_require_port_connector_changes(apx_node_instance_t *self, bool release_memory)
{
  if (self != NULL)
  {
    if (release_memory && (self->require_port_changes != NULL))
    {
      apx_port_connector_change_table_delete(self->require_port_changes);
    }
    self->require_port_changes = (apx_port_connector_change_table_t *)NULL;
  }
}

void apx_node_instance_clear_provide_port_connector_changes(apx_node_instance_t *self, bool release_memory)
{
  if (self != NULL)
  {
    if (release_memory && (self->provide_port_changes != NULL))
    {
      apx_port_connector_change_table_delete(self->provide_port_changes);
    }
    self->provide_port_changes = (apx_port_connector_change_table_t *)NULL;
  }
}

apx_error_t apx_node_instance_handle_require_ports_disconnected(
  apx_node_instance_t *self, apx_port_connector_change_table_t *connector_changes)
{
  if ((self != NULL) && (connector_changes != NULL))
  {
    apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(self);
    adt_ary_t affected_providers;
    adt_ary_create(&affected_providers, NULL);
    apx_node_instance_begin_batch(self);
    for (apx_port_id_t require_port_id = 0; require_port_id < num_require_ports; require_port_id++)
    {
      apx_port_instance_t *require_port;
      apx_port_connector_change_entry_t *entry =
        apx_port_connector_change_table_get_entry(connector_changes, require_port_id);
      require_port = apx_node_instance_get_require_port(self, require_port_id);
      assert(require_port != NULL);
      assert(entry != NULL);
      assert(entry->count <= 0);
      if (entry->count < 0)
      {
        int32_t const num_disconnected = -entry->count;
        for (int32_t i = 0; i < num_disconnected; i++)
        {
          apx_error_t result;
          apx_port_id_t provide_port_id;
          apx_node_instance_t *provide_node_instance;
          apx_port_instance_t *provide_port = apx_port_connector_change_entry_get(entry, i);
          assert(provide_port != NULL);
          provide_node_instance = provide_port->parent;
          assert(provide_node_instance != NULL);
          if (adt_ary_index_of(&affected_providers, (void *)provide_node_instance) < 0)
          {
            apx_node_instance_begin_batch(provide_node_instance);
            adt_ary_push(&affected_providers, (void *)provide_node_instance);
          }
          provide_port_id = apx_port_instance_port_id(provide_port);
          apx_node_instance_lock_port_connector_table(provide_node_instance);
          result = remove_provide_port_connector(provide_node_instance, provide_port_id, require_port);
          apx_port_count_t new_provide_count = 0u;
          if (provide_node_instance->connector_table != NULL)
          {
            int32_t const length =
              apx_port_connector_list_length(&provide_node_instance->connector_table[provide_port_id]);
            new_provide_count = apx_cap_port_count(length);
          }
          apx_node_instance_unlock_port_connector_table(provide_node_instance);
          if (result != APX_NO_ERROR)
          {
            apx_node_instance_end_batch(self);
            int32_t const num_prov = adt_ary_length(&affected_providers);
            for (int32_t j = 0; j < num_prov; j++)
            {
              apx_node_instance_t *prov = (apx_node_instance_t *)adt_ary_value(&affected_providers, j);
              if (prov != NULL)
              {
                apx_node_instance_end_batch(prov);
              }
            }
            adt_ary_destroy(&affected_providers);
            return result;
          }
          apx_node_instance_send_provide_port_count_data(provide_node_instance, provide_port_id, new_provide_count);
        }
        apx_port_count_t new_require_count = apx_port_connector_change_entry_get_connection_count(entry);
        apx_node_instance_send_require_port_count_data(self, require_port_id, new_require_count);
      }
      else
      {
        assert(entry->count == 0);
      }
    }
    apx_node_instance_end_batch(self);
    int32_t const num_prov = adt_ary_length(&affected_providers);
    for (int32_t i = 0; i < num_prov; i++)
    {
      apx_node_instance_t *prov = (apx_node_instance_t *)adt_ary_value(&affected_providers, i);
      if (prov != NULL)
      {
        apx_node_instance_end_batch(prov);
      }
    }
    adt_ary_destroy(&affected_providers);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_handle_provide_ports_disconnected(
  apx_node_instance_t *self, apx_port_connector_change_table_t *connector_changes)
{
  if ((self != NULL) && (connector_changes != NULL))
  {
    apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(self);
    apx_node_instance_begin_batch(self);
    apx_node_instance_lock_port_connector_table(self);
    for (apx_port_id_t provide_port_id = 0u; provide_port_id < num_provide_ports; provide_port_id++)
    {
      apx_port_connector_change_entry_t *entry =
        apx_port_connector_change_table_get_entry(connector_changes, provide_port_id);
      assert(entry != NULL);
      if (entry->count < 0)
      {
        int32_t const num_disconnected = -entry->count;
        for (int32_t i = 0; i < num_disconnected; i++)
        {
          apx_port_instance_t *require_port = apx_port_connector_change_entry_get(entry, i);
          assert(require_port != NULL);
          apx_error_t result = remove_provide_port_connector(self, provide_port_id, require_port);
          if (result != APX_NO_ERROR)
          {
            apx_node_instance_unlock_port_connector_table(self);
            apx_node_instance_end_batch(self);
            return result;
          }
        }
        apx_port_count_t const new_provide_count = apx_port_connector_change_entry_get_connection_count(entry);
        apx_node_instance_send_provide_port_count_data(self, provide_port_id, new_provide_count);
      }
    }
    apx_node_instance_unlock_port_connector_table(self);
    apx_node_instance_end_batch(self);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

// Data Routing API
apx_error_t apx_node_instance_handle_require_port_connected_to_provide_port(
  apx_port_instance_t *require_port, apx_port_instance_t *provide_port)
{
  if ((require_port != NULL) && (provide_port != NULL))
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_node_instance_t *require_node;
    apx_node_instance_t *provide_node;
    apx_port_id_t provide_port_id;
    require_node = require_port->parent;
    (void)require_node;
    provide_node = provide_port->parent;
    provide_port_id = apx_port_instance_port_id(provide_port);
    assert(require_node != NULL);
    assert(provide_node != NULL);
    assert(provide_port_id < apx_node_instance_get_num_provide_ports(provide_node));
    MUTEX_LOCK(provide_node->lock);
    if (provide_node->connector_table != NULL)
    {
      apx_port_connector_list_t *connectors = &provide_node->connector_table[provide_port_id];
      retval = apx_port_connector_list_insert(connectors, require_port);
    }
    else
    {
      retval = APX_NULL_PTR_ERROR;
    }
    MUTEX_UNLOCK(provide_node->lock);
    if (retval == APX_NO_ERROR)
    {
      retval = route_provide_port_data_to_require_port(provide_port, require_port, false);
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_handle_provide_port_connected_to_require_port(
  apx_port_instance_t *provide_port, apx_port_instance_t *require_port)
{
  if ((provide_port != NULL) && (require_port != NULL) && (provide_port->parent != NULL) &&
    (require_port->parent != NULL))
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_node_instance_t *provide_node = provide_port->parent;
    apx_port_id_t provide_port_id = apx_port_instance_port_id(provide_port);
    assert(provide_port_id < provide_node->num_provide_ports);
    assert(provide_node->connector_table != NULL);
    retval = apx_port_connector_list_insert(&provide_node->connector_table[provide_port_id], require_port);
    if (retval == APX_NO_ERROR)
    {
      retval = route_provide_port_data_to_require_port(provide_port, require_port, true);
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_handle_require_port_disconnected_from_provide_port(
  apx_port_instance_t *require_port, apx_port_instance_t *provide_port)
{
  (void)require_port;
  (void)provide_port;
  return APX_NO_ERROR;
}

// ConnectorTable API
apx_error_t apx_node_instance_build_connector_table(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_size_t const num_provide_ports = self->num_provide_ports;
    if (num_provide_ports > 0u)
    {
      apx_port_id_t port_id;
      size_t alloc_size = num_provide_ports * sizeof(apx_port_connector_list_t);
      MUTEX_LOCK(self->lock);
      self->connector_table = (apx_port_connector_list_t *)malloc(alloc_size);
      if (self->connector_table != NULL)
      {
        for (port_id = 0; port_id < num_provide_ports; port_id++)
        {
          apx_port_connector_list_create(&self->connector_table[port_id]);
        }
      }
      else
      {
        retval = APX_MEM_ERROR;
      }
      MUTEX_UNLOCK(self->lock);
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_node_instance_lock_port_connector_table(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
  }
}

void apx_node_instance_unlock_port_connector_table(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    MUTEX_UNLOCK(self->lock);
  }
}

apx_port_connector_list_t *apx_node_instance_get_provide_port_connectors(
  apx_node_instance_t *self, apx_port_id_t port_id)
{
  if ((self != NULL) && (port_id < self->num_provide_ports))
  {
    assert(self->connector_table != NULL);
    return &self->connector_table[port_id];
  }
  return NULL;
}
/*
apx_error_t apx_node_instance_insert_provide_port_connector(apx_node_instance_t* self, apx_port_id_t provide_port_id,
apx_port_instance_t* require_port)
{
   return APX_NOT_IMPLEMENTED_ERROR;
}

apx_error_t apx_node_instance_remove_provide_port_connector(apx_node_instance_t* self, apx_port_id_t provide_port_id,
apx_port_instance_t* require_port)
{
   return APX_NOT_IMPLEMENTED_ERROR;
}
*/

void apx_node_instance_clear_connector_table(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    if (self->connector_table != NULL)
    {
      for (apx_size_t port_id = 0u; port_id < self->num_provide_ports; port_id++)
      {
        apx_port_connector_list_clear(&self->connector_table[port_id]);
      }
    }
    MUTEX_UNLOCK(self->lock);
  }
}

void apx_node_instance_set_version(apx_node_instance_t *self, int32_t major_version, int32_t minor_version)
{
  if (self != NULL)
  {
    self->major_version = major_version;
    self->minor_version = minor_version;
  }
}

int32_t apx_node_instance_get_major_version(const apx_node_instance_t *self)
{
  if (self != NULL)
  {
    return self->major_version;
  }
  return 0;
}

int32_t apx_node_instance_get_minor_version(const apx_node_instance_t *self)
{
  if (self != NULL)
  {
    return self->minor_version;
  }
  return 0;
}

apx_file_t *apx_node_instance_get_provide_port_count_file(const apx_node_instance_t *self)
{
  if (self != NULL)
  {
    return self->provide_port_count_file;
  }
  return NULL;
}

apx_file_t *apx_node_instance_get_require_port_count_file(const apx_node_instance_t *self)
{
  if (self != NULL)
  {
    return self->require_port_count_file;
  }
  return NULL;
}

void apx_node_instance_set_provide_port_count_file(apx_node_instance_t *self, apx_file_t *file)
{
  if (self != NULL)
  {
    self->provide_port_count_file = file;
  }
}

void apx_node_instance_set_require_port_count_file(apx_node_instance_t *self, apx_file_t *file)
{
  if (self != NULL)
  {
    self->require_port_count_file = file;
  }
}

apx_port_instance_t *apx_node_instance_find_port_by_name(apx_node_instance_t const *self, char const *name)
{
  if ((self != NULL) && (name != NULL))
  {
    apx_size_t port_id;
    if (self->num_provide_ports > 0)
    {
      for (port_id = 0u; port_id < self->num_provide_ports; port_id++)
      {
        apx_port_instance_t *port_instance = &self->provide_ports[port_id];
        char const *port_name = apx_port_instance_name(port_instance);
        if ((port_name != NULL) && (strcmp(port_name, name) == 0))
        {
          return port_instance;
        }
      }
    }
    if (self->num_require_ports > 0)
    {
      for (port_id = 0u; port_id < self->num_require_ports; port_id++)
      {
        apx_port_instance_t *port_instance = &self->require_ports[port_id];
        char const *port_name = apx_port_instance_name(port_instance);
        if ((port_name != NULL) && (strcmp(port_name, name) == 0))
        {
          return port_instance;
        }
      }
    }
  }
  return NULL;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t calc_init_data_size(apx_port_instance_t *port_list, apx_size_t num_ports, apx_size_t *total_size)
{
  if ((port_list == NULL) || (num_ports == 0))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *total_size = 0u;
  for (apx_size_t port_id = 0u; port_id < num_ports; port_id++)
  {
    apx_size_t data_size = apx_port_instance_data_size(&port_list[port_id]);
    assert(data_size > 0u);
    *total_size += data_size;
  }
  return APX_NO_ERROR;
}

static apx_error_t create_definition_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info)
{
  assert(self->node_data != NULL);
  char file_name[RMF_MAX_FILE_NAME_SIZE + 1];
  uint8_t digest_data[RMF_SHA256_SIZE];
  uint8_t const *compressed_data = get_compressed_definition_data(self);
  apx_size_t const logical_size = apx_node_instance_get_definition_size(self);
  uint32_t const file_size =
    (compressed_data != NULL) ? (uint32_t)self->compressed_definition_size : (uint32_t)logical_size;
  if ((self->name == NULL) || ((strlen(self->name) + strlen(".apx")) > RMF_MAX_FILE_NAME_SIZE))
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  strcpy(file_name, self->name);
  strcat(file_name, ".apx");

  apx_error_t result = APX_NO_ERROR;
  if (apx_node_data_get_checksum_type(self->node_data) == RMF_DIGEST_TYPE_SHA256)
  {
    memcpy(&digest_data[0], apx_node_data_get_checksum_data(self->node_data), RMF_SHA256_SIZE);
  }
  else
  {
    uint8_t const *def_bytes = apx_node_instance_get_definition_data(self);
    if ((def_bytes == NULL) || (logical_size == 0u))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    result = apx_crypto_sha256(def_bytes, (size_t)logical_size, &digest_data[0]);
  }
  if (result != APX_NO_ERROR)
  {
    return result;
  }
  result = rmf_file_info_create(
    file_info, RMF_INVALID_ADDRESS, file_size, file_name, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_SHA256, &digest_data[0]);
  if (result == APX_NO_ERROR && self->signature_type != RMF_SIGNATURE_TYPE_NONE)
  {
    result = rmf_file_info_set_signature(file_info, self->signature_type, self->signature_data);
  }
  if (result == APX_NO_ERROR && (compressed_data != NULL))
  {
    rmf_file_info_set_compression(file_info, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, logical_size);
  }
  return result;
}

static apx_error_t create_provide_port_data_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info)
{
  assert((self != NULL) && (file_info != NULL));
  apx_size_t const data_size = (self->provide_port_init_data_size > 0u) ?
    self->provide_port_init_data_size :
    ((self->node_data != NULL) ? apx_node_data_provide_port_data_size(self->node_data) : 0u);
  assert(data_size > 0u);
  char file_name[RMF_MAX_FILE_NAME_SIZE + 1];
  strcpy(file_name, self->name);
  strcat(file_name, APX_PROVIDE_PORT_DATA_EXT);
  return rmf_file_info_create(
    file_info, RMF_INVALID_ADDRESS, data_size, file_name, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_NONE, NULL);
}

static apx_error_t create_require_port_data_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info)
{
  assert((self != NULL) && (file_info != NULL));
  apx_size_t const data_size = (self->require_port_init_data_size > 0u) ?
    self->require_port_init_data_size :
    ((self->node_data != NULL) ? apx_node_data_require_port_data_size(self->node_data) : 0u);
  assert(data_size > 0u);
  char file_name[RMF_MAX_FILE_NAME_SIZE + 1];
  strcpy(file_name, self->name);
  strcat(file_name, APX_REQUIRE_PORT_DATA_EXT);
  return rmf_file_info_create(
    file_info, RMF_INVALID_ADDRESS, data_size, file_name, RMF_FILE_TYPE_FIXED, RMF_DIGEST_TYPE_NONE, NULL);
}

static apx_error_t create_provide_port_count_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info)
{
  assert((self != NULL) && (file_info != NULL) && (self->node_data != NULL));
  char file_name[RMF_MAX_FILE_NAME_SIZE + 1];
  apx_size_t count_data_size = apx_node_data_provide_port_connection_count_data_size(self->node_data);
  assert(count_data_size > 0u);
  strcpy(file_name, self->name);
  strcat(file_name, APX_PROVIDE_PORT_COUNT_EXT);
  return rmf_file_info_create(file_info, RMF_INVALID_ADDRESS, (uint32_t)count_data_size, file_name, RMF_FILE_TYPE_FIXED,
    RMF_DIGEST_TYPE_NONE, NULL);
}

static apx_error_t create_require_port_count_file_info(apx_node_instance_t *self, rmf_file_info_t *file_info)
{
  assert((self != NULL) && (file_info != NULL) && (self->node_data != NULL));
  char file_name[RMF_MAX_FILE_NAME_SIZE + 1];
  apx_size_t count_data_size = apx_node_data_require_port_connection_count_data_size(self->node_data);
  assert(count_data_size > 0u);
  strcpy(file_name, self->name);
  strcat(file_name, APX_REQUIRE_PORT_COUNT_EXT);
  return rmf_file_info_create(file_info, RMF_INVALID_ADDRESS, (uint32_t)count_data_size, file_name, RMF_FILE_TYPE_FIXED,
    RMF_DIGEST_TYPE_NONE, NULL);
}

static apx_error_t file_open_notify(apx_node_instance_t *self, apx_file_t *file)
{
  if ((file != NULL) && (self != NULL) && (self->node_data != NULL))
  {
    apx_file_manager_t *file_manager = apx_file_get_file_manager(file);
    if (file_manager != NULL)
    {
      apx_error_t retval = APX_NO_ERROR;
      apx_file_type_t file_type = apx_file_get_apx_file_type(file);
      uint32_t address = apx_file_get_address_without_flags(file);
      switch (file_type)
      {
      case APX_DEFINITION_FILE_TYPE:
        retval = send_definition_data_to_file_manager(self, file_manager, address);
        if ((retval == APX_NO_ERROR) && (self->mode == APX_CLIENT_MODE))
        {
          apx_node_instance_set_definition_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
        }
        break;
      case APX_PROVIDE_PORT_DATA_FILE_TYPE:
        retval = send_provide_port_data_to_file_manager(self, file_manager, address);
        if ((retval == APX_NO_ERROR) && (self->mode == APX_CLIENT_MODE))
        {
          apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
        }
        break;
      case APX_REQUIRE_PORT_DATA_FILE_TYPE:
        if (self->mode == APX_SERVER_MODE)
        {
          if (self->server != NULL)
          {
            if (!self->require_ports_connected)
            {
              retval = connect_require_ports_to_server(self);
              if (retval == APX_NO_ERROR)
              {
                self->require_ports_connected = true;
              }
            }
            if (retval == APX_NO_ERROR)
            {
              apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
              retval = send_require_port_data_to_file_manager(self, file_manager, address);
            }
          }
          else
          {
            apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
            retval = send_require_port_data_to_file_manager(self, file_manager, address);
          }
        }
        break;
      case APX_PROVIDE_PORT_COUNT_FILE_TYPE:
        retval = send_provide_port_count_data_to_file_manager(self, file_manager, address);
        break;
      case APX_REQUIRE_PORT_COUNT_FILE_TYPE:
        retval = send_require_port_count_data_to_file_manager(self, file_manager, address);
        break;
      default:
        retval = APX_UNSUPPORTED_ERROR;
      }
      return retval;
    }
  }
  return APX_NULL_PTR_ERROR;
}

static apx_error_t send_definition_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address)
{
  uint8_t const *compressed_data = get_compressed_definition_data(self);
  if (compressed_data != NULL)
  {
    return apx_file_manager_send_local_const_data(
      file_manager, address, compressed_data, self->compressed_definition_size);
  }
  uint8_t const *definition_data = apx_node_data_get_definition_data(self->node_data);
  apx_size_t const definition_size = apx_node_data_definition_data_size(self->node_data);
  return apx_file_manager_send_local_const_data(file_manager, address, definition_data, definition_size);
}

static apx_error_t send_provide_port_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address)
{
  uint8_t *snapshot = apx_node_data_take_provide_port_data_snapshot(self->node_data);
  apx_size_t const provide_port_data_size = apx_node_data_provide_port_data_size(self->node_data);
  if (snapshot == NULL)
  {
    return APX_MEM_ERROR;
  }
  return apx_file_manager_send_local_data(file_manager, address, snapshot, provide_port_data_size);
}

static apx_error_t send_require_port_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address)
{
  uint8_t *snapshot = apx_node_data_take_require_port_data_snapshot(self->node_data);
  apx_size_t const require_port_data_size = apx_node_data_require_port_data_size(self->node_data);
  if (snapshot == NULL)
  {
    return APX_MEM_ERROR;
  }
  return apx_file_manager_send_local_data(file_manager, address, snapshot, require_port_data_size);
}

static apx_error_t send_provide_port_count_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address)
{
  apx_size_t const provide_port_count_data_size =
    apx_node_data_provide_port_connection_count_data_size(self->node_data);
  if (provide_port_count_data_size > 0u)
  {
    uint8_t *snapshot = apx_node_data_take_provide_port_count_data_snapshot(self->node_data);
    if (snapshot == NULL)
    {
      return APX_MEM_ERROR;
    }
    return apx_file_manager_send_local_data(file_manager, address, snapshot, provide_port_count_data_size);
  }
  return APX_NO_ERROR;
}

static apx_error_t send_require_port_count_data_to_file_manager(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, uint32_t address)
{
  apx_size_t const require_port_count_data_size =
    apx_node_data_require_port_connection_count_data_size(self->node_data);
  if (require_port_count_data_size > 0u)
  {
    uint8_t *snapshot = apx_node_data_take_require_port_count_data_snapshot(self->node_data);
    if (snapshot == NULL)
    {
      return APX_MEM_ERROR;
    }
    return apx_file_manager_send_local_data(file_manager, address, snapshot, require_port_count_data_size);
  }
  return APX_NO_ERROR;
}


static void set_file_notification_handler(apx_node_instance_t *self, apx_file_t *file)
{
  apx_file_notification_handler_t handler;

  assert((self != NULL) && (file != NULL));
  memset(&handler, 0, sizeof(handler));
  handler.arg = (void *)self;
  handler.open_notify = apx_node_instance_vfile_open_notify;
  handler.close_notify = apx_node_instance_vfile_close_notify;
  handler.write_notify = apx_node_instance_vfile_write_notify;
  apx_file_set_notification_handler(file, &handler);
}

static apx_error_t file_write_notify(
  apx_node_instance_t *self, apx_file_t *file, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  apx_error_t retval = APX_NO_ERROR;
  switch (apx_file_get_apx_file_type(file))
  {
  case APX_DEFINITION_FILE_TYPE:
    retval = process_remote_write_definition_data(self, offset, data, size);
    break;
  case APX_PROVIDE_PORT_DATA_FILE_TYPE:
    if (self->mode == APX_SERVER_MODE)
    {
      retval = process_remote_write_provide_port_data(self, file, offset, data, size);
    }
    else
    {
      retval = APX_UNSUPPORTED_ERROR;
    }
    break;
  case APX_REQUIRE_PORT_DATA_FILE_TYPE:
    retval = process_remote_write_require_port_data(self, offset, data, size);
    break;
  case APX_PROVIDE_PORT_COUNT_FILE_TYPE:
    retval = process_remote_write_provide_port_count_data(self, offset, data, size);
    break;
  case APX_REQUIRE_PORT_COUNT_FILE_TYPE:
    retval = process_remote_write_require_port_count_data(self, offset, data, size);
    break;
  default:
    retval = APX_NOT_IMPLEMENTED_ERROR;
  }
  return retval;
}

static apx_error_t process_remote_write_definition_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  apx_error_t retval = apx_node_data_write_definition_data(self->node_data, offset, data, size);
  if (retval == APX_NO_ERROR)
  {
    assert(self->parent != NULL);
    retval = apx_node_manager_on_definition_data_written(self->parent, self, offset, size);
  }
  return retval;
}

static apx_error_t process_remote_write_require_port_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  if (apx_node_instance_get_require_port_data_state(self) == APX_DATA_STATE_WAITING_FOR_FILE_DATA)
  {
    apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
  }
  apx_error_t retval = apx_node_data_write_require_port_data(self->node_data, offset, data, size);
  if ((retval == APX_NO_ERROR) && (self->mode == APX_CLIENT_MODE))
  {
    if (self->is_static)
    {
      retval = dispatch_static_require_port_write(self, offset, data, size);
    }
    else
    {
      assert(self->parent != NULL);
      retval = trigger_require_port_write_callbacks(self, offset, data, size);
    }
  }
  return retval;
}

static apx_error_t process_remote_write_provide_port_count_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  if ((self != NULL) && (self->node_data != NULL))
  {
    bool const notify_dynamic = (!self->is_static) && (self->mode == APX_CLIENT_MODE) && (self->provide_ports != NULL);
    apx_size_t const entry_size = (apx_size_t)sizeof(apx_port_count_t);
    apx_port_id_t const first_port = (apx_port_id_t)(offset / entry_size);
    apx_size_t num_ports = (size >= entry_size) ? (size / entry_size) : 0u;
    if (first_port >= self->num_provide_ports)
    {
      num_ports = 0u;
    }
    else if ((first_port + num_ports) > self->num_provide_ports)
    {
      num_ports = self->num_provide_ports - first_port;
    }

    apx_port_count_t old_stack[64];
    apx_port_count_t *old_counts = NULL;
    bool old_heap = false;
    if (notify_dynamic && (num_ports > 0u))
    {
      if (num_ports <= 64u)
      {
        old_counts = &old_stack[0];
      }
      else
      {
        old_counts = (apx_port_count_t *)malloc(sizeof(apx_port_count_t) * num_ports);
        old_heap = (old_counts != NULL);
      }
      if (old_counts != NULL)
      {
        for (apx_size_t i = 0u; i < num_ports; ++i)
        {
          old_counts[i] =
            apx_node_data_get_provide_port_connection_count(self->node_data, first_port + (apx_port_id_t)i);
        }
      }
    }

    apx_error_t const rc = apx_node_data_write_provide_port_count_data(self->node_data, offset, data, size);
    if ((rc == APX_NO_ERROR) && (self->mode == APX_CLIENT_MODE))
    {
      set_provide_port_count_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
      if (self->is_static)
      {
        dispatch_static_port_count_write(
          self->static_handlers.on_provide_port_count_written, self->static_handlers.arg, offset, size);
      }
      else if ((old_counts != NULL) && (self->parent != NULL))
      {
        apx_connection_base_t *parent_conn = apx_node_manager_get_connection(self->parent);
        if (parent_conn != NULL)
        {
          for (apx_size_t i = 0u; i < num_ports; ++i)
          {
            apx_port_id_t const port_id = first_port + (apx_port_id_t)i;
            apx_port_count_t const new_count =
              apx_node_data_get_provide_port_connection_count(self->node_data, port_id);
            if (new_count != old_counts[i])
            {
              apx_connection_base_port_count_change_notification(parent_conn, &self->provide_ports[port_id], new_count);
            }
          }
        }
      }
    }
    if (old_heap)
    {
      free(old_counts);
    }
    return rc;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t process_remote_write_require_port_count_data(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  if ((self != NULL) && (self->node_data != NULL))
  {
    bool const notify_dynamic = (!self->is_static) && (self->mode == APX_CLIENT_MODE) && (self->require_ports != NULL);
    apx_size_t const entry_size = (apx_size_t)sizeof(apx_port_count_t);
    apx_port_id_t const first_port = (apx_port_id_t)(offset / entry_size);
    apx_size_t num_ports = (size >= entry_size) ? (size / entry_size) : 0u;
    if (first_port >= self->num_require_ports)
    {
      num_ports = 0u;
    }
    else if ((first_port + num_ports) > self->num_require_ports)
    {
      num_ports = self->num_require_ports - first_port;
    }

    apx_port_count_t old_stack[64];
    apx_port_count_t *old_counts = NULL;
    bool old_heap = false;
    if (notify_dynamic && (num_ports > 0u))
    {
      if (num_ports <= 64u)
      {
        old_counts = &old_stack[0];
      }
      else
      {
        old_counts = (apx_port_count_t *)malloc(sizeof(apx_port_count_t) * num_ports);
        old_heap = (old_counts != NULL);
      }
      if (old_counts != NULL)
      {
        for (apx_size_t i = 0u; i < num_ports; ++i)
        {
          old_counts[i] =
            apx_node_data_get_require_port_connection_count(self->node_data, first_port + (apx_port_id_t)i);
        }
      }
    }

    apx_error_t const rc = apx_node_data_write_require_port_count_data(self->node_data, offset, data, size);
    if ((rc == APX_NO_ERROR) && (self->mode == APX_CLIENT_MODE))
    {
      set_require_port_count_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
      if (self->is_static)
      {
        dispatch_static_port_count_write(
          self->static_handlers.on_require_port_count_written, self->static_handlers.arg, offset, size);
      }
      else if ((old_counts != NULL) && (self->parent != NULL))
      {
        apx_connection_base_t *parent_conn = apx_node_manager_get_connection(self->parent);
        if (parent_conn != NULL)
        {
          for (apx_size_t i = 0u; i < num_ports; ++i)
          {
            apx_port_id_t const port_id = first_port + (apx_port_id_t)i;
            apx_port_count_t const new_count =
              apx_node_data_get_require_port_connection_count(self->node_data, port_id);
            if (new_count != old_counts[i])
            {
              apx_connection_base_port_count_change_notification(parent_conn, &self->require_ports[port_id], new_count);
            }
          }
        }
      }
    }
    if (old_heap)
    {
      free(old_counts);
    }
    return rc;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t process_remote_write_provide_port_data(
  apx_node_instance_t *self, apx_file_t *file, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  apx_error_t retval = APX_NO_ERROR;
  apx_node_data_t *node_data = apx_node_instance_get_node_data(self);
  assert(node_data != NULL);
  switch (apx_node_instance_get_provide_port_data_state(self))
  {
  case APX_DATA_STATE_INIT:
  case APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION:
    retval = APX_INTERNAL_ERROR;
    break;
  case APX_DATA_STATE_WAITING_FOR_FILE_DATA:
    retval = apx_node_data_write_provide_port_data(node_data, offset, data, size);
    if (retval == APX_NO_ERROR)
    {
      if ((offset == 0u) && (size == apx_node_data_provide_port_data_size(node_data)))
      {
        if (self->server != NULL)
        {
          if (apx_node_instance_has_require_port_data(self) && !self->require_ports_connected)
          {
            retval = connect_require_ports_to_server(self);
            if (retval == APX_NO_ERROR)
            {
              self->require_ports_connected = true;
            }
          }
          if (retval == APX_NO_ERROR)
          {
            retval = connect_provide_ports_to_server(self);
          }
        }
        else
        {
          apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
        }
        if (retval == APX_NO_ERROR)
        {
          apx_file_manager_t *file_manager = apx_node_instance_get_file_manager(self);
          if (file_manager != NULL)
          {
            retval = publish_server_files(self, file_manager);
          }
        }
      }
      else
      {
        if (file != NULL)
        {
          apx_file_close(file);
          apx_file_set_notification_handler(file, NULL);
        }
        apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_DISCONNECTED);
        char const *node_name = apx_node_instance_get_name(self);
        if (self->server != NULL)
        {
          uint32_t const connection_id = apx_node_instance_get_connection_id(self);
          apx_server_log(self->server, APX_LOG_LEVEL_WARNING,
            "[%u] Incomplete initial provide port data write for node '%s' (offset=%u, size=%u, expected=%u)",
            connection_id, (node_name != NULL) ? node_name : "<unknown>", (unsigned int)offset, (unsigned int)size,
            (unsigned int)apx_node_data_provide_port_data_size(node_data));
        }
        apx_file_manager_t *file_manager = apx_node_instance_get_file_manager(self);
        if (file_manager != NULL)
        {
          (void)apx_file_manager_send_error_code(file_manager, APX_FILE_NOT_COMPLETE_ERROR, node_name);
        }
        retval = APX_FILE_NOT_COMPLETE_ERROR;
      }
    }
    break;
  case APX_DATA_STATE_SYNCHRONIZED:
    if (self->server != NULL)
    {
      retval = apx_node_data_write_provide_port_data(node_data, offset, data, size);
      if (retval == APX_NO_ERROR)
      {
        retval = route_provide_port_data_change_to_receivers(self, offset, data, size);
      }
    }
    break;
  case APX_DATA_STATE_FILE_REVOKED:
  case APX_DATA_STATE_DISCONNECTED:
    break; // Drop all data writes in this state, we are about to close connection
  }
  return retval;
}

static apx_error_t apx_node_instance_attach_to_file_manager_client_mode(
  apx_node_instance_t *self, apx_file_manager_t *file_manager)
{
  rmf_file_info_t file_info;
  apx_error_t result = APX_NO_ERROR;

  MUTEX_LOCK(self->lock);
  self->definition_file = NULL;
  self->provide_port_data_file = NULL;
  self->require_port_data_file = NULL;
  self->provide_port_count_file = NULL;
  self->require_port_count_file = NULL;
  self->definition_data_state = APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST;
  self->provide_port_data_state = APX_DATA_STATE_INIT;
  self->require_port_data_state = APX_DATA_STATE_INIT;
  self->provide_port_count_data_state = APX_DATA_STATE_INIT;
  self->require_port_count_data_state = APX_DATA_STATE_INIT;
  MUTEX_UNLOCK(self->lock);

  if (apx_node_instance_has_provide_port_data(self))
  {
    apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST);
    result = create_provide_port_data_file_info(self, &file_info);
    if (result == APX_NO_ERROR)
    {
      apx_file_t *prov_file = apx_file_manager_create_local_file(file_manager, &file_info);
      rmf_file_info_destroy(&file_info);
      if (prov_file == NULL)
      {
        return APX_FILE_CREATE_ERROR;
      }
      MUTEX_LOCK(self->lock);
      self->provide_port_data_file = prov_file;
      MUTEX_UNLOCK(self->lock);
      set_file_notification_handler(self, prov_file);
    }
    else
    {
      return result;
    }
  }
  if (apx_node_instance_has_require_port_data(self))
  {
    apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION);
  }
  if (apx_node_instance_has_provide_port_count_data(self))
  {
    set_provide_port_count_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION);
  }
  if (apx_node_instance_has_require_port_count_data(self))
  {
    set_require_port_count_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION);
  }
  result = create_definition_file_info(self, &file_info);
  if (result == APX_NO_ERROR)
  {
    apx_file_t *definition_data_file = apx_file_manager_create_local_file(file_manager, &file_info);
    rmf_file_info_destroy(&file_info);
    if (definition_data_file == NULL)
    {
      return APX_FILE_CREATE_ERROR;
    }
    MUTEX_LOCK(self->lock);
    self->definition_file = definition_data_file;
    MUTEX_UNLOCK(self->lock);
    set_file_notification_handler(self, definition_data_file);
  }
  if (result == APX_NO_ERROR)
  {
    if (apx_node_instance_has_provide_port_count_data(self))
    {
      check_and_request_remote_port_count_file(
        self, file_manager, APX_PROVIDE_PORT_COUNT_EXT, &self->provide_port_count_file);
    }
    if (apx_node_instance_has_require_port_count_data(self))
    {
      check_and_request_remote_port_count_file(
        self, file_manager, APX_REQUIRE_PORT_COUNT_EXT, &self->require_port_count_file);
    }
    if (apx_node_instance_has_require_port_data(self))
    {
      adt_str_t *str = adt_str_new_cstr(apx_node_instance_get_name(self));
      if (str != NULL)
      {
        if (adt_str_append_cstr(str, APX_REQUIRE_PORT_DATA_EXT) == ADT_NO_ERROR)
        {
          apx_file_t *in_file = apx_file_manager_find_remote_file_by_name(file_manager, adt_str_cstr(str));
          if (in_file != NULL)
          {
            set_file_notification_handler(self, in_file);
            request_remote_require_port_data(self, in_file);
          }
        }
        adt_str_delete(str);
      }
    }
  }
  return result;
}

static apx_file_manager_t *apx_node_instance_get_file_manager(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    if (self->provide_port_count_file != NULL)
    {
      return apx_file_get_file_manager(self->provide_port_count_file);
    }
    if (self->require_port_count_file != NULL)
    {
      return apx_file_get_file_manager(self->require_port_count_file);
    }
    if (self->require_port_data_file != NULL)
    {
      return apx_file_get_file_manager(self->require_port_data_file);
    }
    apx_connection_base_t const *connection = apx_node_instance_get_connection(self);
    if (connection != NULL)
    {
      return apx_connection_base_get_file_manager((apx_connection_base_t *)connection);
    }
  }
  return NULL;
}

static apx_error_t publish_server_files(apx_node_instance_t *self, apx_file_manager_t *file_manager)
{
  apx_error_t retval = APX_NO_ERROR;
  if ((self == NULL) || (file_manager == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (self->server_files_published)
  {
    return APX_NO_ERROR;
  }
  self->server_files_published = true;

  if (apx_node_instance_has_provide_port_count_data(self) && (self->provide_port_count_file != NULL))
  {
    rmf_file_info_t const *attached_file_info = apx_file_get_file_info(self->provide_port_count_file);
    assert(
      (attached_file_info != NULL) && (rmf_file_info_address_without_flags(attached_file_info) != RMF_INVALID_ADDRESS));
    retval = apx_file_manager_publish_local_file(file_manager, attached_file_info);
    if (retval != APX_NO_ERROR)
    {
      return retval;
    }
  }
  if (apx_node_instance_has_require_port_count_data(self) && (self->require_port_count_file != NULL))
  {
    rmf_file_info_t const *attached_file_info = apx_file_get_file_info(self->require_port_count_file);
    assert(
      (attached_file_info != NULL) && (rmf_file_info_address_without_flags(attached_file_info) != RMF_INVALID_ADDRESS));
    retval = apx_file_manager_publish_local_file(file_manager, attached_file_info);
    if (retval != APX_NO_ERROR)
    {
      return retval;
    }
  }
  if (apx_node_instance_has_require_port_data(self) && (self->require_port_data_file != NULL))
  {
    rmf_file_info_t const *attached_file_info = apx_file_get_file_info(self->require_port_data_file);
    assert(
      (attached_file_info != NULL) && (rmf_file_info_address_without_flags(attached_file_info) != RMF_INVALID_ADDRESS));
    retval = apx_file_manager_publish_local_file(file_manager, attached_file_info);
    if (retval != APX_NO_ERROR)
    {
      return retval;
    }
  }
  return retval;
}

static apx_error_t apx_node_instance_attach_to_file_manager_server_mode(
  apx_node_instance_t *self, apx_file_manager_t *file_manager)
{
  rmf_file_info_t file_info;
  apx_error_t retval = APX_NO_ERROR;

  if (apx_node_instance_has_provide_port_count_data(self))
  {
    retval = create_provide_port_count_file_info(self, &file_info);
    if (retval == APX_NO_ERROR)
    {
      self->provide_port_count_file = apx_file_manager_create_local_file(file_manager, &file_info);
      rmf_file_info_destroy(&file_info);
      if (self->provide_port_count_file == NULL)
      {
        retval = APX_FILE_CREATE_ERROR;
      }
      else
      {
        set_file_notification_handler(self, self->provide_port_count_file);
      }
    }
    else
    {
      return retval;
    }
  }
  if ((retval == APX_NO_ERROR) && apx_node_instance_has_require_port_count_data(self))
  {
    retval = create_require_port_count_file_info(self, &file_info);
    if (retval == APX_NO_ERROR)
    {
      self->require_port_count_file = apx_file_manager_create_local_file(file_manager, &file_info);
      rmf_file_info_destroy(&file_info);
      if (self->require_port_count_file == NULL)
      {
        retval = APX_FILE_CREATE_ERROR;
      }
      else
      {
        set_file_notification_handler(self, self->require_port_count_file);
      }
    }
    else
    {
      return retval;
    }
  }
  if ((retval == APX_NO_ERROR) && apx_node_instance_has_require_port_data(self))
  {
    apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_OPEN_REQUEST);
    retval = create_require_port_data_file_info(self, &file_info);
    if (retval == APX_NO_ERROR)
    {
      self->require_port_data_file = apx_file_manager_create_local_file(file_manager, &file_info);
      rmf_file_info_destroy(&file_info);
      if (self->require_port_data_file == NULL)
      {
        retval = APX_FILE_CREATE_ERROR;
      }
      else
      {
        set_file_notification_handler(self, self->require_port_data_file);
      }
    }
    else
    {
      return retval;
    }
  }
  if (retval == APX_NO_ERROR)
  {
    if (apx_node_instance_has_provide_port_data(self))
    {
      apx_file_t *provide_file = NULL;
      apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION);
      retval = search_for_remote_provide_port_data_file(self, file_manager, &provide_file);
      if (retval == APX_NO_ERROR)
      {
        set_file_notification_handler(self, provide_file);
        apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_DATA);
        retval = request_remote_file_open(provide_file);
      }
      else if (retval == APX_FILE_NOT_FOUND_ERROR)
      {
        retval = APX_NO_ERROR;
      }
    }
    else
    {
      if (apx_node_instance_has_require_port_data(self))
      {
        if (self->server != NULL)
        {
          retval = connect_require_ports_to_server(self);
          if (retval == APX_NO_ERROR)
          {
            self->require_ports_connected = true;
          }
        }
      }
      if (retval == APX_NO_ERROR)
      {
        retval = publish_server_files(self, file_manager);
      }
    }
  }
  return retval;
}

/**
 * Pure lookup for the remote provide-port data file (`<node_name>.out`) in `file_manager`.
 * Sets `*file_out` on success or returns `APX_FILE_NOT_FOUND_ERROR` if not published yet.
 */
static apx_error_t search_for_remote_provide_port_data_file(
  apx_node_instance_t const *self, apx_file_manager_t *file_manager, apx_file_t **file_out)
{
  if ((self == NULL) || (file_manager == NULL) || (file_out == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *file_out = NULL;
  apx_error_t retval = APX_NO_ERROR;
  adt_str_t *str = adt_str_new_cstr(apx_node_instance_get_name(self));
  if (str == NULL)
  {
    return APX_MEM_ERROR;
  }
  adt_error_t rc = adt_str_append_cstr(str, APX_PROVIDE_PORT_DATA_EXT);
  if (rc != ADT_NO_ERROR)
  {
    retval = convert_from_adt_to_apx_error(rc);
  }
  else
  {
    apx_file_t *file = apx_file_manager_find_remote_file_by_name(file_manager, adt_str_cstr(str));
    if (file != NULL)
    {
      *file_out = file;
    }
    else
    {
      retval = APX_FILE_NOT_FOUND_ERROR;
    }
  }
  adt_str_delete(str);
  return retval;
}

/**
 * Marks a remote file open locally and sends a RemoteFile OpenFileRequest to the peer.
 */
static apx_error_t request_remote_file_open(apx_file_t *file)
{
  apx_file_manager_t *file_manager = apx_file_get_file_manager(file);
  assert(file_manager != NULL);
  apx_file_open(file);
  return apx_file_manager_send_open_file_request(file_manager, apx_file_get_address_without_flags(file));
}

static apx_error_t check_and_request_remote_port_count_file(
  apx_node_instance_t *self, apx_file_manager_t *file_manager, const char *ext, apx_file_t **target_file_ptr)
{
  if (self->mode == APX_SERVER_MODE)
  {
    return APX_NO_ERROR;
  }
  if (*target_file_ptr == NULL)
  {
    adt_str_t *str = adt_str_new_cstr(apx_node_instance_get_name(self));
    if (str != NULL)
    {
      adt_error_t rc = adt_str_append_cstr(str, ext);
      if (rc == ADT_NO_ERROR)
      {
        apx_file_t *file = apx_file_manager_find_remote_file_by_name(file_manager, adt_str_cstr(str));
        if (file != NULL)
        {
          MUTEX_LOCK(self->lock);
          *target_file_ptr = file;
          if (strcmp(ext, APX_PROVIDE_PORT_COUNT_EXT) == 0)
          {
            self->provide_port_count_data_state = APX_DATA_STATE_WAITING_FOR_FILE_DATA;
          }
          else if (strcmp(ext, APX_REQUIRE_PORT_COUNT_EXT) == 0)
          {
            self->require_port_count_data_state = APX_DATA_STATE_WAITING_FOR_FILE_DATA;
          }
          MUTEX_UNLOCK(self->lock);
          set_file_notification_handler(self, file);
          if (!apx_file_is_open(file))
          {
            adt_str_delete(str);
            return request_remote_file_open(file);
          }
        }
      }
      adt_str_delete(str);
    }
  }
  else if (!apx_file_is_open(*target_file_ptr))
  {
    return request_remote_file_open(*target_file_ptr);
  }
  return APX_NO_ERROR;
}

static apx_error_t request_remote_require_port_data(apx_node_instance_t *self, apx_file_t *file)
{
  apx_file_manager_t *file_manager = apx_file_get_file_manager(file);
  assert(file_manager != NULL);
  assert(apx_node_instance_get_require_port_data_state(self) == APX_DATA_STATE_WAITING_FOR_FILE_PUBLICATION);
  MUTEX_LOCK(self->lock);
  self->require_port_data_file = file;
  MUTEX_UNLOCK(self->lock);
  if (apx_node_instance_has_provide_port_count_data(self))
  {
    check_and_request_remote_port_count_file(
      self, file_manager, APX_PROVIDE_PORT_COUNT_EXT, &self->provide_port_count_file);
  }
  if (apx_node_instance_has_require_port_count_data(self))
  {
    check_and_request_remote_port_count_file(
      self, file_manager, APX_REQUIRE_PORT_COUNT_EXT, &self->require_port_count_file);
  }
  apx_node_instance_set_require_port_data_state(self, APX_DATA_STATE_WAITING_FOR_FILE_DATA);
  return request_remote_file_open(file);
}

static apx_error_t connect_require_ports_to_server(apx_node_instance_t *self)
{
  apx_error_t retval = APX_NO_ERROR;
  apx_port_connector_change_table_t *require_port_changes = NULL;
  assert((self != NULL) && (self->server != NULL));

  apx_server_take_global_lock(self->server);
  retval = apx_server_connect_node_instance_require_ports(self->server, self);
  if (retval == APX_NO_ERROR)
  {
    require_port_changes = apx_node_instance_get_require_port_connector_changes(self, false);
    if (require_port_changes != NULL)
    {
      apx_node_instance_clear_require_port_connector_changes(self, false);
    }
  }
  apx_server_clear_port_connector_changes(self->server);
  apx_server_release_global_lock(self->server);

  if ((retval == APX_NO_ERROR) && (require_port_changes != NULL))
  {
    retval = apx_server_process_require_port_connector_changes(self->server, self, require_port_changes);
    apx_port_connector_change_table_delete(require_port_changes);
  }
  return retval;
}

/**
 * Connects this node's provide ports in `self->server`, transitions `provide_port_data_state` to
 * `APX_DATA_STATE_SYNCHRONIZED`, and dispatches connector/provider change notifications outside the lock.
 */
static apx_error_t connect_provide_ports_to_server(apx_node_instance_t *self)
{
  apx_error_t retval = APX_NO_ERROR;
  apx_port_connector_change_table_t *provide_port_changes = NULL;
  adt_ary_t replaced_provider_changes;
  adt_ary_t provider_change_events;
  assert((self != NULL) && (self->server != NULL));

  adt_ary_create(&replaced_provider_changes, apx_port_connector_change_ref_vdelete);
  adt_ary_create(&provider_change_events, apx_provider_change_vdelete);
  apx_server_take_global_lock(self->server);
  retval = apx_server_connect_node_instance_provide_ports(self->server, self);
  if (retval == APX_NO_ERROR)
  {
    provide_port_changes = apx_node_instance_get_provide_port_connector_changes(self, false);
    if (provide_port_changes != NULL)
    {
      apx_node_instance_clear_provide_port_connector_changes(self, false);
    }
    adt_ary_t *modified_nodes = apx_server_get_modified_node_instance(self->server);
    if (modified_nodes != NULL)
    {
      int32_t const num_modified = adt_ary_length(modified_nodes);
      for (int32_t i = 0; i < num_modified; i++)
      {
        apx_node_instance_t *modified_node = (apx_node_instance_t *)adt_ary_value(modified_nodes, i);
        if ((modified_node == NULL) || (modified_node == self))
        {
          continue;
        }
        apx_port_connector_change_table_t *old_prov_changes =
          apx_node_instance_get_provide_port_connector_changes(modified_node, false);
        if (old_prov_changes == NULL)
        {
          continue;
        }
        apx_port_connector_change_ref_t *ref = apx_port_connector_change_ref_new(modified_node, old_prov_changes);
        if (ref == NULL)
        {
          continue;
        }
        if (adt_ary_push(&replaced_provider_changes, ref) == ADT_NO_ERROR)
        {
          apx_node_instance_clear_provide_port_connector_changes(modified_node, false);
        }
        else
        {
          apx_port_connector_change_ref_delete(ref);
        }
      }
    }
    apx_server_take_provider_changes(self->server, &provider_change_events);
  }
  apx_server_clear_port_connector_changes(self->server);
  apx_server_release_global_lock(self->server);

  apx_node_instance_set_provide_port_data_state(self, APX_DATA_STATE_SYNCHRONIZED);
  if (retval == APX_NO_ERROR)
  {
    int32_t const num_replaced = adt_ary_length(&replaced_provider_changes);
    for (int32_t i = 0; i < num_replaced; i++)
    {
      apx_port_connector_change_ref_t *ref =
        (apx_port_connector_change_ref_t *)adt_ary_value(&replaced_provider_changes, i);
      if ((ref != NULL) && (ref->node_instance != NULL) && (ref->connector_changes != NULL))
      {
        apx_node_instance_handle_provide_ports_disconnected(ref->node_instance, ref->connector_changes);
        apx_server_trigger_provide_ports_disconnected_event(self->server, ref->node_instance, ref->connector_changes);
      }
    }
    if (provide_port_changes != NULL)
    {
      retval = apx_server_process_provide_port_connector_changes(self->server, self, provide_port_changes);
      apx_port_connector_change_table_delete(provide_port_changes);
    }
    apx_server_process_provider_changes(self->server, &provider_change_events);
  }
  adt_ary_destroy(&replaced_provider_changes);
  adt_ary_destroy(&provider_change_events);
  return retval;
}

static apx_error_t route_provide_port_data_change_to_receivers(
  apx_node_instance_t *self, uint32_t provide_data_offset, const uint8_t *provide_data, apx_size_t provide_data_size)
{
  apx_error_t retval = APX_NO_ERROR;
  uint32_t end_offset = provide_data_offset + provide_data_size;
  assert(self->connector_table != NULL);
  assert(self->provide_byte_port_map != NULL);
  MUTEX_LOCK(self->lock);
  while (provide_data_offset < end_offset)
  {
    apx_port_id_t provide_port_id;
    apx_port_instance_t *provide_port = NULL;
    provide_port_id = apx_byte_port_map_lookup(self->provide_byte_port_map, provide_data_offset);
    if (provide_port_id == APX_INVALID_PORT_ID)
    {
      fprintf(stderr, "[APX_NODE_INSTANCE] blocked write on invalid offset %u\n", provide_data_offset);
      retval = APX_INVALID_WRITE_ERROR;
      break;
    }
    else if (provide_port_id > self->num_provide_ports)
    {
      fprintf(
        stderr, "[APX_NODE_INSTANCE] Invalid port id detected in bytePortMap: %u\n", (unsigned int)provide_port_id);
      retval = APX_INTERNAL_ERROR;
    }
    provide_port = apx_node_instance_get_provide_port(self, provide_port_id);
    if (provide_port != NULL)
    {
      apx_port_connector_list_t *port_connectors;
      int32_t num_connectors;
      int32_t connector_id;
      apx_size_t provide_port_data_size = apx_port_instance_data_size(provide_port);
      assert(provide_port_data_size > 0u);
      port_connectors = &self->connector_table[provide_port_id];
      num_connectors = apx_port_connector_list_length(port_connectors);
      for (connector_id = 0; connector_id < num_connectors; connector_id++)
      {
        apx_port_instance_t *require_port = apx_port_connector_list_get(port_connectors, connector_id);
        assert((require_port != NULL) && (require_port->parent != NULL));
        if (apx_port_instance_queue_length(provide_port) == 0u)
        {
          apx_size_t require_port_data_size = apx_port_instance_data_size(require_port);
          if (provide_port_data_size != require_port_data_size)
          {
            retval = APX_VALUE_LENGTH_ERROR;
          }
          else
          {
            apx_size_t require_data_offset = apx_port_instance_data_offset(require_port);
            retval = remote_route_require_port_data(
              require_port->parent, require_data_offset, provide_data, provide_port_data_size);
          }
        }
        else
        {
          retval = APX_NOT_IMPLEMENTED_ERROR;
        }
      }
      provide_data_offset += provide_port_data_size;
      provide_data += provide_port_data_size;
    }
    else
    {
      fprintf(
        stderr, "[APX_NODE_INSTANCE] Invalid port id detected in bytePortMap: %u\n", (unsigned int)provide_port_id);
      retval = APX_INTERNAL_ERROR;
    }
  }
  MUTEX_UNLOCK(self->lock);
  return retval;
}

/*
 * Note: Caller must take self->lock before calling this function
 */
static apx_error_t remove_provide_port_connector(
  apx_node_instance_t *self, apx_port_id_t provide_port_id, apx_port_instance_t *require_port)
{
  assert(self->connector_table != NULL);
  if (provide_port_id < self->num_provide_ports)
  {
    apx_port_connector_list_t *connector_list = &self->connector_table[provide_port_id];
    apx_port_connector_list_remove(connector_list, require_port);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t route_provide_port_data_to_require_port(
  apx_port_instance_t *provide_port, apx_port_instance_t *require_port, bool do_remote_routing)
{
  apx_error_t retval = APX_NO_ERROR;
  assert((provide_port != NULL) && provide_port->parent != NULL);
  assert((require_port != NULL) && require_port->parent != NULL);
  if (apx_port_instance_queue_length(provide_port) == 0u)
  {
    apx_size_t const provide_port_data_size = apx_port_instance_data_size(provide_port);
    apx_size_t const require_port_data_size = apx_port_instance_data_size(require_port);
    if (provide_port_data_size == require_port_data_size)
    {
      uint8_t stack_data_buffer[STACK_DATA_BUF_SIZE];
      apx_node_instance_t *provide_node = provide_port->parent;
      apx_node_instance_t *require_node = require_port->parent;
      apx_size_t const require_data_offset = apx_port_instance_data_offset(require_port);
      apx_size_t const provide_data_offset = apx_port_instance_data_offset(provide_port);
      uint8_t *provide_port_data = &stack_data_buffer[0];
      bool use_heap_data = provide_port_data_size > STACK_DATA_BUF_SIZE ? true : false;
      if (use_heap_data)
      {
        provide_port_data = (uint8_t *)malloc(provide_port_data_size);
        if (provide_port_data == NULL)
        {
          retval = APX_MEM_ERROR;
        }
      }
      if (retval == APX_NO_ERROR)
      {
        assert((provide_node->node_data != NULL) && (require_node->node_data != NULL));
        retval = apx_node_data_read_provide_port_data(
          provide_node->node_data, provide_data_offset, provide_port_data, provide_port_data_size);
      }
      if (retval == APX_NO_ERROR)
      {
        if (do_remote_routing)
        {
          retval = remote_route_require_port_data(
            require_node, require_data_offset, provide_port_data, provide_port_data_size);
        }
        else
        {
          retval = apx_node_data_write_require_port_data(
            require_node->node_data, require_data_offset, provide_port_data, provide_port_data_size);
        }
      }
      if (use_heap_data)
      {
        free(provide_port_data);
      }
    }
    else
    {
      retval = APX_VALUE_LENGTH_ERROR;
    }
  }
  else
  {
    retval = APX_NOT_IMPLEMENTED_ERROR;
  }
  return retval;
}

static apx_error_t remote_route_require_port_data(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  apx_file_t *file = self->require_port_data_file;
  apx_error_t retval = apx_node_data_write_require_port_data(self->node_data, offset, data, size);
  if ((retval == APX_NO_ERROR) && (file != NULL) && apx_file_is_open(file))
  {
    MUTEX_LOCK(self->batch_lock);
    if (self->batch_depth > 0u)
    {
      adt_error_t const adt_err =
        adt_u32_range_list_insert(&self->dirty_in, offset, (uint32_t)size, APX_ROUTING_COALESCE_MAX_GAP);
      MUTEX_UNLOCK(self->batch_lock);
      if (adt_err == ADT_MEM_ERROR)
      {
        retval = APX_MEM_ERROR;
      }
      else if (adt_err != ADT_NO_ERROR)
      {
        retval = APX_GENERIC_ERROR;
      }
    }
    else
    {
      MUTEX_UNLOCK(self->batch_lock);
      retval = remote_route_data_to_file(file, offset, data, size);
    }
  }
  return retval;
}

static apx_error_t remote_route_provide_port_data(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  apx_error_t retval = apx_node_data_write_provide_port_data(self->node_data, offset, data, size);
  if (retval == APX_NO_ERROR)
  {
    MUTEX_LOCK(self->lock);
    apx_file_t *file = self->provide_port_data_file;
    if ((file != NULL) && apx_file_is_open(file))
    {
      retval = remote_route_data_to_file(file, offset, data, size);
    }
    MUTEX_UNLOCK(self->lock);
  }
  return retval;
}

static apx_error_t remote_route_data_to_file(apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  apx_error_t retval = APX_NO_ERROR;
  assert(file != NULL);

  apx_file_manager_t *file_manager = apx_file_get_file_manager(file);
  if (file_manager == NULL)
  {
    retval = APX_NULL_PTR_ERROR;
  }
  if (retval == APX_NO_ERROR)
  {
    if (!apx_file_is_open(file))
    {
      retval = APX_FILE_NOT_OPEN_ERROR;
    }
  }
  if (retval == APX_NO_ERROR)
  {
    uint32_t const address = apx_file_get_address_without_flags(file) + offset;
    retval = apx_file_manager_write_local_data(file_manager, address, data, size);
  }
  return retval;
}

static apx_error_t trigger_require_port_write_callbacks(
  apx_node_instance_t *self, uint32_t offset, const uint8_t *data, apx_size_t size)
{
  apx_error_t retval = APX_NO_ERROR;
  assert((self != NULL) && (data != NULL));
  apx_size_t end_offset = offset + size;
  if (self->require_byte_port_map == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  while (offset < end_offset)
  {
    apx_port_id_t port_id = apx_byte_port_map_lookup(self->require_byte_port_map, offset);
    if (port_id != APX_INVALID_PORT_ID)
    {
      apx_port_instance_t *port_instance = apx_node_instance_get_require_port(self, port_id);
      if (port_instance != NULL)
      {
        uint32_t const port_data_size = apx_port_instance_data_size(port_instance);
        apx_node_manager_on_require_port_written(self->parent, port_instance, data, port_data_size);
        offset += port_data_size;
        data += port_data_size;
      }
      else
      {
        retval = APX_INVALID_WRITE_ERROR;
        break;
      }
    }
    else
    {
      retval = APX_INVALID_WRITE_ERROR;
      break;
    }
  }
  return retval;
}

apx_error_t apx_node_instance_send_provide_port_count_data(
  apx_node_instance_t *self, apx_port_id_t port_id, apx_port_count_t count)
{
  if (self != NULL)
  {
    if (apx_node_instance_is_closing(self))
    {
      return APX_NO_ERROR;
    }
    if (apx_node_instance_has_provide_port_count_data(self))
    {
      assert(self->node_data != NULL);
      apx_error_t retval = apx_node_data_set_provide_port_connection_count(self->node_data, port_id, count);
      if (retval == APX_NO_ERROR)
      {
        apx_file_t *file = self->provide_port_count_file;
        if ((file != NULL) && apx_file_is_open(file))
        {
          uint32_t const offset = (uint32_t)port_id * (uint32_t)sizeof(apx_port_count_t);
          uint32_t const size = (uint32_t)sizeof(apx_port_count_t);
          MUTEX_LOCK(self->batch_lock);
          if (self->batch_depth > 0u)
          {
            adt_error_t const adt_err =
              adt_u32_range_list_insert(&self->dirty_cout, offset, size, APX_ROUTING_COALESCE_MAX_GAP);
            MUTEX_UNLOCK(self->batch_lock);
            if (adt_err == ADT_MEM_ERROR)
            {
              retval = APX_MEM_ERROR;
            }
            else if (adt_err != ADT_NO_ERROR)
            {
              retval = APX_GENERIC_ERROR;
            }
          }
          else
          {
            MUTEX_UNLOCK(self->batch_lock);
            uint8_t count_bytes[sizeof(apx_port_count_t)];
            count_bytes[0] = (uint8_t)(count & 0xFFu);
            count_bytes[1] = (uint8_t)((count >> 8u) & 0xFFu);
            retval = remote_route_data_to_file(file, offset, count_bytes, sizeof(count_bytes));
          }
        }
      }
      return retval;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_instance_send_require_port_count_data(
  apx_node_instance_t *self, apx_port_id_t port_id, apx_port_count_t count)
{
  if (self != NULL)
  {
    if (apx_node_instance_is_closing(self))
    {
      return APX_NO_ERROR;
    }
    if (apx_node_instance_has_require_port_count_data(self))
    {
      assert(self->node_data != NULL);
      apx_error_t retval = apx_node_data_set_require_port_connection_count(self->node_data, port_id, count);
      if (retval == APX_NO_ERROR)
      {
        apx_file_t *file = self->require_port_count_file;
        if ((file != NULL) && apx_file_is_open(file))
        {
          uint32_t const offset = (uint32_t)port_id * (uint32_t)sizeof(apx_port_count_t);
          uint32_t const size = (uint32_t)sizeof(apx_port_count_t);
          MUTEX_LOCK(self->batch_lock);
          if (self->batch_depth > 0u)
          {
            adt_error_t const adt_err =
              adt_u32_range_list_insert(&self->dirty_cin, offset, size, APX_ROUTING_COALESCE_MAX_GAP);
            MUTEX_UNLOCK(self->batch_lock);
            if (adt_err == ADT_MEM_ERROR)
            {
              retval = APX_MEM_ERROR;
            }
            else if (adt_err != ADT_NO_ERROR)
            {
              retval = APX_GENERIC_ERROR;
            }
          }
          else
          {
            MUTEX_UNLOCK(self->batch_lock);
            uint8_t count_bytes[sizeof(apx_port_count_t)];
            count_bytes[0] = (uint8_t)(count & 0xFFu);
            count_bytes[1] = (uint8_t)((count >> 8u) & 0xFFu);
            retval = remote_route_data_to_file(file, offset, count_bytes, sizeof(count_bytes));
          }
        }
      }
      return retval;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_port_count_t apx_node_instance_get_provide_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id)
{
  if ((self != NULL) && (self->node_data != NULL))
  {
    return apx_node_data_get_provide_port_connection_count(self->node_data, port_id);
  }
  return 0u;
}

apx_port_count_t apx_node_instance_get_require_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id)
{
  if ((self != NULL) && (self->node_data != NULL))
  {
    return apx_node_data_get_require_port_connection_count(self->node_data, port_id);
  }
  return 0u;
}

apx_port_count_t apx_node_instance_get_port_connection_count(
  apx_node_instance_t const *self, apx_port_type_t port_type, apx_port_id_t port_id)
{
  if (port_type == APX_REQUIRE_PORT)
  {
    return apx_node_instance_get_require_port_connection_count(self, port_id);
  }
  else if (port_type == APX_PROVIDE_PORT)
  {
    return apx_node_instance_get_provide_port_connection_count(self, port_id);
  }
  return 0u;
}

void apx_node_instance_set_closing(apx_node_instance_t *self, bool is_closing)
{
  if (self != NULL)
  {
    ATOMIC_STORE_8(&self->is_closing, is_closing);
  }
}

bool apx_node_instance_is_closing(const apx_node_instance_t *self)
{
  if (self != NULL)
  {
    return (bool)ATOMIC_LOAD_8(&self->is_closing);
  }
  return false;
}

apx_connection_base_t *apx_node_instance_get_connection(apx_node_instance_t const *self)
{
  if (self != NULL && self->parent != NULL)
  {
    return (apx_connection_base_t *)apx_node_manager_get_connection(self->parent);
  }
  return NULL;
}

uint32_t apx_node_instance_get_connection_id(apx_node_instance_t const *self)
{
  apx_connection_base_t const *connection = apx_node_instance_get_connection(self);
  if (connection != NULL)
  {
    return apx_connection_base_get_connection_id(connection);
  }
  return APX_INVALID_CONNECTION_ID;
}

static apx_error_t flush_dirty_range_list(
  apx_node_instance_t *self, adt_u32_range_list_t const *range_list, apx_file_t *file, apx_batch_file_type_t file_type)
{
  if ((self == NULL) || (range_list == NULL) || (file == NULL) || !apx_file_is_open(file) || (self->node_data == NULL))
  {
    return APX_NO_ERROR;
  }
  uint32_t const num_ranges = adt_u32_range_list_length(range_list);
  if (num_ranges == 0u)
  {
    return APX_NO_ERROR;
  }

  uint8_t stack_buf[STACK_DATA_BUF_SIZE];
  apx_error_t retval = APX_NO_ERROR;

  for (uint32_t i = 0u; i < num_ranges; i++)
  {
    adt_u32_range_t const *range = adt_u32_range_list_at(range_list, i);
    if ((range == NULL) || (range->length == 0u))
    {
      continue;
    }
    uint8_t *buf = stack_buf;
    if (range->length > (uint32_t)sizeof(stack_buf))
    {
      buf = (uint8_t *)malloc(range->length);
      if (buf == NULL)
      {
        return APX_MEM_ERROR;
      }
    }

    if (file_type == APX_BATCH_FILE_REQUIRE_PORT_DATA)
    {
      retval = apx_node_data_read_require_port_data(self->node_data, range->start, buf, range->length);
    }
    else if (file_type == APX_BATCH_FILE_REQUIRE_PORT_COUNT)
    {
      retval = apx_node_data_read_require_port_count_data(self->node_data, range->start, buf, range->length);
    }
    else if (file_type == APX_BATCH_FILE_PROVIDE_PORT_COUNT)
    {
      retval = apx_node_data_read_provide_port_count_data(self->node_data, range->start, buf, range->length);
    }
    else
    {
      retval = APX_INVALID_ARGUMENT_ERROR;
    }

    if (retval == APX_NO_ERROR)
    {
      retval = remote_route_data_to_file(file, range->start, buf, range->length);
    }

    if (buf != stack_buf)
    {
      free(buf);
    }

    if (retval != APX_NO_ERROR)
    {
      break;
    }
  }

  return retval;
}

void apx_node_instance_begin_batch(apx_node_instance_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->batch_lock);
    self->batch_depth++;
    MUTEX_UNLOCK(self->batch_lock);
  }
}

apx_error_t apx_node_instance_end_batch(apx_node_instance_t *self)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  adt_u32_range_list_t local_in;
  adt_u32_range_list_t local_cin;
  adt_u32_range_list_t local_cout;
  bool should_flush = false;

  MUTEX_LOCK(self->batch_lock);
  if (self->batch_depth > 0u)
  {
    self->batch_depth--;
    if (self->batch_depth == 0u)
    {
      local_in = self->dirty_in;
      local_cin = self->dirty_cin;
      local_cout = self->dirty_cout;
      adt_u32_range_list_create(&self->dirty_in);
      adt_u32_range_list_create(&self->dirty_cin);
      adt_u32_range_list_create(&self->dirty_cout);
      should_flush = true;
    }
  }
  MUTEX_UNLOCK(self->batch_lock);

  if (!should_flush)
  {
    return APX_NO_ERROR;
  }

  apx_error_t retval = APX_NO_ERROR;

  if (retval == APX_NO_ERROR)
  {
    retval = flush_dirty_range_list(self, &local_cin, self->require_port_count_file, APX_BATCH_FILE_REQUIRE_PORT_COUNT);
  }
  if (retval == APX_NO_ERROR)
  {
    retval =
      flush_dirty_range_list(self, &local_cout, self->provide_port_count_file, APX_BATCH_FILE_PROVIDE_PORT_COUNT);
  }
  if (retval == APX_NO_ERROR)
  {
    retval = flush_dirty_range_list(self, &local_in, self->require_port_data_file, APX_BATCH_FILE_REQUIRE_PORT_DATA);
  }

  adt_u32_range_list_destroy(&local_in);
  adt_u32_range_list_destroy(&local_cin);
  adt_u32_range_list_destroy(&local_cout);

  return retval;
}

static uint8_t const *get_compressed_definition_data(apx_node_instance_t const *self)
{
  if (self != NULL)
  {
    if (self->const_compressed_definition_data != NULL)
    {
      return self->const_compressed_definition_data;
    }
    return self->compressed_definition_data;
  }
  return NULL;
}

static void set_provide_port_count_data_state(apx_node_instance_t *self, apx_data_state_t state)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->provide_port_count_data_state = state;
    MUTEX_UNLOCK(self->lock);
  }
}

static void set_require_port_count_data_state(apx_node_instance_t *self, apx_data_state_t state)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->require_port_count_data_state = state;
    MUTEX_UNLOCK(self->lock);
  }
}

static apx_error_t dispatch_static_require_port_write(
  apx_node_instance_t *self, uint32_t offset, uint8_t const *data, apx_size_t size)
{
  assert((self != NULL) && ((data != NULL) || (size == 0u)));
  if (self->static_handlers.on_require_data_written != NULL)
  {
    self->static_handlers.on_require_data_written(self->static_handlers.arg, offset, data, size);
  }
  if ((self->static_handlers.require_port_dispatch == NULL) || (self->num_require_ports == 0u) || (size == 0u))
  {
    return APX_NO_ERROR;
  }
  int32_t start_index = -1;
  bool const use_u16 = (self->static_require_offsets_u16 != NULL);
  if (use_u16)
  {
    if (offset > UINT16_MAX)
    {
      return APX_INVALID_WRITE_ERROR;
    }
    start_index =
      apx_static_partition_find_u16(self->static_require_offsets_u16, self->num_require_ports, (uint16_t)offset);
  }
  else if (self->static_require_offsets_u32 != NULL)
  {
    start_index = apx_static_partition_find_u32(self->static_require_offsets_u32, self->num_require_ports, offset);
  }
  if (start_index < 0)
  {
    return APX_INVALID_WRITE_ERROR;
  }
  uint32_t const end_offset = offset + (uint32_t)size;
  for (apx_port_id_t port_id = (apx_port_id_t)start_index; port_id < self->num_require_ports; ++port_id)
  {
    uint32_t const port_start =
      use_u16 ? (uint32_t)self->static_require_offsets_u16[port_id] : self->static_require_offsets_u32[port_id];
    if (port_start >= end_offset)
    {
      break;
    }
    uint32_t const port_end = use_u16 ? (uint32_t)self->static_require_offsets_u16[port_id + 1u] :
                                        self->static_require_offsets_u32[port_id + 1u];
    uint32_t const port_size = port_end - port_start;
    apx_static_require_port_dispatch_func_t *dispatch_fn = self->static_handlers.require_port_dispatch[port_id];
    if (dispatch_fn != NULL)
    {
      if ((port_start >= offset) && (port_end <= end_offset))
      {
        dispatch_fn(self->static_handlers.arg, data + (port_start - offset), (apx_size_t)port_size);
      }
      else
      {
        uint8_t stack_buf[STACK_DATA_BUF_SIZE];
        uint8_t *slice = &stack_buf[0];
        bool const use_heap = (port_size > STACK_DATA_BUF_SIZE);
        if (use_heap)
        {
          slice = (uint8_t *)malloc(port_size);
          if (slice == NULL)
          {
            return APX_MEM_ERROR;
          }
        }
        apx_error_t const read_rc =
          apx_node_data_read_require_port_data(self->node_data, port_start, slice, (apx_size_t)port_size);
        if (read_rc == APX_NO_ERROR)
        {
          dispatch_fn(self->static_handlers.arg, slice, (apx_size_t)port_size);
        }
        if (use_heap)
        {
          free(slice);
        }
        if (read_rc != APX_NO_ERROR)
        {
          return read_rc;
        }
      }
    }
  }
  return APX_NO_ERROR;
}

static void dispatch_static_port_count_write(
  apx_static_port_count_written_func_t *callback, void *arg, uint32_t offset, apx_size_t size)
{
  if ((callback != NULL) && (size > 0u))
  {
    uint32_t const elem_size = (uint32_t)sizeof(apx_port_count_t);
    apx_port_id_t const first_port_id = (apx_port_id_t)(offset / elem_size);
    apx_port_id_t const end_port_id = (apx_port_id_t)(((offset + (uint32_t)size) + elem_size - 1u) / elem_size);
    if (end_port_id > first_port_id)
    {
      callback(arg, first_port_id, (apx_size_t)(end_port_id - first_port_id));
    }
  }
}