/*****************************************************************************
 * \file      server.h
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX server class
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_SERVER_H
#define APX_SERVER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#ifdef _WIN32
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <Windows.h>
#else
# include <pthread.h>
#endif
#include "adt_ary.h"
#include "adt_str.h"
#include "apx/connection_manager.h"
#include "apx/event_listener.h"
#include "apx/event_loop.h"
#include "apx/node_cache.h"
#include "apx/node_instance.h"
#include "apx/port_connector_change_table.h"
#include "apx/port_signature_map.h"
#include "apx/remotefile.h"
#include "apx/server_extension.h"
#include "osmacro.h"
#include "soa.h"
#include <stdarg.h>
#include <stdint.h>


//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


typedef struct apx_server_tag
{
  adt_list_t server_event_listeners;          // Strong references to apx_server_event_listener_t
  apx_port_signature_map_t
    port_signature_map;  // This is the global map that is used to build all port connectors.
                        // Any access to this structure must be protected by acquiring the globalLock.
  apx_connection_manager_t connection_manager; // server connections
  adt_list_t extension_manager; // List of registered server extensions (apx_server_extension_t)
  adt_ary_t modified_nodes; // Weak references to apx_node_instance_t. Used to keep track of which nodes have modified
                            // port connectors.
  THREAD_T event_thread; // Local worker thread (for playing server-global events such as log events)
  bool is_event_thread_valid; // True if event_thread is a valid variable
  soa_t allocator; // small object allocator
  apx_event_loop_t event_loop; // Event loop used by event_thread
  MUTEX_T event_loop_lock; // For protecting the event loop
  MUTEX_T global_lock; // 1. Protects the port_signature_map and connection_manager
                       // 2. Synchronize data routing
                       // 3. Controlling access to the global port_signature_map.
  MUTEX_T event_listener_lock;
  MUTEX_T time_lock;
  MUTEX_T definition_memory_lock;
  uint64_t definition_transfer_memory;
  uint64_t start_unix_ns;
  uint64_t start_monotonic_ns;
  int32_t num_log_listeners;
  uint32_t max_concurrent_connections;
  bool require_signed_nodes; // If true, server rejects unsigned APX nodes
  adt_ary_t trusted_public_keys; // Array of adt_str_t* (PEM strings or raw public keys)
  apx_node_cache_t node_cache;
#ifdef _WIN32
  unsigned int thread_id;
#endif
} apx_server_t;

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
void apx_server_create(apx_server_t *self);
void apx_server_destroy(apx_server_t *self);
apx_server_t *apx_server_new(void);
void apx_server_delete(apx_server_t *self);
apx_error_t apx_server_start(apx_server_t *self);
void apx_server_stop(apx_server_t *self);
// Returns APX_INVALID_STATE_ERROR before successful startup or after shutdown.
apx_error_t apx_server_get_time_info(apx_server_t *self, uint64_t *start_unix_ns, uint64_t *uptime_ns);
void apx_server_flush_events(apx_server_t *self);
void *apx_server_register_event_listener(apx_server_t *self, apx_server_event_listener_t *event_listener);
void apx_server_unregister_event_listener(apx_server_t *self, void *handle);

void apx_server_accept_connection(apx_server_t *self, apx_server_connection_t *server_connection);
apx_error_t apx_server_detach_connection(apx_server_t *self, apx_server_connection_t *server_connection);
apx_error_t apx_server_add_extension(
  apx_server_t *self, const char *name, apx_server_extension_handler_t *handler, dtl_dv_t *config);
#if defined(__GNUC__) || defined(__clang__)
void apx_server_log(apx_server_t *self, apx_log_level_t level, const char *format, ...)
  __attribute__((format(printf, 3, 4)));
void apx_server_log_write(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, ...)
  __attribute__((format(printf, 4, 5)));
#else
void apx_server_log(apx_server_t *self, apx_log_level_t level, const char *format, ...);
void apx_server_log_write(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, ...);
#endif
void apx_server_log_vwrite(
  apx_server_t *self, apx_log_level_t level, const char *label, const char *format, va_list ap);
apx_error_t apx_server_append_event(apx_server_t *self, apx_event_t *event);
void apx_server_take_global_lock(apx_server_t *self);
void apx_server_release_global_lock(apx_server_t *self);
apx_error_t apx_server_connect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance);
apx_error_t apx_server_connect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance);
apx_error_t apx_server_disconnect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance);
apx_error_t apx_server_disconnect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance);
apx_error_t apx_server_process_require_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *require_node_instance, apx_port_connector_change_table_t *connector_changes);
apx_error_t apx_server_process_provide_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *provide_node_instance, apx_port_connector_change_table_t *connector_changes);
void apx_server_trigger_require_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);
void apx_server_trigger_provide_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);
void apx_server_trigger_require_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);
void apx_server_trigger_provide_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);
void apx_server_trigger_provider_changed_event(apx_server_t *self, uint32_t old_conn_id,
  struct apx_port_instance_tag *old_provider, uint32_t new_conn_id, struct apx_port_instance_tag *new_provider,
  apx_provider_change_reason_t reason);
void apx_server_take_provider_changes(apx_server_t *self, adt_ary_t *out_changes);
void apx_server_process_provider_changes(apx_server_t *self, adt_ary_t *provider_changes);
void apx_server_set_multiple_provider_policy(apx_server_t *self, apx_multiple_provider_policy_t policy);
apx_multiple_provider_policy_t apx_server_get_multiple_provider_policy(apx_server_t const *self);
void apx_server_set_max_concurrent_connections(apx_server_t *self, uint32_t max_connections);
uint32_t apx_server_get_max_concurrent_connections(apx_server_t const *self);
void apx_server_set_handshake_timeout_ms(apx_server_t *self, uint32_t timeout_ms);
uint32_t apx_server_get_handshake_timeout_ms(apx_server_t const *self);
apx_error_t apx_server_reserve_definition_memory(apx_server_t *self, uint64_t size);
void apx_server_release_definition_memory(apx_server_t *self, uint64_t size);
apx_error_t apx_server_insert_modified_node_instance(apx_server_t *self, apx_node_instance_t *node_instance);
adt_ary_t *apx_server_get_modified_node_instance(const apx_server_t *self);
void apx_server_clear_port_connector_changes(apx_server_t *self);
void apx_server_vdestroy_event(void *arg, apx_event_t *event);

// Cryptographic signing & verification
void apx_server_set_require_signed_nodes(apx_server_t *self, bool require_signed);
bool apx_server_get_require_signed_nodes(apx_server_t const *self);
apx_error_t apx_server_add_trusted_public_key(apx_server_t *self, const uint8_t *key_data, size_t key_len);
apx_error_t apx_server_add_trusted_public_key_file(apx_server_t *self, const char *filepath);
int32_t apx_server_get_num_trusted_public_keys(apx_server_t const *self);
apx_error_t apx_server_verify_node_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t *data, size_t data_len);
apx_error_t apx_server_verify_node_digest_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t hash[RMF_SHA256_SIZE]);

// Node definition cache
apx_error_t apx_server_configure_cache(apx_server_t *self, apx_node_cache_config_t const *cfg, char const *cache_path,
  char *warning_buf, size_t warning_buf_size);
apx_node_cache_t *apx_server_get_node_cache(apx_server_t *self);


#ifdef UNIT_TEST
void apx_server_run(apx_server_t *self);
apx_server_connection_t *apx_server_get_last_connection(apx_server_t const *self);
apx_port_signature_map_t *apx_server_get_port_signature_map(apx_server_t const *self);
#endif


#endif // APX_SERVER_H
