/*****************************************************************************
 * \file      connection_manager.c
 * \author    Conny Gustafsson
 * \date      2018-12-28
 * \brief     Server connection manager
 *
 * Copyright (c) 2018-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/connection_manager.h"
#include "adt_ary.h"
#include "apx/cfg.h"
#include "apx/server.h"
#include "apx/util.h"
#include <stdio.h>
#ifdef _WIN32
# include <process.h>
#endif
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define CLEANUP_WAIT_TIME 500

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static uint32_t apx_connection_manager_generate_connection_id(apx_connection_manager_t *self);
THREAD_PROTO(cleanup_task, arg);
static void apx_connection_manager_cleanup_task_main(apx_connection_manager_t *self, int32_t num_inactive_connections);
static void audit_handshake_timeouts_internal(apx_connection_manager_t *self, uint64_t now_ns);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
void apx_connection_manager_create(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    SPINLOCK_INIT(self->lock);
    MUTEX_INIT(self->cleanup_lock);
    COND_INIT(self->cleanup_cond);
    adt_list_create(
      &self->active_connections, apx_connection_base_vdelete); // the base class has the actual destructor using vtable
    adt_list_create(&self->inactive_connections, apx_connection_base_vdelete);
    adt_u32Set_create(&self->connection_id_set);
    self->next_connection_id = 0u;
    self->num_connections = 0u;
    self->handshake_timeout_ms = APX_SERVER_DEFAULT_HANDSHAKE_TIMEOUT_MS;
    self->cleanup_thread_running = false;
    self->cleanup_thread_valid = false;
  }
}

void apx_connection_manager_destroy(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    apx_connection_manager_stop(self);
    adt_list_destroy(&self->active_connections);
    adt_list_destroy(&self->inactive_connections);
    adt_u32Set_destroy(&self->connection_id_set);
    COND_DESTROY(self->cleanup_cond);
    MUTEX_DESTROY(self->cleanup_lock);
    SPINLOCK_DESTROY(self->lock);
  }
}

void apx_connection_manager_start(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->cleanup_lock);
    self->cleanup_thread_running = true;
    MUTEX_UNLOCK(self->cleanup_lock);
    self->cleanup_thread_valid = true;
#ifdef _WIN32
    THREAD_CREATE(self->cleanup_thread, cleanup_task, (void *)self, self->cleanup_thread_id);
#else
    THREAD_CREATE(self->cleanup_thread, cleanup_task, (void *)self);
#endif
  }
}

void apx_connection_manager_stop(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    if (self->cleanup_thread_valid == true)
    {
#ifndef _WIN32
      void *result;
#endif
      MUTEX_LOCK(self->cleanup_lock);
      self->cleanup_thread_running = false;
      COND_SIGNAL(self->cleanup_cond);
      MUTEX_UNLOCK(self->cleanup_lock);
#ifdef _WIN32
      WaitForSingleObject(self->cleanup_thread, INFINITE);
      CloseHandle(self->cleanup_thread);
#else
      pthread_join(self->cleanup_thread, &result);
#endif
      self->cleanup_thread_valid = false;
    }

    adt_ary_t connections;
    adt_ary_create(&connections, NULL);
    SPINLOCK_ENTER(self->lock);
    adt_list_elem_t *iter = adt_list_iter_first(&self->active_connections);
    while (iter != NULL)
    {
      adt_ary_push(&connections, iter->pItem);
      iter = adt_list_iter_next(iter);
    }
    iter = adt_list_iter_first(&self->inactive_connections);
    while (iter != NULL)
    {
      adt_ary_push(&connections, iter->pItem);
      iter = adt_list_iter_next(iter);
    }
    SPINLOCK_LEAVE(self->lock);

    int32_t i;
    int32_t num_connections = adt_ary_length(&connections);
    for (i = 0; i < num_connections; i++)
    {
      apx_server_connection_t *conn = (apx_server_connection_t *)adt_ary_value(&connections, i);
      if (conn != NULL)
      {
        apx_connection_base_stop(&conn->base);
        apx_connection_base_close(&conn->base);
      }
    }
    adt_ary_destroy(&connections);
  }
}

void apx_connection_manager_attach(apx_connection_manager_t *self, apx_server_connection_t *connection)
{
  if ((self != NULL) && (connection != NULL))
  {
    uint32_t connection_id;
    SPINLOCK_ENTER(self->lock);
    connection_id = apx_connection_manager_generate_connection_id(self);
    apx_server_connection_set_connection_id(connection, connection_id);
    adt_list_insert_unique(&self->active_connections, connection);
    self->num_connections++;
    SPINLOCK_LEAVE(self->lock);
    apx_server_connection_connected_notification(connection);
    if (connection->parent != NULL)
    {
      apx_server_log(connection->parent, APX_LOG_LEVEL_INFO, "New connection %d", (int)connection_id);
    }
  }
}

void apx_connection_manager_detach(apx_connection_manager_t *self, apx_server_connection_t *connection)
{
  if ((self != NULL) && (connection != NULL))
  {
    adt_list_elem_t *iter;
    SPINLOCK_ENTER(self->lock);
    iter = adt_list_find(&self->active_connections, (void *)connection);
    if (iter != NULL)
    {
      adt_list_erase(&self->active_connections, iter);
      adt_list_insert(&self->inactive_connections, connection);
      if (self->num_connections > 0u)
      {
        self->num_connections--;
      }
    }
    SPINLOCK_LEAVE(self->lock);
  }
}

apx_server_connection_t *apx_connection_manager_get_last_connection(apx_connection_manager_t const *self)
{
  if (self != NULL)
  {
    apx_server_connection_t *retval = NULL;
    SPINLOCK_ENTER(((apx_connection_manager_t *)self)->lock);
    if (adt_list_is_empty(&self->active_connections) == false)
    {
      retval = (apx_server_connection_t *)adt_list_last(&self->active_connections);
    }
    SPINLOCK_LEAVE(((apx_connection_manager_t *)self)->lock);
    return retval;
  }
  return NULL;
}

int32_t apx_connection_manager_get_active_connections(apx_connection_manager_t *self, adt_ary_t *array)
{
  int32_t count = 0;
  if ((self != NULL) && (array != NULL))
  {
    SPINLOCK_ENTER(self->lock);
    adt_list_elem_t *iter = adt_list_iter_first(&self->active_connections);
    while (iter != NULL)
    {
      if (iter->pItem != NULL)
      {
        adt_ary_push(array, iter->pItem);
        count++;
      }
      iter = adt_list_iter_next(iter);
    }
    SPINLOCK_LEAVE(self->lock);
  }
  return count;
}

uint32_t apx_connection_manager_get_num_connections(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    uint32_t retval;
    SPINLOCK_ENTER(self->lock);
    retval = self->num_connections;
    SPINLOCK_LEAVE(self->lock);
    return retval;
  }
  return 0u;
}

void apx_connection_manager_set_handshake_timeout_ms(apx_connection_manager_t *self, uint32_t timeout_ms)
{
  if (self != NULL)
  {
    SPINLOCK_ENTER(self->lock);
    self->handshake_timeout_ms = timeout_ms;
    SPINLOCK_LEAVE(self->lock);
  }
}

uint32_t apx_connection_manager_get_handshake_timeout_ms(apx_connection_manager_t const *self)
{
  if (self != NULL)
  {
    uint32_t retval;
    SPINLOCK_ENTER(((apx_connection_manager_t *)self)->lock);
    retval = self->handshake_timeout_ms;
    SPINLOCK_LEAVE(((apx_connection_manager_t *)self)->lock);
    return retval;
  }
  return 0u;
}


#ifdef UNIT_TEST
# define APX_SERVER_RUN_CYCLES 10

void apx_connection_manager_audit_handshake_timeouts(apx_connection_manager_t *self, uint64_t now_ns)
{
  if (self != NULL)
  {
    audit_handshake_timeouts_internal(self, now_ns);
  }
}

void apx_connection_manager_run(apx_connection_manager_t *self)
{
  if (self != NULL)
  {
    int32_t i;
    for (i = 0; i < APX_SERVER_RUN_CYCLES; i++)
    {
      int32_t num_inactive_connections;
      adt_list_elem_t *it = adt_list_iter_first(&self->active_connections);
      // run the event loop of each active connection
      while (it != NULL)
      {
        apx_server_connection_t *server_connection = (apx_server_connection_t *)it->pItem;
        apx_server_connection_run(server_connection);
        it = adt_list_iter_next(it);
      }
      it = adt_list_iter_first(&self->inactive_connections);
      // run the event loop of each inactive connection
      while (it != NULL)
      {
        apx_server_connection_t *server_connection = (apx_server_connection_t *)it->pItem;
        apx_server_connection_run(server_connection);
        it = adt_list_iter_next(it);
      }
      // run the cleanup task
      num_inactive_connections = adt_list_length(&self->inactive_connections);
      apx_connection_manager_cleanup_task_main(self, num_inactive_connections);
    }
  }
}


#endif


//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

/**
 * Generates a unique connection ID by comparing ID candidates against its internal set data structure
 * This function assumes that max_concurrent_connections is much less than 2^32-1 and that the caller has
 * previously checked that self->numConnections < max_concurrent_connections
 */
static uint32_t apx_connection_manager_generate_connection_id(apx_connection_manager_t *self)
{
  for (;;)
  {
    bool result = adt_u32Set_contains(&self->connection_id_set, self->next_connection_id);
    if (result == false)
    {
      adt_u32Set_insert(&self->connection_id_set, self->next_connection_id);
      break;
    }
    self->next_connection_id++;
    if (self->next_connection_id == APX_INVALID_CONNECTION_ID)
    {
      self->next_connection_id++;
    }
  }
  return self->next_connection_id;
}


THREAD_PROTO(cleanup_task, arg)
{
  apx_connection_manager_t *self = (apx_connection_manager_t *)arg;
  if (self != NULL)
  {
    MUTEX_LOCK(self->cleanup_lock);
    while (self->cleanup_thread_running)
    {
      uint32_t const timeout_ms = apx_connection_manager_get_handshake_timeout_ms(self);
      uint32_t wait_ms = CLEANUP_WAIT_TIME;
      if ((timeout_ms > 0u) && (timeout_ms < wait_ms))
      {
        wait_ms = (timeout_ms / 2u >= 20u) ? (timeout_ms / 2u) : 20u;
      }
      bool timed_out = false;
      COND_TIMEDWAIT_MS(self->cleanup_cond, self->cleanup_lock, wait_ms, timed_out);
      (void)timed_out;
      if (!self->cleanup_thread_running)
      {
        break;
      }
      MUTEX_UNLOCK(self->cleanup_lock);
      audit_handshake_timeouts_internal(self, apx_get_monotonic_time_ns());
      SPINLOCK_ENTER(self->lock);
      int32_t const num_inactive_connections = adt_list_length(&self->inactive_connections);
      SPINLOCK_LEAVE(self->lock);
      apx_connection_manager_cleanup_task_main(self, num_inactive_connections);
      MUTEX_LOCK(self->cleanup_lock);
    }
    MUTEX_UNLOCK(self->cleanup_lock);
  }
  THREAD_RETURN(0);
}

static void audit_handshake_timeouts_internal(apx_connection_manager_t *self, uint64_t now_ns)
{
  if ((self == NULL) || (now_ns == 0u))
  {
    return;
  }
  adt_ary_t timed_out_connections;
  adt_ary_create(&timed_out_connections, NULL);

  SPINLOCK_ENTER(self->lock);
  uint32_t const timeout_ms = self->handshake_timeout_ms;
  if (timeout_ms > 0u)
  {
    uint64_t const timeout_ns = (uint64_t)timeout_ms * UINT64_C(1000000);
    adt_list_elem_t *iter = adt_list_iter_first(&self->active_connections);
    while (iter != NULL)
    {
      adt_list_elem_t *next = adt_list_iter_next(iter);
      apx_server_connection_t *conn = (apx_server_connection_t *)iter->pItem;
      if (conn != NULL)
      {
        apx_connection_state_t const state = apx_server_connection_get_connection_state(conn);
        if (state != APX_CONNECTION_STATE_ACCEPTED)
        {
          uint64_t const connect_ns = apx_server_connection_get_connect_monotonic_time_ns(conn);
          if ((connect_ns > 0u) && (now_ns >= connect_ns) && ((now_ns - connect_ns) >= timeout_ns))
          {
            adt_list_erase(&self->active_connections, iter);
            adt_list_insert(&self->inactive_connections, conn);
            if (self->num_connections > 0u)
            {
              self->num_connections--;
            }
            adt_ary_push(&timed_out_connections, conn);
          }
        }
      }
      iter = next;
    }
  }
  SPINLOCK_LEAVE(self->lock);

  int32_t const num_timed_out = adt_ary_length(&timed_out_connections);
  for (int32_t i = 0; i < num_timed_out; i++)
  {
    apx_server_connection_t *conn = (apx_server_connection_t *)adt_ary_value(&timed_out_connections, i);
    if (conn != NULL)
    {
      apx_server_t *server = conn->parent;
      uint32_t const connection_id = conn->base.connection_id;
      if (server != NULL)
      {
        apx_server_log(
          server, APX_LOG_LEVEL_WARNING, "Handshake timeout: closing inactive connection %u", connection_id);
      }
      apx_connection_base_close(&conn->base);
      if (server != NULL)
      {
        apx_server_detach_connection(server, conn);
      }
      else if (apx_server_connection_mark_disconnected(conn))
      {
        apx_server_connection_disconnected_notification(conn);
      }
    }
  }
  adt_ary_destroy(&timed_out_connections);
}

/**
 * Called by cleanup_task thread (or from internal run function during unit test)
 */
static void apx_connection_manager_cleanup_task_main(apx_connection_manager_t *self, int32_t num_inactive_connections)
{
  for (int32_t i = 0; i < num_inactive_connections; i++)
  {
    apx_server_connection_t *serverConnection = NULL;
    SPINLOCK_ENTER(self->lock);
    adt_list_elem_t *iter = adt_list_iter_first(&self->inactive_connections);
    while (iter != NULL)
    {
      apx_server_connection_t *candidate = (apx_server_connection_t *)iter->pItem;
      if ((candidate != NULL) && (apx_connection_base_get_num_pending_worker_commands(&candidate->base) == 0u))
      {
        adt_list_erase(&self->inactive_connections, iter);
        serverConnection = candidate;
        break;
      }
      iter = adt_list_iter_next(iter);
    }
    SPINLOCK_LEAVE(self->lock);
    if (serverConnection == NULL)
    {
      break;
    }
    apx_server_t *server = serverConnection->parent;
    uint32_t const connection_id = serverConnection->base.connection_id;
    if (server != NULL)
    {
      apx_server_log(server, APX_LOG_LEVEL_DEBUG, "[%u] Connection cleanup started", connection_id);
    }
    apx_connection_base_stop(&serverConnection->base);
    apx_connection_base_close(&serverConnection->base);
    if (server != NULL)
    {
      apx_server_flush_events(server);
      apx_server_take_global_lock(server);
      apx_server_release_global_lock(server);
    }
    apx_connection_base_delete(&serverConnection->base);
    if (server != NULL)
    {
      apx_server_log(server, APX_LOG_LEVEL_DEBUG, "[%u] Connection cleanup complete", connection_id);
    }
  }
}
