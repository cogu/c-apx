/*****************************************************************************
 * \file      client.h
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX client class
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_CLIENT_H
#define APX_CLIENT_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/client_connection.h"
#include "apx/error.h"
#include "apx/event_listener.h"
#include "apx/node_instance.h"
#include "apx/parser.h"
#include "apx/port_instance.h"
#include "apx/static_node.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations

struct adt_ary_tag;
struct adt_list_tag;
struct adt_hash_tag;
struct apx_client_reconnect_state_tag;
struct apx_file_manager_tag;
struct apx_node_manager_tag;
struct apx_vm_tag;
struct msocket_tls_config_tag;

#define APX_CLIENT_DEFAULT_TCP_PORT 5000u
#define APX_CLIENT_DEFAULT_TLS_PORT 5020u
#define APX_CLIENT_DEFAULT_VSOCK_PORT 5000u

#define APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS 500u
#define APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS 10000u
#define APX_CLIENT_RECONNECT_DEFAULT_CONNECT_TIMEOUT_MS 5000u

typedef struct apx_client_tls_config_tag
{
  char const *ca_cert_path;
  char const *client_cert_path;
  char const *client_key_path;
  uint32_t handshake_timeout_ms;
} apx_client_tls_config_t;

typedef struct apx_client_reconnect_config_tag
{
  bool enabled;
  bool retry_initial_connect;
  uint32_t initial_delay_ms;
  uint32_t max_delay_ms;
  uint32_t max_attempts;
  uint32_t connect_timeout_ms;
  bool jitter;
} apx_client_reconnect_config_t;

#ifndef APX_EMBEDDED
# ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#   define WIN32_LEAN_AND_MEAN
#  endif
#  include <Windows.h>
# else
#  include <pthread.h>
# endif
# include "osmacro.h"
#endif

#ifdef UNIT_TEST
struct testsocket_tag;
#endif

typedef struct apx_client_tag
{
  apx_client_connection_t *connection; // message connection
  struct adt_list_tag *event_listeners; // weak references to apx_client_event_listener_t
  struct apx_node_manager_tag *node_manager; // strong reference
  struct apx_vm_tag *vm; // strong refence
  struct apx_client_reconnect_state_tag *reconnect; // strong reference (reconnect & wait state)
  MUTEX_T lock;
  MUTEX_T event_listener_lock;
  bool is_connected;
  rmf_version_id_t rmf_version_id;
} apx_client_t;

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_client_create(apx_client_t *self);
void apx_client_destroy(apx_client_t *self);
apx_client_t *apx_client_new(void);
void apx_client_delete(apx_client_t *self);
void apx_client_vdelete(void *arg);
void apx_client_set_rmf_proto_id(apx_client_t *self, rmf_version_id_t version_id);
rmf_version_id_t apx_client_get_rmf_proto_id(apx_client_t const *self);
/**
 * Selects definition compression for subsequently built nodes; existing nodes are unchanged.
 * Level is 0-9 or APX_COMPRESSION_DEFAULT_LEVEL (-1). Level 0 still uses zlib framing.
 * Compression is disabled by default and requires RMFP 1.1 when enabled.
 * Returns APX_INVALID_ARGUMENT_ERROR for an invalid level and APX_UNSUPPORTED_ERROR for RMFP 1.0.
 */
apx_error_t apx_client_set_definition_compression(apx_client_t *self, bool enabled, int level);

void apx_client_reconnect_config_init(apx_client_reconnect_config_t *config);
apx_error_t apx_client_set_reconnect_config(apx_client_t *self, apx_client_reconnect_config_t const *config);
apx_error_t apx_client_get_reconnect_config(apx_client_t const *self, apx_client_reconnect_config_t *config);
bool apx_client_is_connected(apx_client_t const *self);
bool apx_client_wait_connected(apx_client_t *self, uint32_t timeout_ms);

#ifdef UNIT_TEST
apx_error_t apx_client_connect_testsocket(apx_client_t *self, struct testsocket_tag *socket_object);
#else
apx_error_t apx_client_connect(apx_client_t *self, char const *endpoint);
apx_error_t apx_client_connect_tls_endpoint(
  apx_client_t *self, char const *endpoint, apx_client_tls_config_t const *tls_config);
apx_error_t apx_client_connect_tcp(apx_client_t *self, const char *address, uint16_t port);
apx_error_t apx_client_connect_tls(
  apx_client_t *self, const char *address, uint16_t port, const struct msocket_tls_config_tag *tls_config);
# ifndef _WIN32
apx_error_t apx_client_connect_unix(apx_client_t *self, const char *socket_path);
apx_error_t apx_client_connect_vsock(apx_client_t *self, uint32_t cid, uint32_t port);
# endif
#endif
void apx_client_disconnect(apx_client_t *self);

void *apx_client_register_event_listener(apx_client_t *self, struct apx_client_event_listener_tag *listener);
void apx_client_unregister_event_listener(apx_client_t *self, void *handle);

int32_t apx_client_get_num_attached_nodes(apx_client_t *self);
int32_t apx_client_get_num_event_listeners(apx_client_t *self);
void apx_client_attach_connection(apx_client_t *self, apx_client_connection_t *connection);
apx_client_connection_t *apx_client_get_connection(apx_client_t *self);

apx_error_t apx_client_build_node(apx_client_t *self, const char *definition_text);
apx_error_t apx_client_build_node_from_file(apx_client_t *self, char const *apx_file_path);
apx_error_t apx_client_attach_static_node(apx_client_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node);
int32_t apx_client_get_error_line(apx_client_t *self);
int32_t apx_client_get_error_column(apx_client_t const *self);
adt_str_t *apx_client_format_parse_error(apx_client_t const *self, char const *file_name);
int32_t apx_client_num_warnings(apx_client_t const *self);
apx_parser_warning_t const *apx_client_get_warning(apx_client_t const *self, int32_t index);
apx_error_t apx_client_get_last_error(apx_client_t const *self);
const char *apx_client_get_last_error_node(apx_client_t const *self);
apx_node_instance_t *apx_client_get_last_attached_node(apx_client_t *self);
struct apx_file_manager_tag *apx_client_get_file_manager(apx_client_t *self);
struct apx_node_manager_tag *apx_client_get_node_manager(apx_client_t *self);

/*** Port Handle API ***/
apx_port_instance_t *apx_client_get_port_instance_by_name(
  apx_client_t *self, const char *node_name, const char *port_name);
apx_port_instance_t *apx_client_get_provide_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id);
apx_port_instance_t *apx_client_get_require_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id);
apx_port_count_t apx_client_get_port_connection_count(
  apx_client_t const *self, apx_port_instance_t const *port_instance);

/*** Port Data Write API ***/
apx_error_t apx_client_write_port_data(apx_client_t *self, apx_port_instance_t *port_instance, const dtl_dv_t *value);
apx_error_t apx_client_write_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool value);
apx_error_t apx_client_write_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t value);
apx_error_t apx_client_write_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t value);
apx_error_t apx_client_write_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t value);
apx_error_t apx_client_write_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t value);
apx_error_t apx_client_write_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t value);
apx_error_t apx_client_write_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t value);
apx_error_t apx_client_write_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t value);
apx_error_t apx_client_write_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t value);
apx_error_t apx_client_write_port_data_cstr(apx_client_t *self, apx_port_instance_t *port_instance, char const *str);
apx_error_t apx_client_write_port_data_bytes(
  apx_client_t *self, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);

/*** Port Data Read API ***/
apx_error_t apx_client_read_port_data(apx_client_t *self, apx_port_instance_t *port_instance, dtl_dv_t **dv);
apx_error_t apx_client_read_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool *value);
apx_error_t apx_client_read_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t *value);
apx_error_t apx_client_read_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *value);
apx_error_t apx_client_read_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t *value);
apx_error_t apx_client_read_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t *value);
apx_error_t apx_client_read_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t *value);
apx_error_t apx_client_read_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t *value);
apx_error_t apx_client_read_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t *value);
apx_error_t apx_client_read_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t *value);
apx_error_t apx_client_read_port_data_cstr(
  apx_client_t *self, apx_port_instance_t *port_instance, char *dest, apx_size_t dest_size);
apx_error_t apx_client_read_port_data_bytes(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *dest,
  apx_size_t dest_capacity, apx_size_t *out_size);

#ifdef UNIT_TEST
void apx_client_run(apx_client_t *self);
#endif

#ifdef __cplusplus
}
#endif

#endif // APX_CLIENT_H
