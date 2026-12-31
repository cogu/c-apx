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

/** Callback invoked when a client connection is established or closed. */
typedef void(apx_client_connection_event_func_t)(void *arg, struct apx_client_connection_tag *connection);

/**
 * Callback invoked when the APX server reports a protocol or definition error to a client.
 *
 * \param arg User context pointer.
 * \param connection Active client connection.
 * \param error_code Standardized APX error code reported by the server.
 * \param name Optional node name associated with the error (may be NULL or empty).
 */
typedef void(apx_client_error_event_func_t)(
  void *arg, struct apx_client_connection_tag *connection, apx_error_t error_code, char const *name);

/**
 * Callback invoked before each automatic reconnect backoff delay.
 *
 * \param arg User context pointer.
 * \param attempt 1-based consecutive reconnect attempt counter.
 * \param delay_ms Scheduled backoff delay in milliseconds (including jitter if enabled).
 */
typedef void(apx_client_reconnecting_event_func_t)(void *arg, uint32_t attempt, uint32_t delay_ms);

/**
 * Callback invoked when a dynamic port's APX IDL v1.3 peer connection count changes.
 *
 * \param arg User context pointer.
 * \param port_instance Provide or require port whose peer count changed.
 * \param count Updated peer connection count (0 when last peer disconnects or on server disconnect).
 */
typedef void(apx_port_count_change_func_t)(
  void *arg, struct apx_port_instance_tag *port_instance, apx_port_count_t count);

/** Callback invoked when a server accepts or closes a client connection. */
typedef void(apx_server_connection_event_func_t)(void *arg, struct apx_server_connection_tag *connection);

/** Callback invoked when the APX server emits a structured log entry. */
typedef void(apx_server_log_write_event_func_t)(void *arg, apx_log_level_t level, const char *label, const char *msg);

/** Callback invoked when ports on a server-side node instance become connected or disconnected. */
typedef void(apx_ports_connected_event_func_t)(void *arg, struct apx_node_instance_tag *node_instance,
  struct apx_port_connector_change_table_tag const *connector_changes);

/** Callback invoked when ports on a server-side node instance are disconnected. */
typedef void(apx_ports_disconnected_event_func_t)(void *arg, struct apx_node_instance_tag *node_instance,
  struct apx_port_connector_change_table_tag const *connector_changes);

/** Callback invoked when the active provider for a port signature changes on the server. */
typedef void(apx_port_provider_change_event_func_t)(void *arg, uint32_t old_conn_id,
  struct apx_port_instance_tag *old_provider, uint32_t new_conn_id, struct apx_port_instance_tag *new_provider,
  apx_provider_change_reason_t reason);

// Connection typedefs

/** Pipeline stage at which a server rejected a client's node definition. */
typedef enum apx_definition_failure_stage_tag
{
  APX_DEFINITION_STAGE_ADMISSION = 1, /**< Pre-transfer admission check (policy, limits, or signature presence). */
  APX_DEFINITION_STAGE_TRANSFER,      /**< RemoteFile transfer or framing failure. */
  APX_DEFINITION_STAGE_DECOMPRESSION, /**< Compressed definition inflate failure or size limit exceeded. */
  APX_DEFINITION_STAGE_DIGEST,        /**< SHA-256 digest verification mismatch. */
  APX_DEFINITION_STAGE_SIGNATURE,     /**< Cryptographic ECDSA P-256 signature verification failure. */
  APX_DEFINITION_STAGE_PARSING,       /**< APX IDL syntax or semantic parsing failure. */
  APX_DEFINITION_STAGE_COMPILATION,   /**< Port signature compilation failure. */
  APX_DEFINITION_STAGE_ALLOCATION     /**< Memory or resource allocation failure while instantiating the node. */
} apx_definition_failure_stage_t;

/** Callback invoked when the server rejects a published node definition file. */
typedef void(apx_definition_rejected_event_func_t)(void *arg, struct apx_connection_base_tag *connection,
  struct rmf_file_info_tag const *file_info, apx_definition_failure_stage_t stage, apx_error_t error_code,
  apx_error_t response_code);

/** Callback invoked after the server validates and attaches a published node definition. */
typedef void(apx_definition_validated_event_func_t)(
  void *arg, struct apx_connection_base_tag *connection, struct apx_node_instance_tag *node);

/** Callback invoked once the RemoteFile protocol greeting header has been accepted. */
typedef void(apx_protocol_header_accepted_func_t)(void *arg, struct apx_connection_base_tag *connection);

/** Callback invoked when new data bytes are written to a require port. */
typedef void(apx_port_data_write_func_t)(
  void *arg, struct apx_port_instance_tag *port_instance, uint8_t const *data, apx_size_t size);

/** Callback invoked on RemoteFile lifecycle events (publish, revoke, open, close). */
typedef void(apx_file_event_func_t)(
  void *arg, struct apx_connection_base_tag *connection, const struct rmf_file_info_tag *file_info);

/** Callback invoked when bytes are written to a virtual RemoteFile on a connection. */
typedef void(apx_file_write_event_func_t)(void *arg, struct apx_connection_base_tag *connection,
  struct apx_file_tag *file, uint32_t offset, uint8_t const *data, apx_size_t size);

/**
 * Callback table registered with apx_client_register_event_listener().
 *
 * Unused callback fields may be left NULL (zero-initialize with memset before populating).
 * All callbacks are invoked without holding internal client mutexes.
 */
typedef struct apx_client_event_listener_tag
{
  void *arg;                                           /**< User context pointer passed to every callback. */
  apx_client_connection_event_func_t *connected;       /**< Invoked after completing the server handshake. */
  apx_client_connection_event_func_t *disconnected;    /**< Invoked when the server connection closes. */
  apx_port_data_write_func_t *require_port_write;      /**< Invoked when a dynamic require port receives new data. */
  apx_client_error_event_func_t *error_notify;         /**< Invoked when the server reports an error/NACK. */
  apx_client_reconnecting_event_func_t *reconnecting;  /**< Invoked before each auto-reconnect backoff wait. */
  apx_port_count_change_func_t
    *provide_port_count_change; /**< Invoked when a dynamic provide port's .cout count changes. */
  apx_port_count_change_func_t
    *require_port_count_change; /**< Invoked when a dynamic require port's .cin count changes. */
} apx_client_event_listener_t;

/**
 * Callback table registered with apx_server_register_event_listener().
 *
 * Unused callback fields may be left NULL (zero-initialize with memset before populating).
 */
typedef struct apx_server_event_listener_tag
{
  void *arg;                                                /**< User context pointer passed to every callback. */
  apx_server_connection_event_func_t *new_connection;       /**< Invoked when a client connection is accepted. */
  apx_server_connection_event_func_t *connection_closed;    /**< Invoked when a client connection detaches/closes. */
  apx_server_log_write_event_func_t *server_write_log;      /**< Invoked when the server writes a log message. */
  apx_ports_connected_event_func_t *require_ports_connected;       /**< Invoked when require ports gain providers. */
  apx_ports_connected_event_func_t *provide_ports_connected;       /**< Invoked when provide ports gain consumers. */
  apx_ports_disconnected_event_func_t *require_ports_disconnected; /**< Invoked when require ports lose providers. */
  apx_ports_disconnected_event_func_t *provide_ports_disconnected; /**< Invoked when provide ports lose consumers. */
  apx_port_provider_change_event_func_t *provider_changed; /**< Invoked when a port's active provider changes. */
} apx_server_event_listener_t;

/**
 * Low-level RemoteFile and definition-validation listener table attached to a server connection.
 */
typedef struct apx_server_connection_event_listener_tag
{
  void *arg; /**< User context pointer passed to every callback. */
  apx_protocol_header_accepted_func_t *protocol_header_accepted; /**< Invoked when RMFP greeting is accepted. */
  apx_file_event_func_t *file_published; /**< Invoked when a client publishes a RemoteFile. */
  apx_file_event_func_t *file_revoked; /**< Invoked when a client revokes a RemoteFile. */
  apx_file_event_func_t *file_opened; /**< Invoked when a RemoteFile is opened. */
  apx_file_event_func_t *file_closed; /**< Invoked when a RemoteFile is closed. */
  apx_file_write_event_func_t *file_written; /**< Invoked when data is written to a RemoteFile. */
  apx_definition_rejected_event_func_t *definition_rejected; /**< Invoked when a node definition fails validation. */
  apx_definition_validated_event_func_t *definition_validated; /**< Invoked when a node definition is validated. */
} apx_server_connection_event_listener_t;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Returns a short lowercase name for a definition failure stage (e.g. "signature", "parsing").
 *
 * \param stage Definition validation failure stage enum value.
 * \return Static null-terminated stage name string.
 */
char const *apx_definition_failure_stage_str(apx_definition_failure_stage_t stage);

/**
 * Allocates a heap copy of a client event listener table.
 *
 * \param other Source listener table to clone.
 * \return Newly allocated clone owned by caller, or NULL on error.
 */
apx_client_event_listener_t *apx_client_event_listener_clone(apx_client_event_listener_t *other);

/**
 * Frees a heap-allocated client event listener table.
 *
 * \param self Listener table to free (no-op if NULL).
 */
void apx_client_event_listener_delete(apx_client_event_listener_t *self);

/**
 * Type-erased destructor wrapper calling apx_client_event_listener_delete().
 *
 * \param arg Pointer to an apx_client_event_listener_t.
 */
void apx_client_event_listener_vdelete(void *arg);

/**
 * Allocates a heap copy of a server event listener table.
 *
 * \param other Source listener table to clone.
 * \return Newly allocated clone owned by caller, or NULL on error.
 */
apx_server_event_listener_t *apx_server_event_listener_clone(apx_server_event_listener_t *other);

/**
 * Frees a heap-allocated server event listener table.
 *
 * \param self Listener table to free (no-op if NULL).
 */
void apx_server_event_listener_delete(apx_server_event_listener_t *self);

/**
 * Type-erased destructor wrapper calling apx_server_event_listener_delete().
 *
 * \param arg Pointer to an apx_server_event_listener_t.
 */
void apx_server_event_listener_vdelete(void *arg);

/**
 * Allocates a heap copy of a server connection event listener table.
 *
 * \param other Source listener table to clone.
 * \return Newly allocated clone owned by caller, or NULL on error.
 */
apx_server_connection_event_listener_t *apx_connection_event_listener_clone(
  apx_server_connection_event_listener_t *other);

/**
 * Frees a heap-allocated server connection event listener table.
 *
 * \param self Listener table to free (no-op if NULL).
 */
void apx_connection_event_listener_delete(apx_server_connection_event_listener_t *self);

/**
 * Type-erased destructor wrapper calling apx_connection_event_listener_delete().
 *
 * \param arg Pointer to an apx_server_connection_event_listener_t.
 */
void apx_connection_event_listener_vdelete(void *arg);

#ifdef __cplusplus
}
#endif

#endif // APX_EVENT_LISTENER_H
