/*****************************************************************************
 * \file      socket_client_connection.c
 * \author    Conny Gustafsson
 * \date      2018-12-31
 * \brief     Client socket connection class
 *
 * Copyright (c) 2018-2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include <assert.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#ifdef _MSC_VER
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <Windows.h>
#endif
#ifdef UNIT_TEST
# include "testsocket.h"
#else
# include "msocket.h"
# if defined(MSOCKET_ENABLE_TLS)
#  include "msocket_tls.h"
# endif
#endif
#include "apx/socket_client_connection.h"
// #include "apx/logging.h"
#include "apx/file_manager.h"
#include "apx/numheader.h"
#include "bstr.h"
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define SEND_BUFFER_GROW_SIZE 4096 // 4KB
// #define MAX_DEBUG_BYTES 100
// #define MAX_DEBUG_MSG_SIZE 400
// #define HEX_DATA_LEN 3u

#ifdef UNIT_TEST
# define SOCKET_TYPE testsocket_t
# define SOCKET_OBJECT_DELETE testsocket_delete
# define SOCKET_START_IO(x)
# define SOCKET_SET_HANDLER testsocket_set_client_handler
# define SOCKET_SEND testsocket_client_send
# define SOCKET_OBJECT_CLOSE(x)
#else
# define SOCKET_OBJECT_DELETE msocket_delete
# define SOCKET_TYPE msocket_t
# define SOCKET_START_IO(x) msocket_start_io(x)
# define SOCKET_SET_HANDLER msocket_sethandler
# define SOCKET_SEND msocket_send
# define SOCKET_OBJECT_CLOSE(x) msocket_close(x)
#endif


//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void register_msocket_handler(apx_client_socket_connection_t *self, SOCKET_TYPE *socketObject);
static void create_connection_interface_vtable(
  apx_client_socket_connection_t *self, apx_connection_interface_t *interface);

// msocket API
static void on_socket_connected(void *arg, void *socket, const char *addr, uint16_t port);
static void on_socket_disconnected(void *arg, void *socket);
static msocket_error_t on_socket_data(void *arg, void *socket, const uint8_t *data, const uint32_t num_bytes,
  uint32_t *consumed_bytes, uint32_t *msg_size_hint);

// APX BaseConnection API
static void apx_client_socket_connection_close(apx_client_socket_connection_t *self);
static void apx_client_socket_connection_vclose(void *arg);
static void apx_client_socket_connection_start(apx_client_socket_connection_t *self);
static void apx_client_socket_connection_vstart(void *arg);

// ConnectionInterface API
static int32_t apx_client_socket_connection_transmit_max_bytes_avaiable(apx_client_socket_connection_t *self);
static int32_t apx_client_socket_connection_transmit_current_bytes_avaiable(apx_client_socket_connection_t *self);
static void apx_client_socket_connection_transmit_begin(apx_client_socket_connection_t *self);
static void apx_client_socket_connection_transmit_end(apx_client_socket_connection_t *self);
static apx_error_t apx_client_socket_connection_transmit_data_message(apx_client_socket_connection_t *self,
  uint32_t write_address, bool more_bit, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
static apx_error_t apx_client_socket_connection_transmit_direct_message(
  apx_client_socket_connection_t *self, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
static void send_packet(apx_client_socket_connection_t *self);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_client_socket_connection_create(
  apx_client_socket_connection_t *self, SOCKET_TYPE *socket_object, apx_connection_type_t connection_type)
{
  if (self != NULL)
  {
    apx_connection_base_vtable_t base_connection_vtable;
    apx_connection_interface_t connection_interface;
    MUTEX_INIT(self->lock);
    self->default_buffer_size = SEND_BUFFER_GROW_SIZE;
    self->connect_timeout_ms = 0u;
    self->socket_object = NULL;
    apx_connection_base_vtable_create(&base_connection_vtable, apx_client_socket_connection_vdestroy,
      apx_client_socket_connection_vstart, apx_client_socket_connection_vclose);
    create_connection_interface_vtable(self, &connection_interface);
    apx_error_t result = apx_client_connection_create(&self->base, &base_connection_vtable, &connection_interface);
    if (result != APX_NO_ERROR)
    {
      return result;
    }
    apx_client_connection_set_connection_type(&self->base, connection_type);
    adt_bytearray_create(&self->send_buffer);
    adt_bytearray_set_growth_size(&self->send_buffer, self->default_buffer_size);
    register_msocket_handler(self, socket_object);
    apx_connection_base_start(&self->base.base);
    return APX_NO_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_client_socket_connection_destroy(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    apx_connection_base_stop(&self->base.base);
    if (self->socket_object != NULL)
    {
      SOCKET_OBJECT_CLOSE(self->socket_object);
      SOCKET_OBJECT_DELETE(self->socket_object);
      self->socket_object = NULL;
    }
    apx_client_connection_destroy(&self->base);
    adt_bytearray_destroy(&self->send_buffer);
    MUTEX_DESTROY(self->lock);
  }
}

void apx_client_socket_connection_vdestroy(void *arg)
{
  apx_client_socket_connection_destroy((apx_client_socket_connection_t *)arg);
}

apx_client_socket_connection_t *apx_client_socket_connection_new(
  SOCKET_TYPE *socket_object, apx_connection_type_t connection_type)
{
  apx_client_socket_connection_t *self =
    (apx_client_socket_connection_t *)malloc(sizeof(apx_client_socket_connection_t));
  if (self != NULL)
  {
    apx_error_t errorCode = apx_client_socket_connection_create(self, socket_object, connection_type);
    if (errorCode != APX_NO_ERROR)
    {
      free(self);
      self = NULL;
    }
  }
  return self;
}

apx_connection_type_t apx_client_socket_connection_get_connection_type(apx_client_socket_connection_t const *self)
{
  if (self != NULL)
  {
    return apx_client_connection_get_connection_type(&self->base);
  }
  return APX_CONNECTION_TYPE_DEFAULT;
}

#ifndef UNIT_TEST
void apx_client_socket_connection_set_connect_timeout_ms(apx_client_socket_connection_t *self, uint32_t timeout_ms)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    self->connect_timeout_ms = timeout_ms;
    MUTEX_UNLOCK(self->lock);
  }
}

apx_error_t apx_client_socket_connection_connect_tcp(
  apx_client_socket_connection_t *self, const char *address, uint16_t port)
{
  if (self != NULL && address != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    uint8_t const addr_family = (strchr(address, ':') != NULL) ? MSOCKET_ADDR_INET6 : MSOCKET_ADDR_INET;
    msocket_t *socketObject = msocket_new(addr_family);
    if (socketObject != NULL)
    {
      MUTEX_LOCK(self->lock);
      uint32_t const timeout_ms = self->connect_timeout_ms;
      MUTEX_UNLOCK(self->lock);
      msocket_set_connect_timeout_ms(socketObject, timeout_ms);
      register_msocket_handler(self, socketObject);
      msocket_error_t const result = msocket_connect(socketObject, address, port);
      if (result != MSOCKET_NO_ERROR)
      {
        retval = APX_CONNECTION_ERROR;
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

apx_error_t apx_client_socket_connection_connect_tls(
  apx_client_socket_connection_t *self, const char *address, uint16_t port, const msocket_tls_config_t *tls_config)
{
# if defined(MSOCKET_ENABLE_TLS)
  if (self != NULL && address != NULL && tls_config != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    uint8_t const addr_family = (strchr(address, ':') != NULL) ? MSOCKET_ADDR_INET6 : MSOCKET_ADDR_INET;
    msocket_t *socketObject = msocket_new(addr_family);
    if (socketObject != NULL)
    {
      MUTEX_LOCK(self->lock);
      uint32_t const timeout_ms = self->connect_timeout_ms;
      MUTEX_UNLOCK(self->lock);
      msocket_set_connect_timeout_ms(socketObject, timeout_ms);
      register_msocket_handler(self, socketObject);
      msocket_error_t const result = msocket_connect_tls(socketObject, address, port, tls_config);
      if (result != MSOCKET_NO_ERROR)
      {
        retval = APX_CONNECTION_ERROR;
      }
    }
    else
    {
      retval = APX_MEM_ERROR;
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
# else
  (void)self;
  (void)address;
  (void)port;
  (void)tls_config;
  return APX_NOT_IMPLEMENTED_ERROR;
# endif
}
# ifndef _WIN32
apx_error_t apx_client_socket_connection_connect_unix(apx_client_socket_connection_t *self, const char *socket_path)
{
  if (self != NULL && socket_path != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    msocket_t *socket_object = msocket_new(MSOCKET_ADDR_UNIX);
    if (socket_object != NULL)
    {
      register_msocket_handler(self, socket_object);
      msocket_error_t const result = msocket_unix_connect(socket_object, socket_path);
      if (result != MSOCKET_NO_ERROR)
      {
        retval = APX_CONNECTION_ERROR;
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

apx_error_t apx_client_socket_connection_connect_vsock(
  apx_client_socket_connection_t *self, uint32_t cid, uint32_t port)
{
  if (self != NULL && port != 0u)
  {
    apx_error_t retval = APX_NO_ERROR;
    msocket_t *socket_object = msocket_new(MSOCKET_ADDR_VSOCK);
    if (socket_object != NULL)
    {
      register_msocket_handler(self, socket_object);
      msocket_error_t const result = msocket_vsock_connect(socket_object, cid, port);
      if (result != MSOCKET_NO_ERROR)
      {
        retval = APX_CONNECTION_ERROR;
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
# endif // _WIN32
#endif // UNIT_TEST

void apx_client_socket_connection_set_file_published_notification(
  apx_client_socket_connection_t *self, apx_client_file_published_func_t *func, void *arg)
{
  if (self != NULL)
  {
    apx_client_connection_set_file_published_notification(&self->base, func, arg);
  }
}

void apx_client_socket_connection_set_greeting_accepted_notification(
  apx_client_socket_connection_t *self, apx_client_greeting_accepted_func_t *func, void *arg)
{
  if (self != NULL)
  {
    apx_client_connection_set_greeting_accepted_notification(&self->base, func, arg);
  }
}

void apx_client_socket_connection_set_disconnected_notification(
  apx_client_socket_connection_t *self, apx_client_disconnected_func_t *func, void *arg)
{
  if (self != NULL)
  {
    apx_client_connection_set_disconnected_notification(&self->base, func, arg);
  }
}

// ConnectionInterface API
int32_t apx_client_socket_connection_vtransmit_max_bytes_avaiable(void *arg)
{
  return apx_client_socket_connection_transmit_max_bytes_avaiable((apx_client_socket_connection_t *)arg);
}

int32_t apx_client_socket_connection_vtransmit_current_bytes_avaiable(void *arg)
{
  return apx_client_socket_connection_transmit_current_bytes_avaiable((apx_client_socket_connection_t *)arg);
}

void apx_client_socket_connection_vtransmit_begin(void *arg)
{
  apx_client_socket_connection_transmit_begin((apx_client_socket_connection_t *)arg);
}

void apx_client_socket_connection_vtransmit_end(void *arg)
{
  apx_client_socket_connection_transmit_end((apx_client_socket_connection_t *)arg);
}

apx_error_t apx_client_socket_connection_vtransmit_data_message(
  void *arg, uint32_t write_address, bool more_bit, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available)
{
  return apx_client_socket_connection_transmit_data_message(
    (apx_client_socket_connection_t *)arg, write_address, more_bit, msg_data, msg_size, bytes_available);
}

apx_error_t apx_client_socket_connection_vtransmit_direct_message(
  void *arg, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available)
{
  return apx_client_socket_connection_transmit_direct_message(
    (apx_client_socket_connection_t *)arg, msg_data, msg_size, bytes_available);
}


#ifdef UNIT_TEST

void apx_client_socket_connection_attach_node_manager(
  apx_client_socket_connection_t *self, apx_node_manager_t *node_manager)
{
  if ((self != NULL) && (node_manager != NULL))
  {
    apx_client_connection_attach_node_manager(&self->base, node_manager);
  }
}

apx_error_t apx_client_socket_connection_build_node(apx_client_socket_connection_t *self, char const *definition_text)
{
  if (self != NULL)
  {
    apx_node_manager_t *node_manager = apx_client_connection_get_node_manager(&self->base);
    if (node_manager == NULL)
    {
      return APX_NULL_PTR_ERROR;
    }
    apx_error_t retval = apx_node_manager_build_node(node_manager, definition_text);
    if (retval == APX_NO_ERROR)
    {
      apx_node_instance_t *node_instance = apx_node_manager_get_last_attached(node_manager);
      assert(node_instance != NULL);
      apx_client_connection_attach_node_instance(&self->base, node_instance);
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_client_socket_connection_run(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    apx_client_connection_run(&self->base);
  }
}
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////


static void register_msocket_handler(apx_client_socket_connection_t *self, SOCKET_TYPE *socket_object)
{
  if (socket_object != NULL)
  {
    msocket_handler_t handler_table;
    memset(&handler_table, 0, sizeof(handler_table));
    handler_table.tcp_connected = on_socket_connected;
    handler_table.tcp_data = on_socket_data;
    handler_table.tcp_disconnected = on_socket_disconnected;
    SOCKET_SET_HANDLER(socket_object, &handler_table, self);
    MUTEX_LOCK(self->lock);
    self->socket_object = socket_object;
    MUTEX_UNLOCK(self->lock);
  }
}


static void create_connection_interface_vtable(
  apx_client_socket_connection_t *self, apx_connection_interface_t *interface)
{
  memset(interface, 0, sizeof(apx_connection_interface_t));
  interface->arg = (void *)self;
  interface->transmit_max_buffer_size = apx_client_socket_connection_vtransmit_max_bytes_avaiable;
  interface->transmit_current_bytes_avaiable = apx_client_socket_connection_vtransmit_current_bytes_avaiable;
  interface->transmit_begin = apx_client_socket_connection_vtransmit_begin;
  interface->transmit_end = apx_client_socket_connection_vtransmit_end;
  interface->transmit_data_message = apx_client_socket_connection_vtransmit_data_message;
  interface->transmit_direct_message = apx_client_socket_connection_vtransmit_direct_message;
}

// msocket API

static void on_socket_connected(void *arg, void *socket, const char *addr, uint16_t port)
{
  apx_client_socket_connection_t *self;
  (void)socket;
  (void)addr;
  (void)port;
  self = (apx_client_socket_connection_t *)arg;
  apx_client_connection_connected_notification(&self->base);
}

static msocket_error_t on_socket_data(void *arg, void *socket, const uint8_t *data, const uint32_t num_bytes,
  uint32_t *consumed_bytes, uint32_t *msg_size_hint)
{
  (void)socket;
  apx_client_socket_connection_t *self = (apx_client_socket_connection_t *)arg;
  int retval = apx_client_connection_on_data_received(&self->base, data, num_bytes, consumed_bytes, msg_size_hint);
  return (retval == 0) ? MSOCKET_NO_ERROR : MSOCKET_GENERIC_ERROR;
}

static void on_socket_disconnected(void *arg, void *socket)
{
  (void)socket;
  apx_client_socket_connection_t *self = (apx_client_socket_connection_t *)arg;
  apx_client_connection_disconnected_notification(&self->base);
}

static void apx_client_socket_connection_close(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    SOCKET_TYPE *sock = self->socket_object;
    MUTEX_UNLOCK(self->lock);
    if (sock != NULL)
    {
      SOCKET_OBJECT_CLOSE(sock);
    }
  }
}

static void apx_client_socket_connection_vclose(void *arg)
{
  apx_client_socket_connection_close((apx_client_socket_connection_t *)arg);
}

static void apx_client_socket_connection_start(apx_client_socket_connection_t *self)
{
  apx_client_connection_start(&self->base);
}

static void apx_client_socket_connection_vstart(void *arg)
{
  apx_client_socket_connection_start((apx_client_socket_connection_t *)arg);
}

static int32_t apx_client_socket_connection_transmit_max_bytes_avaiable(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    return (int32_t)self->default_buffer_size;
  }
  return -1;
}

static int32_t apx_client_socket_connection_transmit_current_bytes_avaiable(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    return (int32_t)(self->default_buffer_size - adt_bytearray_length(&self->send_buffer));
  }
  return -1;
}

static void apx_client_socket_connection_transmit_begin(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    MUTEX_LOCK(self->lock);
    assert(adt_bytearray_length(&self->send_buffer) == 0u);
  }
}

static void apx_client_socket_connection_transmit_end(apx_client_socket_connection_t *self)
{
  if (self != NULL)
  {
    send_packet(self);
    MUTEX_UNLOCK(self->lock);
  }
}

static apx_error_t apx_client_socket_connection_transmit_data_message(apx_client_socket_connection_t *self,
  uint32_t write_address, bool more_bit, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available)
{
  if (self != NULL)
  {
    apx_size_t const nh_size = apx_connection_base_get_num_header_size(&self->base.base);
    apx_error_t result = apx_connection_buffer_append_data_message_with_header_size(&self->send_buffer,
      self->default_buffer_size, nh_size, write_address, more_bit, msg_data, msg_size, bytes_available);
    if (result == APX_BUFFER_FULL_ERROR)
    {
      send_packet(self);
      result = apx_connection_buffer_append_data_message_with_header_size(&self->send_buffer, self->default_buffer_size,
        nh_size, write_address, more_bit, msg_data, msg_size, bytes_available);
    }
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static apx_error_t apx_client_socket_connection_transmit_direct_message(
  apx_client_socket_connection_t *self, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available)
{
  if (self != NULL)
  {
    apx_size_t const nh_size = apx_connection_base_get_num_header_size(&self->base.base);
    apx_error_t result = apx_connection_buffer_append_direct_message_with_header_size(
      &self->send_buffer, self->default_buffer_size, nh_size, msg_data, msg_size, bytes_available);
    if (result == APX_BUFFER_FULL_ERROR)
    {
      send_packet(self);
      result = apx_connection_buffer_append_direct_message_with_header_size(
        &self->send_buffer, self->default_buffer_size, nh_size, msg_data, msg_size, bytes_available);
    }
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

static void send_packet(apx_client_socket_connection_t *self)
{
  apx_size_t const data_size = adt_bytearray_length(&self->send_buffer);
  if ((self->socket_object != NULL) && (data_size > 0u))
  {
    uint8_t const *data = adt_bytearray_const_data(&self->send_buffer);
    msocket_error_t const result = SOCKET_SEND(self->socket_object, data, data_size);
    if (result != MSOCKET_NO_ERROR)
    {
      fprintf(stderr, "[SOCKET-CLIENT-CONNECTION] socket send failed with %d\n", (int)result);
    }
    adt_bytearray_clear(&self->send_buffer);
  }
}
