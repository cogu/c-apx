/*****************************************************************************
 * \file      json_server.c
 * \author    Conny Gustafsson
 * \date      2020-03-07
 * \brief     Server that listens for messages forwarded by apx_control application
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "json_server.h"
#include "adt_list.h"
#include "apx_connection.h"
#include "msocket_server.h"
#include "osmacro.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
static void json_server_accept(void *arg, struct msocket_server_tag *srv, void *msocket);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static msocket_server_t *m_server = NULL;
static adt_list_t m_connections;
static MUTEX_T m_connections_lock;

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t json_server_init(apx_connection_t *apx_connection, uint8_t address_family)
{
  assert(apx_connection != NULL);
  m_server = msocket_server_new(address_family, json_server_connection_vdelete);
  if (m_server == NULL)
  {
    return APX_MEM_ERROR;
  }
  adt_list_create(&m_connections, NULL);
  MUTEX_INIT(m_connections_lock);

  msocket_handler_t handler;
  memset(&handler, 0, sizeof(msocket_handler_t));
  handler.stream_accept = json_server_accept;
  msocket_server_set_handler(m_server, &handler, apx_connection);
  return APX_NO_ERROR;
}

apx_error_t json_server_start_unix(const char *socket_path)
{
  msocket_server_unix_start(m_server, socket_path);
  return APX_NO_ERROR;
}

apx_error_t json_server_start_tcp(const char *bind_address, uint16_t port)
{
  (void)bind_address;
  msocket_server_start(m_server, NULL, 0, port);
  return APX_NO_ERROR;
}

void json_server_cleanup_connection(json_server_connection_t *connection)
{
  if (connection != NULL)
  {
    MUTEX_LOCK(m_connections_lock);
    if (adt_list_remove(&m_connections, connection))
    {
      msocket_server_cleanup_connection(m_server, connection);
    }
    MUTEX_UNLOCK(m_connections_lock);
  }
}

void json_server_shutdown(void)
{
  if (m_server != NULL)
  {
    msocket_server_stop_accepting(m_server);
    for (;;)
    {
      MUTEX_LOCK(m_connections_lock);
      adt_list_elem_t *item = adt_list_iter_first(&m_connections);
      if (item == NULL)
      {
        MUTEX_UNLOCK(m_connections_lock);
        break;
      }
      json_server_connection_t *connection = (json_server_connection_t *)item->pItem;
      adt_list_erase(&m_connections, item);
      MUTEX_UNLOCK(m_connections_lock);

      json_server_connection_delete(connection);
    }
    msocket_server_delete(m_server);
    m_server = NULL;
    adt_list_destroy(&m_connections);
    MUTEX_DESTROY(m_connections_lock);
  }
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void json_server_accept(void *arg, msocket_server_t *srv, void *msocket)
{
  (void)srv;
  json_server_connection_t *connection = json_server_connection_new((msocket_t *)msocket, (apx_connection_t *)arg);
  if (connection == NULL)
  {
    fprintf(stderr, "Failed to allocate JSON connection\n");
    msocket_delete((msocket_t *)msocket);
    return;
  }

  MUTEX_LOCK(m_connections_lock);
  adt_error_t const result = adt_list_insert(&m_connections, connection);
  MUTEX_UNLOCK(m_connections_lock);
  if (result != ADT_NO_ERROR)
  {
    fprintf(stderr, "Failed to track JSON connection: %d\n", (int)result);
    json_server_connection_delete(connection);
    return;
  }

  msocket_error_t const error = json_server_connection_start(connection);
  if (error != MSOCKET_NO_ERROR)
  {
    fprintf(stderr, "Failed to start JSON connection: %d\n", (int)error);
    json_server_cleanup_connection(connection);
  }
}
