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

/** Default TCP port used by apx_client_connect() when omitted. */
#define APX_CLIENT_DEFAULT_TCP_PORT 5000u
/** Default TLS port used by apx_client_connect_tls_endpoint() when omitted. */
#define APX_CLIENT_DEFAULT_TLS_PORT 5020u
/** Default Linux VSOCK port used by apx_client_connect() when omitted. */
#define APX_CLIENT_DEFAULT_VSOCK_PORT 5000u

/** Default initial exponential backoff delay (in milliseconds) for auto-reconnect. */
#define APX_CLIENT_RECONNECT_DEFAULT_INITIAL_DELAY_MS 500u
/** Default maximum exponential backoff delay (in milliseconds) for auto-reconnect. */
#define APX_CLIENT_RECONNECT_DEFAULT_MAX_DELAY_MS 10000u
/** Default per-attempt TCP/TLS/UNIX/VSOCK connect timeout (in milliseconds). */
#define APX_CLIENT_RECONNECT_DEFAULT_CONNECT_TIMEOUT_MS 5000u

/**
 * TLS and mutual TLS (mTLS) configuration passed to apx_client_connect_tls_endpoint().
 */
typedef struct apx_client_tls_config_tag
{
  char const *ca_cert_path;      /**< Path to Root CA certificate PEM file for server verification. */
  char const *client_cert_path;  /**< Optional path to client certificate PEM file for mTLS (NULL if unused). */
  char const *client_key_path;   /**< Optional path to client private key PEM file for mTLS (NULL if unused). */
  uint32_t handshake_timeout_ms; /**< TLS handshake timeout in milliseconds (0 uses default). */
} apx_client_tls_config_t;

/**
 * Automatic reconnect and exponential backoff configuration for apx_client_t.
 *
 * Initialize with apx_client_reconnect_config_init() before overriding fields and applying
 * via apx_client_set_reconnect_config().
 */
typedef struct apx_client_reconnect_config_tag
{
  bool enabled;                /**< Enable automatic background reconnection when disconnected. */
  bool retry_initial_connect;  /**< Keep retrying in the background if the initial connect attempt fails. */
  uint32_t initial_delay_ms;   /**< Initial backoff delay in milliseconds (0 uses default 500 ms). */
  uint32_t max_delay_ms;       /**< Maximum backoff delay in milliseconds (0 uses default 10000 ms). */
  uint32_t max_attempts;       /**< Maximum consecutive reconnect attempts (0 means unlimited). */
  uint32_t connect_timeout_ms; /**< Per-attempt connect timeout in milliseconds (0 uses default 5000 ms). */
  bool jitter;                 /**< Apply randomized jitter to backoff delays to avoid thundering herds. */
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

/**
 * APX client runtime handle managing server connections, attached nodes, and event listeners.
 */
typedef struct apx_client_tag
{
  apx_client_connection_t *connection;              /**< Active message connection to the APX server (or NULL). */
  struct adt_list_tag *event_listeners;             /**< Registered client event listeners. */
  struct apx_node_manager_tag *node_manager;        /**< Owned node manager holding attached dynamic/static nodes. */
  struct apx_vm_tag *vm;                            /**< Owned APX virtual machine for dynamic port codecs. */
  struct apx_client_reconnect_state_tag *reconnect; /**< Owned reconnect worker and wait-state controller. */
  MUTEX_T lock;                                     /**< Internal mutex guarding client state. */
  MUTEX_T event_listener_lock;                      /**< Internal mutex guarding event listener registration. */
  bool is_connected;                                /**< True while the server protocol handshake is active. */
  rmf_version_id_t rmf_version_id;                  /**< Negotiated Remote File Protocol version (RMFP 1.0 or 1.1). */
} apx_client_t;

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_client_t instance.
 *
 * \param self Pointer to an uninitialized apx_client_t struct.
 * \return APX_NO_ERROR on success, APX_INVALID_ARGUMENT_ERROR if self is NULL, or APX_MEM_ERROR on allocation failure.
 */
apx_error_t apx_client_create(apx_client_t *self);

/**
 * Disconnects and releases all resources owned by a caller-allocated apx_client_t instance.
 *
 * Stops any active reconnect thread and transport worker before tearing down attached nodes.
 *
 * \param self Client instance to destroy (no-op if NULL).
 */
void apx_client_destroy(apx_client_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_client_t instance.
 *
 * \return Newly allocated client pointer, or NULL on allocation failure.
 */
apx_client_t *apx_client_new(void);

/**
 * Destroys and frees a heap-allocated apx_client_t instance.
 *
 * \param self Client instance to delete (no-op if NULL).
 */
void apx_client_delete(apx_client_t *self);

/**
 * Type-erased destructor wrapper calling apx_client_delete().
 *
 * \param arg Pointer to an apx_client_t instance.
 */
void apx_client_vdelete(void *arg);

/**
 * Sets the Remote File Protocol (RMFP) version used when connecting to the server.
 *
 * \param self Client instance.
 * \param version_id Protocol version identifier (e.g. RMF_PROTOCOL_VERSION_ID_1_0 or RMF_PROTOCOL_VERSION_ID_1_1).
 */
void apx_client_set_rmf_proto_id(apx_client_t *self, rmf_version_id_t version_id);

/**
 * Returns the configured Remote File Protocol (RMFP) version for this client.
 *
 * \param self Client instance.
 * \return Active RMFP version identifier.
 */
rmf_version_id_t apx_client_get_rmf_proto_id(apx_client_t const *self);

/**
 * Selects definition compression for subsequently built nodes; existing nodes are unchanged.
 *
 * Compression is disabled by default and requires RMFP 1.1 when enabled.
 *
 * \param self Client instance.
 * \param enabled True to enable zlib-wrapped DEFLATE compression for new definitions.
 * \param level Compression level (0-9) or APX_COMPRESSION_DEFAULT_LEVEL (-1). Level 0 still uses zlib framing.
 * \return APX_NO_ERROR on success, APX_INVALID_ARGUMENT_ERROR for an invalid level, or APX_UNSUPPORTED_ERROR for
 * RMFP 1.0.
 */
apx_error_t apx_client_set_definition_compression(apx_client_t *self, bool enabled, int level);

/**
 * Initializes a reconnect configuration struct with recommended defaults.
 *
 * Enables auto-reconnect with retry_initial_connect = true, 500 ms initial delay,
 * 10000 ms maximum delay, unlimited attempts, 5000 ms connect timeout, and jitter enabled.
 *
 * \param config Reconnect configuration struct to initialize.
 */
void apx_client_reconnect_config_init(apx_client_reconnect_config_t *config);

/**
 * Applies or clears the client's automatic reconnect configuration.
 *
 * \param self Client instance.
 * \param config Desired reconnect configuration, or NULL to disable auto-reconnect.
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR if self is NULL or max_delay_ms < initial_delay_ms.
 * \note Thread-safe; call before apx_client_connect() to take effect for the initial connection.
 */
apx_error_t apx_client_set_reconnect_config(apx_client_t *self, apx_client_reconnect_config_t const *config);

/**
 * Retrieves a copy of the client's current automatic reconnect configuration.
 *
 * \param self Client instance.
 * \param config Output struct populated with the active configuration.
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR if self or config is NULL.
 */
apx_error_t apx_client_get_reconnect_config(apx_client_t const *self, apx_client_reconnect_config_t *config);

/**
 * Checks whether the client currently has an active connection to the APX server.
 *
 * \param self Client instance.
 * \return True if connected, false otherwise.
 * \note Thread-safe.
 */
bool apx_client_is_connected(apx_client_t const *self);

/**
 * Blocks until the client connects to the APX server or the timeout expires.
 *
 * Also wakes early if apx_client_disconnect() is called from another thread.
 *
 * \param self Client instance.
 * \param timeout_ms Maximum wait duration in milliseconds (0 checks immediately without blocking).
 * \return True if connected when returning, false on timeout or disconnect.
 * \note Thread-safe.
 */
bool apx_client_wait_connected(apx_client_t *self, uint32_t timeout_ms);

#ifdef UNIT_TEST
/**
 * Attaches an in-memory testsocket connection for unit testing.
 *
 * \param self Client instance.
 * \param socket_object Mock testsocket instance.
 * \return APX_NO_ERROR on success, or an error code on failure.
 */
apx_error_t apx_client_connect_testsocket(apx_client_t *self, struct testsocket_tag *socket_object);
#else
/**
 * Connects the client to an APX server using a unified endpoint string.
 *
 * Supported formats include UNIX domain socket paths (e.g. "/tmp/apx.socket"),
 * IPv4/IPv6/hostname TCP endpoints with optional port (e.g. "localhost:5000",
 * "127.0.0.1", "[::1]:5000"; default port 5000), and Linux VSOCK URIs
 * ("vsock://<cid>:<port>"; default port 5000).
 *
 * When auto-reconnect is enabled with retry_initial_connect = true, a failed initial
 * attempt returns APX_NO_ERROR and schedules background retries.
 *
 * \param self Client instance.
 * \param endpoint Non-empty server endpoint string.
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect(apx_client_t *self, char const *endpoint);

/**
 * Connects the client to an APX server over TLS/mTLS using a unified TCP endpoint string.
 *
 * Accepts IPv4, IPv6, or hostname with optional ":port" (defaults to port 5020).
 * The TLS configuration paths are copied internally so tls_config need not outlive the call.
 *
 * \param self Client instance.
 * \param endpoint Non-empty TCP host[:port] endpoint string.
 * \param tls_config TLS/mTLS certificate paths and handshake timeout.
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect_tls_endpoint(
  apx_client_t *self, char const *endpoint, apx_client_tls_config_t const *tls_config);

/**
 * Connects the client to an APX server over plain TCP.
 *
 * \param self Client instance.
 * \param address IPv4 address, IPv6 address, or hostname.
 * \param port Server TCP port number.
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect_tcp(apx_client_t *self, const char *address, uint16_t port);

/**
 * Connects the client to an APX server over TLS using a raw msocket TLS configuration.
 *
 * \param self Client instance.
 * \param address IPv4 address, IPv6 address, or hostname.
 * \param port Server TLS port number.
 * \param tls_config msocket TLS configuration (copied internally).
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect_tls(
  apx_client_t *self, const char *address, uint16_t port, const struct msocket_tls_config_tag *tls_config);
# ifndef _WIN32
/**
 * Connects the client to an APX server over a POSIX UNIX domain socket.
 *
 * \param self Client instance.
 * \param socket_path Filesystem path (or abstract socket name) of the server UNIX socket.
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect_unix(apx_client_t *self, const char *socket_path);

/**
 * Connects the client to an APX server over a Linux AF_VSOCK socket.
 *
 * \param self Client instance.
 * \param cid Target VSOCK Context ID (e.g. VMADDR_CID_HOST or VMADDR_CID_LOCAL).
 * \param port Non-zero VSOCK port number.
 * \return APX_NO_ERROR on success (or scheduled retry), or an APX error code on failure.
 */
apx_error_t apx_client_connect_vsock(apx_client_t *self, uint32_t cid, uint32_t port);
# endif
#endif

/**
 * Disconnects the client from the APX server and cancels any pending auto-reconnect attempts.
 *
 * Blocks until background reconnect and socket I/O threads have stopped cleanly.
 * The client may be reconnected later with apx_client_connect*().
 *
 * \param self Client instance (no-op if NULL).
 */
void apx_client_disconnect(apx_client_t *self);

/**
 * Registers an event listener for connection lifecycle, error, port-write, and port-count events.
 *
 * The listener struct is cloned internally; callers do not need to keep it alive after returning.
 * Callbacks are always invoked without holding internal client mutexes.
 *
 * \param self Client instance.
 * \param listener Populated event listener callback table.
 * \return Opaque listener handle to pass to apx_client_unregister_event_listener(), or NULL on error.
 */
void *apx_client_register_event_listener(apx_client_t *self, struct apx_client_event_listener_tag *listener);

/**
 * Unregisters a previously registered client event listener.
 *
 * \param self Client instance.
 * \param handle Handle returned by apx_client_register_event_listener().
 */
void apx_client_unregister_event_listener(apx_client_t *self, void *handle);

/**
 * Returns the number of dynamic and static nodes currently attached to the client.
 *
 * \param self Client instance.
 * \return Attached node count, or -1 if self is NULL.
 */
int32_t apx_client_get_num_attached_nodes(apx_client_t *self);

/**
 * Returns the number of registered event listeners on the client.
 *
 * \param self Client instance.
 * \return Registered listener count, or -1 if self is NULL.
 */
int32_t apx_client_get_num_event_listeners(apx_client_t *self);

/**
 * Attaches a low-level client connection object directly to the client.
 *
 * \param self Client instance.
 * \param connection Connection object whose ownership is transferred to the client.
 */
void apx_client_attach_connection(apx_client_t *self, apx_client_connection_t *connection);

/**
 * Returns the client's active low-level connection object, if any.
 *
 * \param self Client instance.
 * \return Borrowed pointer to the active apx_client_connection_t, or NULL when disconnected.
 */
apx_client_connection_t *apx_client_get_connection(apx_client_t *self);

/**
 * Parses and compiles an APX IDL text definition and attaches the resulting dynamic node.
 *
 * On parse error, inspect line/column details with apx_client_get_error_line(),
 * apx_client_get_error_column(), and apx_client_format_parse_error().
 *
 * \param self Client instance.
 * \param definition_text Null-terminated APX IDL definition string.
 * \return APX_NO_ERROR on success, or an APX parse/compile/error code on failure.
 */
apx_error_t apx_client_build_node(apx_client_t *self, const char *definition_text);

/**
 * Reads an APX IDL file from disk, optionally loads an adjacent ".sig" file, and attaches the node.
 *
 * Automatically checks for "<apx_file_path>.sig" and "<stem>.sig" (64-byte raw ECDSA P-256 signature)
 * and switches the client to RMFP 1.1 when a valid signature file is found.
 *
 * \param self Client instance.
 * \param apx_file_path Path to the ".apx" definition file.
 * \return APX_NO_ERROR on success, APX_FILE_NOT_FOUND_ERROR if unreadable, or a parse/compile error code.
 */
apx_error_t apx_client_build_node_from_file(apx_client_t *self, char const *apx_file_path);

/**
 * Validates and attaches a hosted static APX node descriptor to the client.
 *
 * Static nodes bypass the runtime IDL parser, compiler, and VM entirely. Both desc and handlers
 * (if non-NULL) must remain valid for the lifetime of the attached node (typically const static storage).
 *
 * \param self Client instance.
 * \param desc Immutable static node descriptor describing definition, init buffers, and port counts.
 * \param handlers Optional callback dispatch table (NULL for purely polled nodes).
 * \param out_node Optional output pointer receiving the borrowed apx_node_instance_t handle (owned by client).
 * \return APX_NO_ERROR on success, or an APX error code if validation or attachment fails.
 */
apx_error_t apx_client_attach_static_node(apx_client_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node);

/**
 * Returns the 1-based line number of the most recent APX IDL parse error.
 *
 * \param self Client instance.
 * \return 1-based line number, or -1 if unavailable.
 */
int32_t apx_client_get_error_line(apx_client_t *self);

/**
 * Returns the 1-based column number of the most recent APX IDL parse error.
 *
 * \param self Client instance.
 * \return 1-based column number, or -1 if unavailable.
 */
int32_t apx_client_get_error_column(apx_client_t const *self);

/**
 * Formats a human-readable diagnostic (with source caret) for the most recent parse error.
 *
 * \param self Client instance.
 * \param file_name Display file name to include in the diagnostic header (may be NULL).
 * \return Newly allocated adt_str_t owned by caller (free with adt_str_delete()), or NULL if unavailable.
 */
adt_str_t *apx_client_format_parse_error(apx_client_t const *self, char const *file_name);

/**
 * Returns the number of parser warnings produced by the most recent apx_client_build_node*() call.
 *
 * \param self Client instance.
 * \return Warning count, or -1 if unavailable.
 */
int32_t apx_client_num_warnings(apx_client_t const *self);

/**
 * Retrieves a parser warning from the most recent apx_client_build_node*() call by index.
 *
 * \param self Client instance.
 * \param index Zero-based warning index (0 <= index < apx_client_num_warnings()).
 * \return Borrowed pointer to the warning entry, or NULL if out of bounds.
 */
apx_parser_warning_t const *apx_client_get_warning(apx_client_t const *self, int32_t index);

/**
 * Returns the last server-reported error code received by this client.
 *
 * \param self Client instance.
 * \return Last recorded APX error code (APX_NO_ERROR if none).
 */
apx_error_t apx_client_get_last_error(apx_client_t const *self);

/**
 * Returns the node name associated with the last server-reported error, if any.
 *
 * \param self Client instance.
 * \return Borrowed null-terminated node name string, or NULL if not node-scoped.
 */
const char *apx_client_get_last_error_node(apx_client_t const *self);

/**
 * Returns the most recently attached dynamic or static node instance.
 *
 * \param self Client instance.
 * \return Borrowed pointer to the last attached apx_node_instance_t, or NULL if none attached.
 */
apx_node_instance_t *apx_client_get_last_attached_node(apx_client_t *self);

/**
 * Returns the file manager associated with the client's active connection.
 *
 * \param self Client instance.
 * \return Borrowed pointer to apx_file_manager_t, or NULL when disconnected.
 */
struct apx_file_manager_tag *apx_client_get_file_manager(apx_client_t *self);

/**
 * Returns the client's internal node manager.
 *
 * \param self Client instance.
 * \return Borrowed pointer to apx_node_manager_t, or NULL if self is NULL.
 */
struct apx_node_manager_tag *apx_client_get_node_manager(apx_client_t *self);

/*** Port Handle API ***/

/**
 * Looks up a provide or require port instance by node name and port name.
 *
 * \param self Client instance.
 * \param node_name Name of an attached dynamic node.
 * \param port_name Name of the port within that node.
 * \return Borrowed port handle, or NULL if not found.
 */
apx_port_instance_t *apx_client_get_port_instance_by_name(
  apx_client_t *self, const char *node_name, const char *port_name);

/**
 * Looks up a provide port instance by node name and zero-based provide port ID.
 *
 * \param self Client instance.
 * \param node_name Name of an attached dynamic node.
 * \param port_id Zero-based provide port index.
 * \return Borrowed port handle, or NULL if not found.
 */
apx_port_instance_t *apx_client_get_provide_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id);

/**
 * Looks up a require port instance by node name and zero-based require port ID.
 *
 * \param self Client instance.
 * \param node_name Name of an attached dynamic node.
 * \param port_id Zero-based require port index.
 * \return Borrowed port handle, or NULL if not found.
 */
apx_port_instance_t *apx_client_get_require_port_instance_by_id(
  apx_client_t *self, const char *node_name, apx_port_id_t port_id);

/**
 * Returns the current APX IDL v1.3 peer connection count (.cout / .cin) for a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Provide or require port handle.
 * \return Number of connected peers (0 if unconnected, disconnected, or APX/1.2 node).
 * \note Thread-safe.
 */
apx_port_count_t apx_client_get_port_connection_count(
  apx_client_t const *self, apx_port_instance_t const *port_instance);

/*** Port Data Write API ***/

/**
 * Serializes a dynamic value (dtl_dv_t) and writes it to a provide port.
 *
 * Supports all APX types including scalars, strings, fixed/dynamic arrays, byte arrays, and nested records.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Dynamic value to pack and transmit.
 * \return APX_NO_ERROR on success, or a validation/serialization/error code on failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data(apx_client_t *self, apx_port_instance_t *port_instance, const dtl_dv_t *value);

/**
 * Writes a boolean value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Boolean value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool value);

/**
 * Writes a signed 8-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Signed 8-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t value);

/**
 * Writes an unsigned 8-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Unsigned 8-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t value);

/**
 * Writes a signed 16-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Signed 16-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t value);

/**
 * Writes an unsigned 16-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Unsigned 16-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t value);

/**
 * Writes a signed 32-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Signed 32-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t value);

/**
 * Writes an unsigned 32-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Unsigned 32-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t value);

/**
 * Writes a signed 64-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Signed 64-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t value);

/**
 * Writes an unsigned 64-bit integer value to a dynamic provide port.
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param value Unsigned 64-bit integer value to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/transport failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t value);

/**
 * Writes a null-terminated C string to a dynamic string provide port (a[N], a[N*], A[N], or A[N*]).
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param str Null-terminated string to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/length/encoding failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_cstr(apx_client_t *self, apx_port_instance_t *port_instance, char const *str);

/**
 * Writes a raw byte array to a dynamic byte-array provide port (B[N] or B[N*]).
 *
 * \param self Client instance.
 * \param port_instance Target provide port handle.
 * \param data Source byte buffer (may be NULL only when size == 0).
 * \param size Number of bytes to write.
 * \return APX_NO_ERROR on success, or an APX error code on type/length failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_write_port_data_bytes(
  apx_client_t *self, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);

/*** Port Data Read API ***/

/**
 * Reads and deserializes the current value of a dynamic port into a new dtl_dv_t object.
 *
 * \param self Client instance.
 * \param port_instance Target require or provide port handle.
 * \param dv Output pointer receiving a newly referenced dtl_dv_t (caller must release with dtl_dec_ref()).
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data(apx_client_t *self, apx_port_instance_t *port_instance, dtl_dv_t **dv);

/**
 * Reads a boolean value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the boolean value.
 * \return APX_NO_ERROR on success, or an APX error code on type/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_bool(apx_client_t *self, apx_port_instance_t *port_instance, bool *value);

/**
 * Reads a signed 8-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the signed 8-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_i8(apx_client_t *self, apx_port_instance_t *port_instance, int8_t *value);

/**
 * Reads an unsigned 8-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the unsigned 8-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_u8(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *value);

/**
 * Reads a signed 16-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the signed 16-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_i16(apx_client_t *self, apx_port_instance_t *port_instance, int16_t *value);

/**
 * Reads an unsigned 16-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the unsigned 16-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_u16(apx_client_t *self, apx_port_instance_t *port_instance, uint16_t *value);

/**
 * Reads a signed 32-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the signed 32-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_i32(apx_client_t *self, apx_port_instance_t *port_instance, int32_t *value);

/**
 * Reads an unsigned 32-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the unsigned 32-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_u32(apx_client_t *self, apx_port_instance_t *port_instance, uint32_t *value);

/**
 * Reads a signed 64-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the signed 64-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_i64(apx_client_t *self, apx_port_instance_t *port_instance, int64_t *value);

/**
 * Reads an unsigned 64-bit integer value from a dynamic port.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param value Output pointer receiving the unsigned 64-bit integer.
 * \return APX_NO_ERROR on success, or an APX error code on type/range/conversion failure.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_u64(apx_client_t *self, apx_port_instance_t *port_instance, uint64_t *value);

/**
 * Reads a string value from a dynamic string port into a caller-provided null-terminated buffer.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param dest Destination buffer (always null-terminated on success).
 * \param dest_size Capacity of dest in bytes (must be large enough for string plus NUL terminator).
 * \return APX_NO_ERROR on success, APX_BUFFER_BOUNDARY_ERROR if dest_size is too small, or an APX error code.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_cstr(
  apx_client_t *self, apx_port_instance_t *port_instance, char *dest, apx_size_t dest_size);

/**
 * Reads raw bytes from a dynamic byte-array port into a caller-provided buffer.
 *
 * \param self Client instance.
 * \param port_instance Target port handle.
 * \param dest Destination buffer receiving the raw bytes (may be NULL if dest_capacity == 0).
 * \param dest_capacity Capacity of dest in bytes.
 * \param out_size Output pointer receiving the actual byte length read.
 * \return APX_NO_ERROR on success, APX_BUFFER_BOUNDARY_ERROR if dest_capacity is insufficient, or an APX error code.
 * \note Thread-safe.
 */
apx_error_t apx_client_read_port_data_bytes(apx_client_t *self, apx_port_instance_t *port_instance, uint8_t *dest,
  apx_size_t dest_capacity, apx_size_t *out_size);

#ifdef UNIT_TEST
/**
 * Pumps the client's internal connection event queue in single-threaded unit tests.
 *
 * \param self Client instance.
 */
void apx_client_run(apx_client_t *self);
#endif

#ifdef __cplusplus
}
#endif

#endif // APX_CLIENT_H
