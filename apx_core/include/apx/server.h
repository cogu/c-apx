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


/**
 * Central APX server daemon managing client connections, port routing, security policies, and extensions.
 */
typedef struct apx_server_tag
{
  adt_list_t server_event_listeners; /**< Owned list of registered apx_server_event_listener_t entries. */
  /** Global port-signature routing table matching provide and require ports (guarded by global_lock). */
  apx_port_signature_map_t port_signature_map;
  apx_connection_manager_t connection_manager; /**< Active client connections managed by the server. */
  adt_list_t extension_manager;                /**< Registered server extensions (apx_server_extension_t). */
  adt_ary_t modified_nodes;                    /**< Borrowed list of nodes with pending port connector changes. */
  THREAD_T event_thread;                       /**< Worker thread dispatching server-global events and logs. */
  bool is_event_thread_valid;                  /**< True while event_thread is running and joinable. */
  soa_t allocator;                             /**< Small-object allocator for server events. */
  apx_event_loop_t event_loop;                 /**< Event queue drained by event_thread. */
  MUTEX_T event_loop_lock;                     /**< Mutex protecting event_loop. */
  MUTEX_T global_lock; /**< Global routing lock protecting port_signature_map and connections. */
  MUTEX_T event_listener_lock; /**< Mutex protecting server_event_listeners. */
  MUTEX_T time_lock; /**< Mutex protecting start_unix_ns and start_monotonic_ns. */
  MUTEX_T definition_memory_lock; /**< Mutex protecting definition_transfer_memory accounting. */
  uint64_t definition_transfer_memory; /**< Total bytes currently reserved for in-flight definition transfers. */
  uint64_t start_unix_ns; /**< Server start wall-clock timestamp in UNIX nanoseconds. */
  uint64_t start_monotonic_ns; /**< Server start monotonic clock timestamp in nanoseconds. */
  int32_t num_log_listeners; /**< Cached count of event listeners handling server_write_log. */
  uint32_t max_concurrent_connections; /**< Maximum simultaneous client connections allowed (0 = unlimited). */
  bool require_signed_nodes; /**< When true, unsigned APX node definitions are rejected. */
  adt_ary_t trusted_public_keys; /**< Trusted ECDSA P-256 public keys for signature verification. */
  apx_node_cache_t node_cache; /**< Level 1 (RAM) and optional Level 2 (.apxc) node definition cache. */
#ifdef _WIN32
  unsigned int thread_id; /**< Win32 worker thread identifier. */
#endif
} apx_server_t;

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_server_t instance.
 *
 * \param self Pointer to an uninitialized apx_server_t struct.
 */
void apx_server_create(apx_server_t *self);

/**
 * Stops the server if running and releases all owned resources.
 *
 * \param self Server instance to destroy (no-op if NULL).
 */
void apx_server_destroy(apx_server_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_server_t instance.
 *
 * \return Newly allocated server pointer, or NULL on allocation failure.
 */
apx_server_t *apx_server_new(void);

/**
 * Destroys and frees a heap-allocated apx_server_t instance.
 *
 * \param self Server instance to delete (no-op if NULL).
 */
void apx_server_delete(apx_server_t *self);

/**
 * Starts the server event thread, records start timestamps, and initializes registered extensions.
 *
 * \param self Server instance.
 * \return APX_NO_ERROR on success, or an error code if worker or extension startup fails.
 */
apx_error_t apx_server_start(apx_server_t *self);

/**
 * Gracefully stops accepting new connections, closes active clients, shuts down extensions, and joins workers.
 *
 * \param self Server instance (no-op if NULL).
 */
void apx_server_stop(apx_server_t *self);

/**
 * Retrieves the server's start wall-clock timestamp and elapsed monotonic uptime in nanoseconds.
 *
 * \param self Server instance.
 * \param start_unix_ns Optional output for server start time in UNIX nanoseconds.
 * \param uptime_ns Optional output for server uptime in nanoseconds.
 * \return APX_NO_ERROR on success, or APX_INVALID_STATE_ERROR before startup or after shutdown.
 * \note Thread-safe.
 */
apx_error_t apx_server_get_time_info(apx_server_t *self, uint64_t *start_unix_ns, uint64_t *uptime_ns);

/**
 * Blocks until all currently queued server events have been dispatched by the event thread.
 *
 * \param self Server instance.
 */
void apx_server_flush_events(apx_server_t *self);

/**
 * Registers a server lifecycle, routing, and logging event listener.
 *
 * The listener struct is cloned internally; callbacks are invoked without holding internal locks.
 *
 * \param self Server instance.
 * \param event_listener Populated server event listener callback table.
 * \return Opaque handle to pass to apx_server_unregister_event_listener(), or NULL on error.
 */
void *apx_server_register_event_listener(apx_server_t *self, apx_server_event_listener_t *event_listener);

/**
 * Unregisters a previously registered server event listener.
 *
 * \param self Server instance.
 * \param handle Handle returned by apx_server_register_event_listener().
 */
void apx_server_unregister_event_listener(apx_server_t *self, void *handle);

/**
 * Accepts an incoming client connection into the server and starts its I/O processing.
 *
 * Called by transport extensions (such as socket_server_extension or tls_server_extension).
 * Transfers ownership of server_connection to the server's connection manager.
 *
 * \param self Server instance.
 * \param server_connection Newly created client connection to manage.
 */
void apx_server_accept_connection(apx_server_t *self, apx_server_connection_t *server_connection);

/**
 * Detaches a disconnecting client connection, tears down its port routes, and schedules cleanup.
 *
 * \param self Server instance.
 * \param server_connection Connection to detach.
 * \return APX_NO_ERROR on success, or an error code if invalid.
 */
apx_error_t apx_server_detach_connection(apx_server_t *self, apx_server_connection_t *server_connection);

/**
 * Registers a server extension to be initialized during apx_server_start().
 *
 * \param self Server instance.
 * \param name Unique human-readable extension name.
 * \param handler Lifecycle callbacks (init, stop_accepting, shutdown).
 * \param config Optional dynamic configuration value (reference-counted; may be NULL).
 * \return APX_NO_ERROR on success, or an error code on invalid arguments or allocation failure.
 */
apx_error_t apx_server_add_extension(
  apx_server_t *self, const char *name, apx_server_extension_handler_t *handler, dtl_dv_t *config);
#if defined(__GNUC__) || defined(__clang__)
/**
 * Formats and dispatches a server log message using the default server label.
 *
 * \param self Server instance.
 * \param level Log severity level.
 * \param format printf-style format string.
 */
void apx_server_log(apx_server_t *self, apx_log_level_t level, const char *format, ...)
  __attribute__((format(printf, 3, 4)));

/**
 * Formats and dispatches a server log message with an explicit component label.
 *
 * \param self Server instance.
 * \param level Log severity level.
 * \param label Subsystem or extension label string.
 * \param format printf-style format string.
 */
void apx_server_log_write(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, ...)
  __attribute__((format(printf, 4, 5)));
#else
/** Formats and dispatches a server log message using the default server label. */
void apx_server_log(apx_server_t *self, apx_log_level_t level, const char *format, ...);
/** Formats and dispatches a server log message with an explicit component label. */
void apx_server_log_write(apx_server_t *self, apx_log_level_t level, const char *label, const char *format, ...);
#endif

/**
 * va_list variant of apx_server_log_write().
 *
 * \param self Server instance.
 * \param level Log severity level.
 * \param label Subsystem or extension label string.
 * \param format printf-style format string.
 * \param ap Argument list matching format.
 */
void apx_server_log_vwrite(
  apx_server_t *self, apx_log_level_t level, const char *label, const char *format, va_list ap);

/**
 * Enqueues an event onto the server's asynchronous event loop.
 *
 * \param self Server instance.
 * \param event Event payload copied into the event loop.
 * \return APX_NO_ERROR on success, or an error code on failure.
 */
apx_error_t apx_server_append_event(apx_server_t *self, apx_event_t *event);

/**
 * Acquires the server's global routing mutex protecting port_signature_map and active connections.
 *
 * \param self Server instance.
 */
void apx_server_take_global_lock(apx_server_t *self);

/**
 * Releases the server's global routing mutex acquired via apx_server_take_global_lock().
 *
 * \param self Server instance.
 */
void apx_server_release_global_lock(apx_server_t *self);

/**
 * Registers all provide ports of a node instance in the global signature map and connects matching require ports.
 *
 * \param self Server instance.
 * \param node_instance Server-side node instance whose provide ports are being published.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 * \note Caller must hold the server global lock.
 */
apx_error_t apx_server_connect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance);

/**
 * Registers all require ports of a node instance in the global signature map and connects matching provide ports.
 *
 * \param self Server instance.
 * \param node_instance Server-side node instance whose require ports are being subscribed.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 * \note Caller must hold the server global lock.
 */
apx_error_t apx_server_connect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance);

/**
 * Removes all provide ports of a node instance from the global signature map and disconnects dependent require ports.
 *
 * \param self Server instance.
 * \param node_instance Server-side node instance whose provide ports are being torn down.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 * \note Caller must hold the server global lock.
 */
apx_error_t apx_server_disconnect_node_instance_provide_ports(apx_server_t *self, apx_node_instance_t *node_instance);

/**
 * Removes all require ports of a node instance from the global signature map and disconnects from providers.
 *
 * \param self Server instance.
 * \param node_instance Server-side node instance whose require ports are being torn down.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 * \note Caller must hold the server global lock.
 */
apx_error_t apx_server_disconnect_node_instance_require_ports(apx_server_t *self, apx_node_instance_t *node_instance);

/**
 * Applies pending require-port connector changes (routing data, updating .cin counts, and notifying listeners).
 *
 * \param self Server instance.
 * \param require_node_instance Node owning the affected require ports.
 * \param connector_changes Table of added/removed port connectors.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_server_process_require_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *require_node_instance, apx_port_connector_change_table_t *connector_changes);

/**
 * Applies pending provide-port connector changes (updating .cout counts and notifying listeners).
 *
 * \param self Server instance.
 * \param provide_node_instance Node owning the affected provide ports.
 * \param connector_changes Table of added/removed port connectors.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_server_process_provide_port_connector_changes(
  apx_server_t *self, apx_node_instance_t *provide_node_instance, apx_port_connector_change_table_t *connector_changes);

/** Dispatches require_ports_connected callbacks to all registered server event listeners. */
void apx_server_trigger_require_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);

/** Dispatches provide_ports_connected callbacks to all registered server event listeners. */
void apx_server_trigger_provide_ports_connected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);

/** Dispatches require_ports_disconnected callbacks to all registered server event listeners. */
void apx_server_trigger_require_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);

/** Dispatches provide_ports_disconnected callbacks to all registered server event listeners. */
void apx_server_trigger_provide_ports_disconnected_event(
  apx_server_t *self, apx_node_instance_t *node_instance, apx_port_connector_change_table_t const *connector_changes);

/** Dispatches provider_changed callbacks to all registered server event listeners. */
void apx_server_trigger_provider_changed_event(apx_server_t *self, uint32_t old_conn_id,
  struct apx_port_instance_tag *old_provider, uint32_t new_conn_id, struct apx_port_instance_tag *new_provider,
  apx_provider_change_reason_t reason);

/** Drains pending provider-change records recorded under the global lock into out_changes. */
void apx_server_take_provider_changes(apx_server_t *self, adt_ary_t *out_changes);

/** Emits provider_changed events for a batch of drained provider-change records (call outside global lock). */
void apx_server_process_provider_changes(apx_server_t *self, adt_ary_t *provider_changes);

/**
 * Configures how the server resolves multiple providers publishing the same port signature.
 *
 * \param self Server instance.
 * \param policy Conflict resolution policy (e.g. APX_MULTIPLE_PROVIDER_POLICY_FIRST_WINS or LAST_WINS).
 */
void apx_server_set_multiple_provider_policy(apx_server_t *self, apx_multiple_provider_policy_t policy);

/** Returns the server's active multiple-provider conflict resolution policy. */
apx_multiple_provider_policy_t apx_server_get_multiple_provider_policy(apx_server_t const *self);

/**
 * Sets the maximum number of simultaneous client connections accepted by the server.
 *
 * \param self Server instance.
 * \param max_connections Connection cap (0 disables the cap).
 */
void apx_server_set_max_concurrent_connections(apx_server_t *self, uint32_t max_connections);

/** Returns the configured maximum concurrent client connection cap (0 means unlimited). */
uint32_t apx_server_get_max_concurrent_connections(apx_server_t const *self);

/**
 * Sets the timeout (in milliseconds) allowed for a new client to complete the RMFP greeting handshake.
 *
 * \param self Server instance.
 * \param timeout_ms Handshake timeout in milliseconds (0 disables the timeout).
 */
void apx_server_set_handshake_timeout_ms(apx_server_t *self, uint32_t timeout_ms);

/** Returns the configured client RMFP handshake timeout in milliseconds. */
uint32_t apx_server_get_handshake_timeout_ms(apx_server_t const *self);

/**
 * Reserves memory against the server's global in-flight node definition transfer budget.
 *
 * \param self Server instance.
 * \param size Number of bytes to reserve.
 * \return APX_NO_ERROR if within budget, or APX_BUFFER_FULL_ERROR if the global limit would be exceeded.
 * \note Thread-safe.
 */
apx_error_t apx_server_reserve_definition_memory(apx_server_t *self, uint64_t size);

/**
 * Releases previously reserved bytes back to the server's global definition transfer budget.
 *
 * \param self Server instance.
 * \param size Number of bytes to release.
 * \note Thread-safe.
 */
void apx_server_release_definition_memory(apx_server_t *self, uint64_t size);

/** Records a node instance as having pending port connector changes to flush after routing updates. */
apx_error_t apx_server_insert_modified_node_instance(apx_server_t *self, apx_node_instance_t *node_instance);

/** Returns the internal array of node instances marked modified during the current routing pass. */
adt_ary_t *apx_server_get_modified_node_instance(const apx_server_t *self);

/** Clears accumulated port connector changes on all modified node instances. */
void apx_server_clear_port_connector_changes(apx_server_t *self);

/** Internal event destructor callback registered with the server's event loop. */
void apx_server_vdestroy_event(void *arg, apx_event_t *event);

// Cryptographic signing & verification

/**
 * Enables or disables mandatory cryptographic signature verification for published node definitions.
 *
 * \param self Server instance.
 * \param require_signed When true, unsigned nodes are rejected with APX_SIGNATURE_REQUIRED_ERROR.
 */
void apx_server_set_require_signed_nodes(apx_server_t *self, bool require_signed);

/** Returns true if the server requires all published node definitions to carry a valid signature. */
bool apx_server_get_require_signed_nodes(apx_server_t const *self);

/**
 * Adds a trusted PEM-encoded or raw ECDSA P-256 public key to the server's trust store.
 *
 * \param self Server instance.
 * \param key_data Public key bytes.
 * \param key_len Byte length of key_data.
 * \return APX_NO_ERROR on success, or an error code if invalid or out of memory.
 */
apx_error_t apx_server_add_trusted_public_key(apx_server_t *self, const uint8_t *key_data, size_t key_len);

/**
 * Loads a trusted ECDSA P-256 public key PEM file from disk and adds it to the trust store.
 *
 * \param self Server instance.
 * \param filepath Path to the public key PEM file.
 * \return APX_NO_ERROR on success, or an APX error code if unreadable or invalid.
 */
apx_error_t apx_server_add_trusted_public_key_file(apx_server_t *self, const char *filepath);

/** Returns the number of trusted public keys currently registered on the server. */
int32_t apx_server_get_num_trusted_public_keys(apx_server_t const *self);

/**
 * Verifies a node definition signature against all registered trusted public keys.
 *
 * \param self Server instance.
 * \param sig_type Signature algorithm type (e.g. RMF_SIGNATURE_TYPE_ECDSA_P256).
 * \param sig_data Raw signature bytes.
 * \param sig_len Length of sig_data in bytes.
 * \param data Uncompressed logical definition bytes that were signed.
 * \param data_len Length of data in bytes.
 * \return APX_NO_ERROR if verified by any trusted key, or APX_SIGNATURE_VERIFICATION_ERROR on failure.
 */
apx_error_t apx_server_verify_node_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t *data, size_t data_len);

/**
 * Verifies a node signature directly over a precomputed 32-byte SHA-256 digest.
 *
 * \param self Server instance.
 * \param sig_type Signature algorithm type.
 * \param sig_data Raw signature bytes.
 * \param sig_len Length of sig_data in bytes.
 * \param hash 32-byte SHA-256 digest of the logical definition bytes.
 * \return APX_NO_ERROR if verified by any trusted key, or APX_SIGNATURE_VERIFICATION_ERROR on failure.
 */
apx_error_t apx_server_verify_node_digest_signature(apx_server_t const *self, rmf_signature_type_t sig_type,
  const uint8_t *sig_data, size_t sig_len, const uint8_t hash[RMF_SHA256_SIZE]);

// Node definition cache

/**
 * Configures the server's Level 1 (in-memory) and optional Level 2 (persistent .apxc) node definition cache.
 *
 * \param self Server instance.
 * \param cfg Cache limits and enablement settings.
 * \param cache_path Optional filesystem path for Level 2 persistent cache storage (NULL for L1-only).
 * \param warning_buf Optional buffer receiving non-fatal startup warnings (may be NULL).
 * \param warning_buf_size Capacity of warning_buf in bytes.
 * \return APX_NO_ERROR on success, or an APX error code on configuration failure.
 */
apx_error_t apx_server_configure_cache(apx_server_t *self, apx_node_cache_config_t const *cfg, char const *cache_path,
  char *warning_buf, size_t warning_buf_size);

/** Returns a borrowed pointer to the server's node definition cache. */
apx_node_cache_t *apx_server_get_node_cache(apx_server_t *self);


#ifdef UNIT_TEST
/** Pumps the server event loop synchronously in single-threaded unit tests. */
void apx_server_run(apx_server_t *self);
/** Returns the most recently accepted server connection (unit tests only). */
apx_server_connection_t *apx_server_get_last_connection(apx_server_t const *self);
/** Returns the server's internal port signature map (unit tests only). */
apx_port_signature_map_t *apx_server_get_port_signature_map(apx_server_t const *self);
#endif


#endif // APX_SERVER_H
