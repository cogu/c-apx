/*****************************************************************************
 * \file      client_connection.h
 * \author    Conny Gustafsson
 * \date      2018-12-31
 * \brief     Abstract base class for client connections.
 *
 * Copyright (c) 2018-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_CLIENT_CONNECTION_BASE_H
#define APX_CLIENT_CONNECTION_BASE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_str.h"
#include "apx/connection_base.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
struct apx_client_tag;
struct apx_node_instance_tag;
struct apx_file_tag;

typedef apx_error_t(apx_client_file_published_func_t)(void *arg, struct apx_file_tag *file);
typedef void(apx_client_greeting_accepted_func_t)(void *arg, struct apx_client_connection_tag *connection);
typedef void(apx_client_disconnected_func_t)(void *arg, struct apx_client_connection_tag *connection);

typedef struct apx_client_connection_tag
{
  apx_connection_base_t base;
  struct apx_client_tag *client;
  bool is_greeting_accepted;
  apx_error_t last_error;
  adt_str_t last_error_node;
  apx_client_file_published_func_t *file_published_func;
  void *file_published_arg;
  apx_client_greeting_accepted_func_t *greeting_accepted_func;
  void *greeting_accepted_arg;
  apx_client_disconnected_func_t *disconnected_func;
  void *disconnected_arg;
} apx_client_connection_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_client_connection_create(apx_client_connection_t *self,
  apx_connection_base_vtable_t *base_connection_vtable, apx_connection_interface_t *connection_interface);
void apx_client_connection_destroy(apx_client_connection_t *self);
// This class has no delete functions as it is an abstract base class
void apx_client_connection_greeting_header_accepted_notification(apx_client_connection_t *self);
void apx_client_connection_connected_notification(apx_client_connection_t *self);
void apx_client_connection_disconnected_notification(apx_client_connection_t *self);
void apx_client_connection_set_file_published_notification(
  apx_client_connection_t *self, apx_client_file_published_func_t *func, void *arg);
void apx_client_connection_set_greeting_accepted_notification(
  apx_client_connection_t *self, apx_client_greeting_accepted_func_t *func, void *arg);
void apx_client_connection_set_disconnected_notification(
  apx_client_connection_t *self, apx_client_disconnected_func_t *func, void *arg);
void apx_client_connection_attach_node_manager(apx_client_connection_t *self, apx_node_manager_t *node_manager);
apx_node_manager_t *apx_client_connection_get_node_manager(apx_client_connection_t *self);
void apx_client_connection_require_port_data_written(
  apx_client_connection_t *self, apx_node_instance_t *node_instance, apx_size_t offset, apx_size_t size);
void apx_client_connection_set_client(apx_client_connection_t *self, struct apx_client_tag *client);
void apx_client_connection_set_connection_type(apx_client_connection_t *self, apx_connection_type_t connection_type);
apx_connection_type_t apx_client_connection_get_connection_type(apx_client_connection_t const *self);
int apx_client_connection_on_data_received(apx_client_connection_t *self, uint8_t const *data, apx_size_t data_size,
  apx_size_t *parse_len, apx_size_t *msg_size_hint);
apx_error_t apx_client_connection_attach_node_instance(
  apx_client_connection_t *self, apx_node_instance_t *node_instance);
void apx_client_connection_set_rmf_proto_id(apx_client_connection_t *self, rmf_version_id_t version_id);
rmf_version_id_t apx_client_connection_get_rmf_proto_id(apx_client_connection_t *self);

// ClientConnection API
apx_file_manager_t *apx_client_connection_get_file_manager(apx_client_connection_t *self);
void apx_client_connection_start(apx_client_connection_t *self);
void apx_client_connection_close(apx_client_connection_t *self);
uint32_t apx_client_connection_get_total_bytes_received(apx_client_connection_t *self);
uint32_t apx_client_connection_get_total_bytes_sent(apx_client_connection_t *self);
apx_error_t apx_client_connection_get_last_error(apx_client_connection_t const *self);
const char *apx_client_connection_get_last_error_node(apx_client_connection_t const *self);
void apx_client_connection_vrequire_port_write_notification(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);
void apx_client_connection_vport_count_change_notification(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count);

// ConnectionInterface API
apx_error_t apx_client_connection_vremote_file_published_notification(void *arg, apx_file_t *file);
apx_error_t apx_client_connection_vremote_file_write_notification(
  void *arg, apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size);
apx_error_t apx_client_connection_vnack_notification(void *arg, apx_error_t error_code, char const *name);


// Unit Test API
#ifdef UNIT_TEST
void apx_client_connection_run(apx_client_connection_t *self);
#endif

#ifdef __cplusplus
}
#endif

#endif // APX_CLIENT_CONNECTION_BASE_H
