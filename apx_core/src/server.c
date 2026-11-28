/*****************************************************************************
 * \file      server.c
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX server class
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/server.h"
#include "apx/crypto.h"
// #include "apx/logging.h"
#include "apx/event_listener.h"
#include "apx/file_manager.h"
#include "apx/util.h"
#include <assert.h>
#include <malloc.h>
#include <stdio.h> //DEBUG ONLY
#include <string.h>
#ifdef _WIN32
# include <process.h>
#endif
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define MAX_LOG_LEN 1024

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void apx_server_attach_and_start_connection(apx_server_t *self, apx_server_connection_t *new_connection);
static void apx_server_trigger_connected_event(apx_server_t *self, apx_server_connection_t *server_connection);
static void apx_server_trigger_disconnected_event(apx_server_t *self, apx_server_connection_t *server_connection);
static void apx_server_trigger_log_write_event(
  apx_server_t *self, apx_log_level_t level, const char *label, const char *msg);
static apx_error_t apx_server_init_extensions(apx_server_t *self);
static void apx_server_stop_accepting_extensions(apx_server_t *self);
static void apx_server_shutdown_extensions(apx_server_t *self);
static void apx_server_handle_event(void *arg, apx_event_t *event);
static void apx_server_destroy_event(apx_server_t *self, apx_event_t *event);
static apx_error_t touch_node_batch(adt_ary_t *affected_nodes, apx_node_instance_t *node);
static void end_node_batches(adt_ary_t *affected_nodes);
#ifndef UNIT_TEST
static apx_error_t apx_server_start_thread(apx_server_t *self);
static apx_error_t apx_server_stop_thread(apx_server_t *self);
static THREAD_PROTO(thread_task, arg);
#endif

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
void apx_server_create(apx_server_t *self)
{
  if (self != NULL)
  {
    adt_list_create(&self->server_event_listeners, apx_server_event_listener_vdelete);
    apx_port_signature_map_create(&self->port_signature_map);
    apx_connection_manager_create(&self->connection_manager);
    adt_list_create(&self->extension_manager, apx_server_extension_vdelete);
    adt_ary_create(&self->modified_nodes, (void (*)(void *))0);
    soa_init(&self->allocator);
    apx_event_loop_create(&self->event_loop);
    self->is_event_thread_valid = false;
    MUTEX_INIT(self->event_loop_lock);
    MUTEX_INIT(self->global_lock);
    MUTEX_INIT(self->event_listener_lock);
    MUTEX_INIT(self->time_lock);
    MUTEX_INIT(self->definition_memory_lock);
    self->definition_transfer_memory = 0u;
    self->start_unix_ns = 0u;
    self->start_monotonic_ns = 0u;
    self->num_log_listeners = 0;
    self->max_concurrent_connections = APX_SERVER_DEFAULT_MAX_CONCURRENT_CONNECTIONS;
    self->require_signed_nodes = false;
    adt_ary_create(&self->trusted_public_keys, adt_str_vdelete);
    apx_node_cache_create(&self->node_cache);
#ifdef _WIN32
    self->thread_id = 0u;
#endif
  }
}

void apx_server_destroy(apx_server_t *self)
{
  if (self != NULL)
  {
    apx_server_stop(self);
    MUTEX_LOCK(self->global_lock);
    adt_list_destroy(&self->extension_manager);
    adt_ary_destroy(&self->modified_nodes);
    adt_ary_destroy(&self->trusted_public_keys);
    MUTEX_LOCK(self->event_listener_lock);
    adt_list_destroy(&self->server_event_listeners);
    self->num_log_listeners = 0;
    MUTEX_UNLOCK(self->event_listener_lock);
    apx_connection_manager_destroy(&self->connection_manager);
    apx_port_signature_map_destroy(&self->port_signature_map);
    MUTEX_UNLOCK(self->global_lock);
    apx_event_loop_destroy(&self->event_loop, apx_server_vdestroy_event, (void *)self);
    apx_node_cache_destroy(&self->node_cache);
    soa_destroy(&self->allocator);
    MUTEX_DESTROY(self->event_loop_lock);
    MUTEX_DESTROY(self->global_lock);
    MUTEX_DESTROY(self->event_listener_lock);
    MUTEX_DESTROY(self->time_lock);
    MUTEX_DESTROY(self->definition_memory_lock);
  }
}

apx_server_t *apx_server_new(void)
{
  apx_server_t *self = (apx_server_t *)malloc(sizeof(apx_server_t));
  if (self != NULL)
  {
    apx_server_create(self);
  }
  return self;
}

apx_error_t apx_server_reserve_definition_memory(apx_server_t *self, uint64_t size)
{
  apx_error_t result = APX_NO_ERROR;
  MUTEX_LOCK(self->definition_memory_lock);
  if (size > APX_MAX_DEFINITION_TRANSFER_MEMORY ||
    self->definition_transfer_memory > APX_MAX_DEFINITION_TRANSFER_MEMORY - size)
  {
    result = APX_BUSY_ERROR;
  }
  else
  {
    self->definition_transfer_memory += size;
  }
  MUTEX_UNLOCK(self->definition_memory_lock);
  return result;
}

void apx_server_release_definition_memory(apx_server_t *self, uint64_t size)
{
  MUTEX_LOCK(self->definition_memory_lock);
  assert(self->definition_transfer_memory >= size);
  self->definition_transfer_memory -= size;
  MUTEX_UNLOCK(self->definition_memory_lock);
}

void apx_server_delete(apx_server_t *self)
{
  if (self != NULL)
  {
    apx_server_destroy(self);
    free(self);
  }
}

apx_error_t apx_server_start(apx_server_t *self)
{
  if (self != NULL)
  {
#ifndef UNIT_TEST
    if (self->is_event_thread_valid == false)
    {
      apx_server_start_thread(self);
    }
    apx_connection_manager_start(&self->connection_manager);
#endif
    apx_error_t result = apx_server_init_extensions(self);
    if (result != APX_NO_ERROR)
    {
      return result;
    }

    MUTEX_LOCK(self->time_lock);
    uint64_t const unix_ns = apx_get_unix_time_ns();
    uint64_t const monotonic_ns = apx_get_monotonic_time_ns();
    if (unix_ns == 0u || monotonic_ns == 0u)
    {
      result = APX_INTERNAL_ERROR;
    }
    else
    {
      self->start_unix_ns = unix_ns;
      self->start_monotonic_ns = monotonic_ns;
    }
    MUTEX_UNLOCK(self->time_lock);
    if (result != APX_NO_ERROR)
    {
      apx_server_log(self, APX_LOG_LEVEL_ERROR, "Failed to read server startup clocks");
    }
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_server_stop(apx_server_t *self)
{
  if (self != NULL)
  {
    apx_server_stop_accepting_extensions(self);
#ifndef UNIT_TEST
    apx_connection_manager_stop(&self->connection_manager);
    apx_event_loop_exit(&self->event_loop);
    if (self->is_event_thread_valid)
    {
      apx_server_stop_thread(self);
    }
#endif
    apx_server_shutdown_extensions(self);
    MUTEX_LOCK(self->time_lock);
    self->start_unix_ns = 0u;
    self->start_monotonic_ns = 0u;
    MUTEX_UNLOCK(self->time_lock);
  }
}

apx_error_t apx_server_get_time_info(apx_server_t *self, uint64_t *start_unix_ns, uint64_t *uptime_ns)
{
  if (self == NULL || start_unix_ns == NULL || uptime_ns == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_error_t result = APX_NO_ERROR;
  MUTEX_LOCK(self->time_lock);
  if (self->start_unix_ns == 0u)
  {
    result = APX_INVALID_STATE_ERROR;
  }
  else
  {
    uint64_t const now_ns = apx_get_monotonic_time_ns();
    if (now_ns == 0u || now_ns < self->start_monotonic_ns)
    {
      result = APX_INTERNAL_ERROR;
    }
    else
    {
      *start_unix_ns = self->start_unix_ns;
      *uptime_ns = now_ns - self->start_monotonic_ns;
    }
  }
  MUTEX_UNLOCK(self->time_lock);
  return result;
}

void apx_server_flush_events(apx_server_t *self)
{
  if (self != NULL)
  {
    if (self->is_event_thread_valid)
    {
      SEMAPHORE_T sem;
      SEMAPHORE_CREATE(sem);
      apx_event_t event;
      apx_event_pack_barrier(&event, &sem);
      apx_event_loop_append(&self->event_loop, &event);
      SEMAPHORE_WAIT(sem);
      SEMAPHORE_DESTROY(sem);
    }
#ifdef UNIT_TEST
    else
    {
      apx_event_loop_run_all(&self->event_loop, apx_server_handle_event, (void *)self);
    }
#endif
  }
}

void *apx_server_register_event_listener(apx_server_t *self, apx_server_event_listener_t *event_listener)
{
  if ((self != NULL) && (event_listener != NULL))
  {
    void *handle = (void *)apx_server_event_listener_clone(event_listener);
    if (handle != NULL)
    {
      MUTEX_LOCK(self->event_listener_lock);
      adt_list_insert(&self->server_event_listeners, handle);
      if (event_listener->server_write_log != NULL)
      {
        self->num_log_listeners++;
      }
      MUTEX_UNLOCK(self->event_listener_lock);
    }
    return handle;
  }
  return NULL;
}

void apx_server_unregister_event_listener(apx_server_t *self, void *handle)
{
  if ((self != NULL) && (handle != NULL))
  {
    bool isFound;
    MUTEX_LOCK(self->event_listener_lock);
    isFound = adt_list_remove(&self->server_event_listeners, handle);
    if (isFound == true)
    {
      apx_server_event_listener_t *listener = (apx_server_event_listener_t *)handle;
      if (listener->server_write_log != NULL)
      {
        self->num_log_listeners--;
      }
    }
    MUTEX_UNLOCK(self->event_listener_lock);
    if (isFound == true)
    {
      apx_server_event_listener_vdelete(handle);
    }
  }
}

void apx_server_accept_connection(apx_server_t *self, apx_server_connection_t *server_connection)
{
  if ((self != NULL) && (server_connection != NULL))
  {
    apx_server_attach_and_start_connection(self, server_connection);
  }
}

apx_error_t apx_server_detach_connection(apx_server_t *self, apx_server_connection_t *server_connection)
{
  if ((self != NULL) && (server_connection != NULL))
  {
    apx_error_t result = APX_NO_ERROR;
    apx_connection_manager_detach(&self->connection_manager, server_connection);
    if (apx_server_connection_mark_disconnected(server_connection))
    {
      result = apx_server_connection_disconnected_notification(server_connection);
      if (result == APX_NO_ERROR)
      {
        apx_server_trigger_disconnected_event(self, server_connection);
      }
    }
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_server_add_extension(
  apx_server_t *self, const char *name, apx_server_extension_handler_t *handler, dtl_dv_t *config)
{
  if ((self != NULL) && (handler != NULL))
  {
    apx_server_extension_t *extension = apx_server_extension_new(name, handler, config);
    if (extension == NULL)
    {
      return APX_MEM_ERROR;
    }
    adt_list_insert(&self->extension_manager, (void *)extension);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_server_log_vwrite(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, va_list ap)
{
  if ((self != NULL) && (level <= APX_MAX_LOG_LEVEL) && (format != NULL))
  {
    if (self->num_log_listeners <= 0)
    {
      return;
    }
    char msg_buf[MAX_LOG_LEN];
    vsnprintf(msg_buf, sizeof(msg_buf), format, ap);
    apx_event_t event;
    char *labelStr = NULL;
    adt_str_t *msgStr = adt_str_new_cstr(msg_buf);

    if (msgStr == NULL)
    {
      return;
    }

    if (label != NULL)
    {
      size_t labelSize = strlen(label);
      if (labelSize > APX_LOG_LABEL_MAX_LEN)
      {
        labelSize = APX_LOG_LABEL_MAX_LEN;
      }
      MUTEX_LOCK(self->event_loop_lock);
      labelStr = soa_alloc(&self->allocator, labelSize + 1);
      MUTEX_UNLOCK(self->event_loop_lock);
      if (labelStr == NULL)
      {
        adt_str_delete(msgStr);
        return;
      }
      memcpy(labelStr, label, labelSize);
      labelStr[labelSize] = 0;
    }
    memset(&event, 0, sizeof(event));
    apx_event_pack_log_write(&event, level, labelStr, msgStr);
    apx_event_loop_append(&self->event_loop, &event);
  }
}

void apx_server_log(apx_server_t *self, apx_log_level_t level, const char *format, ...)
{
  va_list args;
  va_start(args, format);
  apx_server_log_vwrite(self, level, "SERVER", format, args);
  va_end(args);
}

void apx_server_log_write(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, ...)
{
  va_list args;
  va_start(args, format);
  apx_server_log_vwrite(self, level, label, format, args);
  va_end(args);
}


apx_error_t apx_server_append_event(apx_server_t *self, apx_event_t *event)
{
  apx_event_loop_append(&self->event_loop, event);
  return APX_NO_ERROR;
}

/**
 * Acquires the server global lock
 */
void apx_server_take_global_lock(apx_server_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->global_lock);
  }
}

/**
 * Releases the server global lock
 */
void apx_server_release_global_lock(apx_server_t *self)
{
  if (self != NULL)
  {
    MUTEX_UNLOCK(self->global_lock);
  }
}

apx_error_t apx_server_connect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance)
{
  if ((self != NULL) && (node_instance != NULL))
  {
    return apx_port_signature_map_connect_provide_ports(&self->port_signature_map, node_instance);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_server_connect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance)
{
  if ((self != NULL) && (node_instance != NULL))
  {
    return apx_port_signature_map_connect_require_ports(&self->port_signature_map, node_instance);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_server_disconnect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance)
{
  if ((self != NULL) && (node_instance != NULL))
  {
    return apx_port_signature_map_disconnect_provide_ports(&self->port_signature_map, node_instance);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_server_disconnect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance)
{
  if ((self != NULL) && (node_instance != NULL))
  {
    return apx_port_signature_map_disconnect_require_ports(&self->port_signature_map, node_instance);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

/**
 * This function is called without holding the server global lock
 */
apx_error_t apx_server_process_require_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *require_node_instance, apx_port_connector_change_table_t *connector_changes)
{
  if ((self != NULL) && (require_node_instance != NULL) && (connector_changes != NULL))
  {
    adt_ary_t affected_nodes;
    adt_ary_create(&affected_nodes, NULL);
    apx_error_t rc = touch_node_batch(&affected_nodes, require_node_instance);
    if (rc != APX_NO_ERROR)
    {
      adt_ary_destroy(&affected_nodes);
      return rc;
    }

    apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(require_node_instance);
    assert(connector_changes->num_ports == num_require_ports);
    for (apx_port_id_t port_id = 0u; port_id < num_require_ports; port_id++)
    {
      apx_port_instance_t *require_port;
      apx_port_connector_change_entry_t *entry;
      require_port = apx_node_instance_get_require_port(require_node_instance, port_id);
      entry = apx_port_connector_change_table_get_entry(connector_changes, port_id);
      assert((require_port != NULL) && (entry != NULL));
      if (entry->count > 0)
      {
        if (entry->count == 1)
        {
          apx_port_instance_t *provide_port = entry->data.port_instance;
          assert(provide_port != NULL);
          apx_node_instance_t *provide_node_instance = apx_port_instance_parent(provide_port);
          rc = touch_node_batch(&affected_nodes, provide_node_instance);
          if (rc != APX_NO_ERROR)
          {
            end_node_batches(&affected_nodes);
            return rc;
          }
          apx_port_count_t require_count = apx_port_connector_change_entry_get_connection_count(entry);
          apx_node_instance_send_require_port_count_data(require_node_instance, port_id, require_count);
          rc = apx_node_instance_handle_require_port_connected_to_provide_port(require_port, provide_port);
          if (rc != APX_NO_ERROR)
          {
            end_node_batches(&affected_nodes);
            return rc;
          }
          apx_port_id_t provide_port_id = apx_port_instance_port_id(provide_port);
          apx_port_connector_list_t *connectors =
            apx_node_instance_get_provide_port_connectors(provide_node_instance, provide_port_id);
          if (connectors != NULL)
          {
            apx_port_count_t count = apx_cap_port_count(apx_port_connector_list_length(connectors));
            apx_node_instance_send_provide_port_count_data(provide_node_instance, provide_port_id, count);
          }
        }
        else
        {
          // Multiple providers are available. This needs to be handled later
          end_node_batches(&affected_nodes);
          return APX_NOT_IMPLEMENTED_ERROR;
        }
      }
    }
    end_node_batches(&affected_nodes);
    apx_server_trigger_require_ports_connected_event(self, require_node_instance, connector_changes);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

/**
 * This function is called without holding the server global lock
 */
apx_error_t apx_server_process_provide_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *provide_node_instance, apx_port_connector_change_table_t *connector_changes)
{
  if ((self != NULL) && (provide_node_instance != NULL) && (connector_changes != NULL))
  {
    adt_ary_t affected_nodes;
    adt_ary_create(&affected_nodes, NULL);
    apx_error_t rc = touch_node_batch(&affected_nodes, provide_node_instance);
    if (rc != APX_NO_ERROR)
    {
      adt_ary_destroy(&affected_nodes);
      return rc;
    }

    apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(provide_node_instance);
    assert(connector_changes->num_ports == num_provide_ports);
    apx_node_instance_lock_port_connector_table(provide_node_instance);
    for (apx_port_id_t port_id = 0u; port_id < num_provide_ports; port_id++)
    {
      apx_port_instance_t *provide_port;
      apx_port_connector_change_entry_t *entry;
      entry = apx_port_connector_change_table_get_entry(connector_changes, port_id);
      provide_port = apx_node_instance_get_provide_port(provide_node_instance, port_id);
      assert(entry != NULL);
      assert(provide_port != NULL);
      if (entry->count > 0)
      {
        if (entry->count == 1)
        {
          apx_port_instance_t *require_port = entry->data.port_instance;
          assert(require_port != NULL);
          apx_node_instance_t *require_node_instance = apx_port_instance_parent(require_port);
          rc = touch_node_batch(&affected_nodes, require_node_instance);
          if (rc != APX_NO_ERROR)
          {
            apx_node_instance_unlock_port_connector_table(provide_node_instance);
            end_node_batches(&affected_nodes);
            return rc;
          }
          apx_port_id_t require_port_id = apx_port_instance_port_id(require_port);
          apx_node_instance_send_require_port_count_data(require_node_instance, require_port_id, 1u);
          rc = apx_node_instance_handle_provide_port_connected_to_require_port(provide_port, require_port);
          if (rc != APX_NO_ERROR)
          {
            apx_node_instance_unlock_port_connector_table(provide_node_instance);
            end_node_batches(&affected_nodes);
            return rc;
          }
        }
        else
        {
          int32_t i;
          for (i = 0; i < entry->count; i++)
          {
            apx_port_instance_t *require_port = adt_ary_value(entry->data.array, i);
            assert(require_port != NULL);
            apx_node_instance_t *require_node_instance = apx_port_instance_parent(require_port);
            rc = touch_node_batch(&affected_nodes, require_node_instance);
            if (rc != APX_NO_ERROR)
            {
              apx_node_instance_unlock_port_connector_table(provide_node_instance);
              end_node_batches(&affected_nodes);
              return rc;
            }
            apx_port_id_t require_port_id = apx_port_instance_port_id(require_port);
            apx_node_instance_send_require_port_count_data(require_node_instance, require_port_id, 1u);
            rc = apx_node_instance_handle_provide_port_connected_to_require_port(provide_port, require_port);
            if (rc != APX_NO_ERROR)
            {
              apx_node_instance_unlock_port_connector_table(provide_node_instance);
              end_node_batches(&affected_nodes);
              return rc;
            }
          }
        }
        apx_port_count_t count = apx_port_connector_change_entry_get_connection_count(entry);
        apx_node_instance_send_provide_port_count_data(provide_node_instance, port_id, count);
      }
    }
    apx_node_instance_unlock_port_connector_table(provide_node_instance);
    end_node_batches(&affected_nodes);
    apx_server_trigger_provide_ports_connected_event(self, provide_node_instance, connector_changes);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t touch_node_batch(adt_ary_t *affected_nodes, apx_node_instance_t *node)
{
  if ((affected_nodes != NULL) && (node != NULL))
  {
    int32_t const idx = adt_ary_index_of(affected_nodes, (void *)node);
    if (idx < 0)
    {
      apx_node_instance_begin_batch(node);
      adt_error_t const result = adt_ary_push(affected_nodes, (void *)node);
      if (result != ADT_NO_ERROR)
      {
        apx_node_instance_end_batch(node);
        return APX_MEM_ERROR;
      }
    }
  }
  return APX_NO_ERROR;
}

static void end_node_batches(adt_ary_t *affected_nodes)
{
  if (affected_nodes != NULL)
  {
    int32_t const num_nodes = adt_ary_length(affected_nodes);
    for (int32_t i = 0; i < num_nodes; i++)
    {
      apx_node_instance_t *node = (apx_node_instance_t *)adt_ary_value(affected_nodes, i);
      if (node != NULL)
      {
        apx_node_instance_end_batch(node);
      }
    }
    adt_ary_destroy(affected_nodes);
  }
}

/**
 * Note: Should only be used when caller holds globalLock
 */
apx_error_t apx_server_insert_modified_node_instance(apx_server_t *self, apx_node_instance_t *node_instance)
{
  if ((self != NULL) && (node_instance != NULL))
  {
    adt_error_t rc = adt_ary_push_unique(&self->modified_nodes, (void *)node_instance);
    if (rc == ADT_MEM_ERROR)
    {
      return APX_MEM_ERROR;
    }
    else if (rc != APX_NO_ERROR)
    {
      return APX_GENERIC_ERROR;
    }
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

/**
 * Note: Should only be used when caller holds globalLock
 */
adt_ary_t *apx_server_get_modified_node_instance(const apx_server_t *self)
{
  if (self != NULL)
  {
    return (adt_ary_t *)&self->modified_nodes;
  }
  return NULL;
}

/**
 * Note: Should only be used when caller holds globalLock
 */
void apx_server_clear_port_connector_changes(apx_server_t *self)
{
  if (self != NULL)
  {
    int32_t i;
    int32_t num_nodes = adt_ary_length(&self->modified_nodes);
    for (i = 0; i < num_nodes; i++)
    {
      apx_node_instance_t *node_instance = (apx_node_instance_t *)adt_ary_value(&self->modified_nodes, i);
      assert(node_instance != NULL);
      apx_node_instance_clear_provide_port_connector_changes(node_instance, true);
      apx_node_instance_clear_require_port_connector_changes(node_instance, true);
    }
    if (num_nodes > 0)
    {
      adt_ary_clear(&self->modified_nodes);
    }
    apx_port_signature_map_clear_provider_changes(&self->port_signature_map);
  }
}

void apx_server_take_provider_changes(apx_server_t *self, adt_ary_t *out_changes)
{
  if ((self != NULL) && (out_changes != NULL))
  {
    adt_ary_t *src = apx_port_signature_map_get_provider_changes(&self->port_signature_map);
    if (src != NULL)
    {
      int32_t const len = adt_ary_length(src);
      for (int32_t i = 0; i < len; i++)
      {
        apx_provider_change_t *change = (apx_provider_change_t *)adt_ary_value(src, i);
        if (change != NULL)
        {
          if (adt_ary_push(out_changes, change) != ADT_NO_ERROR)
          {
            apx_provider_change_delete(change);
          }
        }
      }
      adt_ary_clear(src);
    }
  }
}

void apx_server_process_provider_changes(apx_server_t *self, adt_ary_t *provider_changes)
{
  if ((self != NULL) && (provider_changes != NULL))
  {
    int32_t const len = adt_ary_length(provider_changes);
    for (int32_t i = 0; i < len; i++)
    {
      apx_provider_change_t *change = (apx_provider_change_t *)adt_ary_value(provider_changes, i);
      if ((change != NULL) && (change->old_provider != NULL) && (change->new_provider != NULL))
      {
        uint32_t const old_conn_id =
          apx_node_instance_get_connection_id(apx_port_instance_parent(change->old_provider));
        uint32_t const new_conn_id =
          apx_node_instance_get_connection_id(apx_port_instance_parent(change->new_provider));
        apx_server_trigger_provider_changed_event(
          self, old_conn_id, change->old_provider, new_conn_id, change->new_provider, change->reason);
      }
    }
  }
}

void apx_server_set_multiple_provider_policy(apx_server_t *self, apx_multiple_provider_policy_t policy)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->global_lock);
    apx_port_signature_map_set_policy(&self->port_signature_map, policy);
    MUTEX_UNLOCK(self->global_lock);
  }
}

apx_multiple_provider_policy_t apx_server_get_multiple_provider_policy(apx_server_t const *self)
{
  if (self != NULL)
  {
    return apx_port_signature_map_get_policy(&self->port_signature_map);
  }
  return APX_MULTIPLE_PROVIDER_POLICY_FIRST;
}

void apx_server_set_max_concurrent_connections(apx_server_t *self, uint32_t max_connections)
{
  if (self != NULL)
  {
    if (max_connections > APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT)
    {
      max_connections = APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT;
    }
    self->max_concurrent_connections = max_connections;
  }
}

uint32_t apx_server_get_max_concurrent_connections(apx_server_t const *self)
{
  if (self != NULL)
  {
    return self->max_concurrent_connections;
  }
  return 0u;
}

void apx_server_set_handshake_timeout_ms(apx_server_t *self, uint32_t timeout_ms)
{
  if (self != NULL)
  {
    apx_connection_manager_set_handshake_timeout_ms(&self->connection_manager, timeout_ms);
  }
}

uint32_t apx_server_get_handshake_timeout_ms(apx_server_t const *self)
{
  if (self != NULL)
  {
    return apx_connection_manager_get_handshake_timeout_ms(&self->connection_manager);
  }
  return 0u;
}

void apx_server_vdestroy_event(void *arg, apx_event_t *event)
{
  apx_server_t *self = (apx_server_t *)arg;
  apx_server_destroy_event(self, event);
}

#ifdef UNIT_TEST
void apx_server_run(apx_server_t *self)
{
  if (self != NULL)
  {
    apx_event_loop_run_all(&self->event_loop, apx_server_handle_event, (void *)self);
    apx_connection_manager_run(&self->connection_manager);
  }
}

apx_server_connection_t *apx_server_get_last_connection(apx_server_t const *self)
{
  if (self != NULL)
  {
    return apx_connection_manager_get_last_connection(&self->connection_manager);
  }
  return NULL;
}

apx_port_signature_map_t *apx_server_get_port_signature_map(apx_server_t const *self)
{
  if (self != NULL)
  {
    return (apx_port_signature_map_t *)&self->port_signature_map;
  }
  return NULL;
}

#endif


//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void apx_server_attach_and_start_connection(apx_server_t *self, apx_server_connection_t *new_connection)
{
  if (apx_connection_manager_get_num_connections(&self->connection_manager) < self->max_concurrent_connections)
  {
    apx_connection_manager_attach(&self->connection_manager, new_connection);
    apx_server_connection_set_server(new_connection, self);
    apx_server_trigger_connected_event(self, new_connection);
    apx_connection_base_start(&new_connection->base);
  }
  else
  {
    printf("[SERVER] Concurrent connection limit exceeded\n");
  }
}
static void apx_server_trigger_connected_event(apx_server_t *self, apx_server_connection_t *server_connection)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(server_connection != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->new_connection != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->new_connection);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_server_connection_event_func_t *callback = (apx_server_connection_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, server_connection);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_server_trigger_disconnected_event(apx_server_t *self, apx_server_connection_t *server_connection)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(server_connection != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->connection_closed != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->connection_closed);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_server_connection_event_func_t *callback = (apx_server_connection_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, server_connection);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

void apx_server_trigger_require_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(node_instance != NULL);
  assert(connector_changes != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->require_ports_connected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->require_ports_connected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_ports_connected_event_func_t *callback = (apx_ports_connected_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, node_instance, connector_changes);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

void apx_server_trigger_provide_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(node_instance != NULL);
  assert(connector_changes != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->provide_ports_connected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->provide_ports_connected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_ports_connected_event_func_t *callback = (apx_ports_connected_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, node_instance, connector_changes);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

void apx_server_trigger_require_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(node_instance != NULL);
  assert(connector_changes != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->require_ports_disconnected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->require_ports_disconnected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_ports_disconnected_event_func_t *callback = (apx_ports_disconnected_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, node_instance, connector_changes);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

void apx_server_trigger_provide_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(node_instance != NULL);
  assert(connector_changes != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->provide_ports_disconnected != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->provide_ports_disconnected);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_ports_disconnected_event_func_t *callback = (apx_ports_disconnected_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, node_instance, connector_changes);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

void apx_server_trigger_provider_changed_event(apx_server_t *self, uint32_t old_conn_id,
  apx_port_instance_t *old_provider, uint32_t new_conn_id, apx_port_instance_t *new_provider,
  apx_provider_change_reason_t reason)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  assert(self != NULL);
  assert(old_provider != NULL);
  assert(new_provider != NULL);

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->provider_changed != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->provider_changed);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);

  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_port_provider_change_event_func_t *callback =
      (apx_port_provider_change_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, old_conn_id, old_provider, new_conn_id, new_provider, reason);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static apx_error_t apx_server_init_extensions(apx_server_t *self)
{
  if (self != NULL)
  {
    adt_list_elem_t *iter = adt_list_iter_first(&self->extension_manager);
    while (iter != NULL)
    {
      apx_server_extension_t *extension = (apx_server_extension_t *)iter->pItem;
      if (extension->handler.init != NULL)
      {
        apx_error_t rc = extension->handler.init(self, extension->config);
        if (extension->config != NULL)
        {
          dtl_dv_dec_ref(extension->config);
          extension->config = NULL;
        }
        if (rc != APX_NO_ERROR)
        {
          return rc;
        }
        if (extension->name != NULL)
        {
          apx_server_log(self, APX_LOG_LEVEL_INFO, "Started extension %s", extension->name);
        }
      }
      iter = adt_list_iter_next(iter);
    }
    apx_server_flush_events(self);
  }
  return APX_NO_ERROR;
}

static void apx_server_stop_accepting_extensions(apx_server_t *self)
{
  if (self != NULL)
  {
    adt_list_elem_t *iter = adt_list_iter_last(&self->extension_manager);
    while (iter != NULL)
    {
      apx_server_extension_t *extension = (apx_server_extension_t *)iter->pItem;
      if (extension->handler.stop_accepting != NULL)
      {
        extension->handler.stop_accepting();
      }
      iter = adt_list_iter_prev(iter);
    }
  }
}

static void apx_server_shutdown_extensions(apx_server_t *self)
{
  if (self != NULL)
  {
    adt_list_elem_t *iter = adt_list_iter_last(&self->extension_manager);
    while (iter != NULL)
    {
      apx_server_extension_t *extension = (apx_server_extension_t *)iter->pItem;
      if (extension->handler.shutdown != NULL)
      {
        extension->handler.shutdown();
      }
      iter = adt_list_iter_prev(iter);
    }
  }
}

static void apx_server_handle_event(void *arg, apx_event_t *event)
{
  apx_server_t *self = (apx_server_t *)arg;
  if ((self != NULL) && (event != NULL))
  {
    apx_log_level_t level;
    char *label;
    adt_str_t *str;
    const char *msg = NULL;
    rmf_file_info_t *file_info = NULL;
    apx_server_connection_t *server_connection = NULL;
    switch (event->ev_type)
    {
    case APX_EVENT_LOG_WRITE:
      apx_event_unpack_log_write(event, &level, &label, &str);
      msg = adt_str_cstr(str);
      if (label != NULL)
      {
        size_t label_size = strlen(label);
        apx_server_trigger_log_write_event(self, level, label, msg);
        MUTEX_LOCK(self->event_loop_lock);
        soa_free(&self->allocator, label, label_size + 1);
        MUTEX_UNLOCK(self->event_loop_lock);
      }
      else
      {
        apx_server_trigger_log_write_event(self, level, "SERVER", msg);
      }
      adt_str_delete(str);
      break;
    case APX_EVENT_PROTOCOL_HEADER_ACCEPTED:
      apx_event_unpack_protocol_header_accepted(event, (apx_connection_base_t **)&server_connection);
      if (server_connection != NULL)
      {
        apx_server_connection_process_protocol_header_accepted_event(server_connection);
      }
      else
      {
        assert(0);
      }
      break;
    case APX_EVENT_REMOTE_FILE_PUBLISHED:
      apx_event_unpack_remote_file_published(event, (apx_connection_base_t **)&server_connection, &file_info);
      if ((server_connection != NULL) && (file_info != NULL))
      {
        apx_server_connection_process_remote_file_published_event(server_connection, file_info);
        rmf_file_info_delete(file_info);
      }
      else
      {
        assert(0);
      }
      break;
    case APX_EVENT_FILE_OPENED:
      apx_event_unpack_file_opened(event, (apx_connection_base_t **)&server_connection, &file_info);
      if ((server_connection != NULL) && (file_info != NULL))
      {
        apx_server_connection_process_file_opened_event(server_connection, file_info);
        rmf_file_info_delete(file_info);
      }
      else
      {
        assert(0);
      }
      break;
    case APX_EVENT_FILE_CLOSED:
      apx_event_unpack_file_closed(event, (apx_connection_base_t **)&server_connection, &file_info);
      if ((server_connection != NULL) && (file_info != NULL))
      {
        apx_server_connection_process_file_closed_event(server_connection, file_info);
        rmf_file_info_delete(file_info);
      }
      else
      {
        assert(0);
      }
      break;
    case APX_EVENT_BARRIER: {
      SEMAPHORE_T *sem = NULL;
      apx_event_unpack_barrier(event, &sem);
      if (sem != NULL)
      {
        SEMAPHORE_POST(*sem);
      }
    }
    break;
    default:
      printf("[SERVER] Unhandled event %d\n", (int)event->ev_type);
    }
  }
}

static void apx_server_trigger_log_write_event(
  apx_server_t *self, apx_log_level_t level, const char *label, const char *msg)
{
  adt_ary_t args;
  adt_ary_t callbacks;
  int32_t length = 0;
  int32_t i = 0;

  adt_ary_create(&args, NULL);
  adt_ary_create(&callbacks, NULL);

  MUTEX_LOCK(self->event_listener_lock);
  adt_list_elem_t *iter = adt_list_iter_first(&self->server_event_listeners);
  while (iter != NULL)
  {
    apx_server_event_listener_t *listener = (apx_server_event_listener_t *)iter->pItem;
    if ((listener != NULL) && (listener->server_write_log != NULL))
    {
      adt_ary_push(&args, (void *)listener->arg);
      adt_ary_push(&callbacks, (void *)listener->server_write_log);
      length++;
    }
    iter = adt_list_iter_next(iter);
  }
  MUTEX_UNLOCK(self->event_listener_lock);
  for (i = 0; i < length; i++)
  {
    void *arg = adt_ary_value(&args, i);
    apx_server_log_write_event_func_t *callback = (apx_server_log_write_event_func_t *)adt_ary_value(&callbacks, i);
    assert(callback != NULL);
    callback(arg, level, label, msg);
  }
  adt_ary_destroy(&args);
  adt_ary_destroy(&callbacks);
}

static void apx_server_destroy_event(apx_server_t *self, apx_event_t *event)
{
  if ((self != NULL) && (event != NULL))
  {
    apx_event_destroy(event, &self->allocator);
  }
}
#ifndef UNIT_TEST

static apx_error_t apx_server_start_thread(apx_server_t *self)
{
  self->is_event_thread_valid = true;
# ifdef _MSC_VER
  THREAD_CREATE(self->event_thread, thread_task, self, self->thread_id);
  if (self->event_thread == INVALID_HANDLE_VALUE)
  {
    self->is_event_thread_valid = false;
    return APX_THREAD_CREATE_ERROR;
  }
# else
  int rc = THREAD_CREATE(self->event_thread, thread_task, self);
  if (rc != 0)
  {
    self->is_event_thread_valid = false;
    return APX_THREAD_CREATE_ERROR;
  }
# endif
  return APX_NO_ERROR;
}

static apx_error_t apx_server_stop_thread(apx_server_t *self)
{
  if (self->is_event_thread_valid)
  {
# ifdef _MSC_VER
    DWORD result = WaitForSingleObject(self->event_thread, 5000);
    if (result == WAIT_TIMEOUT)
    {
      return APX_THREAD_JOIN_TIMEOUT_ERROR;
    }
    else if (result == WAIT_FAILED)
    {
      return APX_THREAD_JOIN_ERROR;
    }
    CloseHandle(self->event_thread);
    self->event_thread = INVALID_HANDLE_VALUE;
# else
    if (pthread_equal(pthread_self(), self->event_thread) == 0)
    {
      void *status;
      int s = pthread_join(self->event_thread, &status);
      if (s != 0)
      {
        return APX_THREAD_JOIN_ERROR;
      }
    }
    else
    {
      return APX_THREAD_JOIN_ERROR;
    }
# endif
    self->is_event_thread_valid = false;
  }
  return APX_NO_ERROR;
}

static THREAD_PROTO(thread_task, arg)
{
  apx_server_t *self = (apx_server_t *)arg;
  if (self != NULL)
  {
    apx_event_loop_run(&self->event_loop, apx_server_handle_event, (void *)self);
  }
  THREAD_RETURN(0);
}
#endif

void apx_server_set_require_signed_nodes(apx_server_t *self, bool require_signed)
{
  if (self != NULL)
  {
    self->require_signed_nodes = require_signed;
  }
}

bool apx_server_get_require_signed_nodes(apx_server_t const *self)
{
  if (self != NULL)
  {
    return self->require_signed_nodes;
  }
  return false;
}

apx_error_t apx_server_add_trusted_public_key(apx_server_t *self, const uint8_t *key_data, size_t key_len)
{
  if (self != NULL && key_data != NULL && key_len > 0)
  {
    adt_str_t *str = adt_str_new_bstr(key_data, key_data + key_len);
    if (str == NULL)
    {
      return APX_MEM_ERROR;
    }
    MUTEX_LOCK(self->global_lock);
    adt_ary_push(&self->trusted_public_keys, (void *)str);
    MUTEX_UNLOCK(self->global_lock);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_server_add_trusted_public_key_file(apx_server_t *self, const char *filepath)
{
  if (self != NULL && filepath != NULL)
  {
    FILE *fh = fopen(filepath, "rb");
    if (fh == NULL)
    {
      return APX_FILE_NOT_FOUND_ERROR;
    }
    fseek(fh, 0, SEEK_END);
    long sz = ftell(fh);
    fseek(fh, 0, SEEK_SET);
    if (sz <= 0 || sz > 65536)
    {
      fclose(fh);
      return APX_FILE_TOO_LARGE_ERROR;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (buf == NULL)
    {
      fclose(fh);
      return APX_MEM_ERROR;
    }
    size_t read_bytes = fread(buf, 1, (size_t)sz, fh);
    fclose(fh);
    apx_error_t rc = apx_server_add_trusted_public_key(self, buf, read_bytes);
    free(buf);
    return rc;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

int32_t apx_server_get_num_trusted_public_keys(apx_server_t const *self)
{
  if (self != NULL)
  {
    return adt_ary_length(&self->trusted_public_keys);
  }
  return -1;
}

apx_error_t apx_server_verify_node_digest_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t hash[RMF_SHA256_SIZE])
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  int32_t num_keys = adt_ary_length(&self->trusted_public_keys);

  if (sig_type == RMF_SIGNATURE_TYPE_NONE)
  {
    if (self->require_signed_nodes)
    {
      return APX_SIGNATURE_MISSING_ERROR;
    }
    return APX_NO_ERROR;
  }

  if (sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
  {
    if (sig_data == NULL || sig_len != RMF_SIGNATURE_SIZE_ECDSA_P256 || hash == NULL)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    if (num_keys == 0)
    {
      if (self->require_signed_nodes)
      {
        return APX_SIGNATURE_VERIFICATION_ERROR;
      }
      return APX_NO_ERROR;
    }

    for (int32_t i = 0; i < num_keys; i++)
    {
      adt_str_t *key_str = (adt_str_t *)adt_ary_value(&self->trusted_public_keys, i);
      if (key_str != NULL)
      {
        const char *key_cstr = adt_str_cstr(key_str);
        size_t key_len = (size_t)adt_str_size(key_str);
        apx_error_t rc =
          apx_crypto_verify_digest_signature(sig_type, (const uint8_t *)key_cstr, key_len, hash, sig_data, sig_len);
        if (rc == APX_NO_ERROR)
        {
          return APX_NO_ERROR;
        }
      }
    }
    return APX_SIGNATURE_VERIFICATION_ERROR;
  }

  return APX_UNSUPPORTED_ERROR;
}

apx_error_t apx_server_verify_node_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t *data, size_t data_len)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if (sig_type == RMF_SIGNATURE_TYPE_NONE)
  {
    if (self->require_signed_nodes)
    {
      return APX_SIGNATURE_MISSING_ERROR;
    }
    return APX_NO_ERROR;
  }

  if (sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256)
  {
    if (sig_data == NULL || sig_len != RMF_SIGNATURE_SIZE_ECDSA_P256 || (data == NULL && data_len > 0u))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    uint8_t hash[RMF_SHA256_SIZE];
    apx_error_t hash_rc = apx_crypto_sha256(data, data_len, hash);
    if (hash_rc != APX_NO_ERROR)
    {
      return hash_rc;
    }
    return apx_server_verify_node_digest_signature(self, sig_type, sig_data, sig_len, hash);
  }

  return APX_UNSUPPORTED_ERROR;
}

apx_error_t apx_server_configure_cache(apx_server_t *self, apx_node_cache_config_t const *cfg, char const *cache_path,
  char *warning_buf, size_t warning_buf_size)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apx_node_cache_configure(&self->node_cache, cfg, cache_path, warning_buf, warning_buf_size);
}

apx_node_cache_t *apx_server_get_node_cache(apx_server_t *self)
{
  if (self != NULL)
  {
    return &self->node_cache;
  }
  return NULL;
}
