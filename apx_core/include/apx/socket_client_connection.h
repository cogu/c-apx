/*****************************************************************************
 * \file      socket_client_connection.h
 * \author    Conny Gustafsson
 * \date      2018-12-31
 * \brief     Client socket connection class
 *
 * Copyright (c) 2018-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_CLIENT_SOCKET_CONNECTION_H
#define APX_CLIENT_SOCKET_CONNECTION_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_bytearray.h"
#include "apx/client_connection.h"
#include "msocket.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#ifdef UNIT_TEST
# define SOCKET_TYPE struct testsocket_tag
#else
# define SOCKET_TYPE struct msocket_tag
#endif
SOCKET_TYPE; // this is a forward declaration of the declared type just above

typedef struct apx_client_socket_connection_tag
{
  apx_client_connection_t base;
  adt_bytearray_t send_buffer;
  apx_size_t default_buffer_size;
  uint32_t connect_timeout_ms;
  SOCKET_TYPE *socket_object;
  MUTEX_T lock;
} apx_client_socket_connection_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_client_socket_connection_create(
  apx_client_socket_connection_t *self, SOCKET_TYPE *socket_object, apx_connection_type_t connection_type);
void apx_client_socket_connection_destroy(apx_client_socket_connection_t *self);
void apx_client_socket_connection_vdestroy(void *arg);
apx_client_socket_connection_t *apx_client_socket_connection_new(
  SOCKET_TYPE *socket_object, apx_connection_type_t connection_type);
apx_connection_type_t apx_client_socket_connection_get_connection_type(apx_client_socket_connection_t const *self);

struct msocket_tls_config_tag;

#ifndef UNIT_TEST
void apx_client_socket_connection_set_connect_timeout_ms(apx_client_socket_connection_t *self, uint32_t timeout_ms);
void apx_client_socket_connection_set_connect_timeout_ms(apx_client_socket_connection_t *self, uint32_t timeout_ms);
apx_error_t apx_client_socket_connection_connect_tcp(
  apx_client_socket_connection_t *self, const char *address, uint16_t port);
apx_error_t apx_client_socket_connection_connect_tls(apx_client_socket_connection_t *self, const char *address,
  uint16_t port, const struct msocket_tls_config_tag *tls_config);
# ifndef _WIN32
apx_error_t apx_client_socket_connection_connect_unix(apx_client_socket_connection_t *self, const char *socket_path);
apx_error_t apx_client_socket_connection_connect_vsock(
  apx_client_socket_connection_t *self, uint32_t cid, uint32_t port);
# endif
#endif

void apx_client_socket_connection_set_file_published_notification(
  apx_client_socket_connection_t *self, apx_client_file_published_func_t *func, void *arg);
void apx_client_socket_connection_set_greeting_accepted_notification(
  apx_client_socket_connection_t *self, apx_client_greeting_accepted_func_t *func, void *arg);
void apx_client_socket_connection_set_disconnected_notification(
  apx_client_socket_connection_t *self, apx_client_disconnected_func_t *func, void *arg);

// ConnectionInterface API
int32_t apx_client_socket_connection_vtransmit_max_bytes_avaiable(void *arg);
int32_t apx_client_socket_connection_vtransmit_current_bytes_avaiable(void *arg);
void apx_client_socket_connection_vtransmit_begin(void *arg);
void apx_client_socket_connection_vtransmit_end(void *arg);
apx_error_t apx_client_socket_connection_vtransmit_data_message(void *arg, uint32_t write_address, bool more_bit,
  uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
apx_error_t apx_client_socket_connection_vtransmit_direct_message(
  void *arg, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
#ifdef UNIT_TEST
void apx_client_socket_connection_attach_node_manager(
  apx_client_socket_connection_t *self, apx_node_manager_t *node_manager);
apx_error_t apx_client_socket_connection_build_node(apx_client_socket_connection_t *self, char const *definition_text);
void apx_client_socket_connection_run(apx_client_socket_connection_t *self);
#endif

#undef SOCKET_TYPE
#endif // APX_CLIENT_SOCKET_CONNECTION_H
