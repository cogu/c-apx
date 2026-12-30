/*****************************************************************************
 * \file      event_listener.h
 * \author    Conny Gustafsson
 * \date      2020-01-03
 * \brief     Event listener API
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_EVENT_LISTENER_H
#define APX_EVENT_LISTENER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

// forward declarations
struct apx_server_connection_tag;
struct apx_client_connection_tag;
struct apx_port_connection_table_tag;
struct apx_port_connector_change_table_tag;
struct rmf_file_info_tag;
struct apx_file_info_tag;
struct apx_file_tag;
struct apx_connection_base_tag;
struct apx_node_instance_tag;
struct apx_port_instance_tag;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

// Client/Server typedefs
typedef void(apx_client_connection_event_func_t)(void *arg, struct apx_client_connection_tag *connection);
typedef void(apx_client_error_event_func_t)(
  void *arg, struct apx_client_connection_tag *connection, apx_error_t error_code, char const *name);
typedef void(apx_client_reconnecting_event_func_t)(void *arg, uint32_t attempt, uint32_t delay_ms);
typedef void(apx_port_count_change_func_t)(
  void *arg, struct apx_port_instance_tag *port_instance, apx_port_count_t count);
typedef void(apx_server_connection_event_func_t)(void *arg, struct apx_server_connection_tag *connection);
typedef void(apx_server_log_write_event_func_t)(void *arg, apx_log_level_t level, const char *label, const char *msg);
typedef void(apx_ports_connected_event_func_t)(void *arg, struct apx_node_instance_tag *node_instance,
  struct apx_port_connector_change_table_tag const *connector_changes);
typedef void(apx_ports_disconnected_event_func_t)(void *arg, struct apx_node_instance_tag *node_instance,
  struct apx_port_connector_change_table_tag const *connector_changes);
typedef void(apx_port_provider_change_event_func_t)(void *arg, uint32_t old_conn_id,
  struct apx_port_instance_tag *old_provider, uint32_t new_conn_id, struct apx_port_instance_tag *new_provider,
  apx_provider_change_reason_t reason);

// Connection typedefs
typedef enum apx_definition_failure_stage_tag
{
  APX_DEFINITION_STAGE_ADMISSION = 1,
  APX_DEFINITION_STAGE_TRANSFER,
  APX_DEFINITION_STAGE_DECOMPRESSION,
  APX_DEFINITION_STAGE_DIGEST,
  APX_DEFINITION_STAGE_SIGNATURE,
  APX_DEFINITION_STAGE_PARSING,
  APX_DEFINITION_STAGE_COMPILATION,
  APX_DEFINITION_STAGE_ALLOCATION
} apx_definition_failure_stage_t;

typedef void(apx_definition_rejected_event_func_t)(void *arg, struct apx_connection_base_tag *connection,
  struct rmf_file_info_tag const *file_info, apx_definition_failure_stage_t stage, apx_error_t error_code,
  apx_error_t response_code);
typedef void(apx_definition_validated_event_func_t)(
  void *arg, struct apx_connection_base_tag *connection, struct apx_node_instance_tag *node);

typedef void(apx_protocol_header_accepted_func_t)(void *arg, struct apx_connection_base_tag *connection);
typedef void(apx_port_data_write_func_t)(
  void *arg, struct apx_port_instance_tag *port_instance, uint8_t const *data, apx_size_t size);
typedef void(apx_file_event_func_t)(
  void *arg, struct apx_connection_base_tag *connection, const struct rmf_file_info_tag *file_info);
typedef void(apx_file_write_event_func_t)(void *arg, struct apx_connection_base_tag *connection,
  struct apx_file_tag *file, uint32_t offset, uint8_t const *data, apx_size_t size);

typedef struct apx_client_event_listener_tag
{
  void *arg;
  apx_client_connection_event_func_t *connected;
  apx_client_connection_event_func_t *disconnected;
  apx_port_data_write_func_t *require_port_write;
  apx_client_error_event_func_t *error_notify;
  apx_client_reconnecting_event_func_t *reconnecting;
  apx_port_count_change_func_t *provide_port_count_change;
  apx_port_count_change_func_t *require_port_count_change;
} apx_client_event_listener_t;

typedef struct apx_server_event_listener_tag
{
  void *arg;
  apx_server_connection_event_func_t *new_connection;
  apx_server_connection_event_func_t *connection_closed;
  apx_server_log_write_event_func_t *server_write_log;
  apx_ports_connected_event_func_t *require_ports_connected;
  apx_ports_connected_event_func_t *provide_ports_connected;
  apx_ports_disconnected_event_func_t *require_ports_disconnected;
  apx_ports_disconnected_event_func_t *provide_ports_disconnected;
  apx_port_provider_change_event_func_t *provider_changed;
} apx_server_event_listener_t;

typedef struct apx_server_connection_event_listener_tag
{
  void *arg;
  apx_protocol_header_accepted_func_t *protocol_header_accepted;
  apx_file_event_func_t *file_published;
  apx_file_event_func_t *file_revoked;
  apx_file_event_func_t *file_opened;
  apx_file_event_func_t *file_closed;
  apx_file_write_event_func_t *file_written;
  apx_definition_rejected_event_func_t *definition_rejected;
  apx_definition_validated_event_func_t *definition_validated;
} apx_server_connection_event_listener_t;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
char const *apx_definition_failure_stage_str(apx_definition_failure_stage_t stage);
apx_client_event_listener_t *apx_client_event_listener_clone(apx_client_event_listener_t *other);
void apx_client_event_listener_delete(apx_client_event_listener_t *self);
void apx_client_event_listener_vdelete(void *arg);

apx_server_event_listener_t *apx_server_event_listener_clone(apx_server_event_listener_t *other);
void apx_server_event_listener_delete(apx_server_event_listener_t *self);
void apx_server_event_listener_vdelete(void *arg);

apx_server_connection_event_listener_t *apx_connection_event_listener_clone(
  apx_server_connection_event_listener_t *other);
void apx_connection_event_listener_delete(apx_server_connection_event_listener_t *self);
void apx_connection_event_listener_vdelete(void *arg);

#ifdef __cplusplus
}
#endif

#endif // APX_EVENT_LISTENER_H
