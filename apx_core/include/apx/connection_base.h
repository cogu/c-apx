/*****************************************************************************
 * \file      connection_base.h
 * \author    Conny Gustafsson
 * \date      2018-12-09
 * \brief     Base class for all connections (client and server)
 *
 * Copyright (c) 2018-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_CONNECTION_BASE_H
#define APX_CONNECTION_BASE_H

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
// # include <semaphore.h>
#endif
#include "apx/error.h"
#include "apx/file_manager.h"
#include "apx/node_manager.h"
#include "apx/types.h"
// #include "apx/event_loop.h"
#include "apx/connection_interface.h"
#include "osmacro.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct apx_node_data_tag;
struct apx_port_connection_table_tag;
struct apx_file_tag;
struct rmf_file_info_tag;

/** Callback invoked with RemoteFile metadata notifications. */
typedef void(apx_file_info_notify_func_t)(void *arg, const struct rmf_file_info_tag *file_info);
/** Callback invoked when bytes are written to one of a node's virtual files. */
typedef void(apx_node_file_write_notify_func_t)(void *arg, apx_node_instance_t *node_instance,
  apx_file_type_t file_type, uint32_t offset, const uint8_t *data, uint32_t len);
/** Callback invoked when one of a node's virtual files is opened. */
typedef void(apx_node_file_open_notify_func_t)(
  void *arg, apx_node_instance_t *node_instance, apx_file_type_t file_type);
/** Callback invoked when port connector change entries are created for a node. */
typedef void(apx_port_connector_change_create_notify_func_t)(
  void *arg, apx_node_instance_t *node_instance, apx_port_type_t port_type);
/** Callback invoked when a new node instance is created on a connection. */
typedef void(apx_node_created_func_t)(void *arg, apx_node_instance_t *node_instance);
/** Callback invoked when a require port receives new wire data on a connection. */
typedef void(apx_require_port_write_notification_func_t)(
  void *arg, apx_port_instance_t *port_instance, uint8_t const *data, apx_size_t size);
/** Callback invoked when a port's APX IDL v1.3 connection count changes on a connection. */
typedef void(apx_port_count_change_notification_func_t)(
  void *arg, apx_port_instance_t *port_instance, apx_port_count_t count);

/**
 * Virtual method table implemented by concrete client and server connection subclasses.
 */
typedef struct apx_connection_base_vtable_tag
{
  apx_void_ptr_func_t *destructor;                                       /**< Subclass destructor callback. */
  apx_void_ptr_func_t *start;                                            /**< Starts transport I/O and worker loop. */
  apx_void_ptr_func_t *close;                                            /**< Closes underlying transport socket. */
  apx_node_created_func_t *node_created_notification;                    /**< Hook invoked on node creation. */
  apx_port_connector_change_create_notify_func_t
    *port_connector_change_notify; /**< Hook invoked on connector changes. */
  apx_require_port_write_notification_func_t *require_port_write_notification; /**< Hook invoked on .in port writes. */
  apx_port_count_change_notification_func_t *port_count_change_notification; /**< Hook invoked on .cin/.cout updates. */
} apx_connection_base_vtable_t;

/**
 * Shared base struct embedded by all APX client and server connection implementations.
 */
typedef struct apx_connection_base_tag
{
  apx_file_manager_t file_manager; /**< RemoteFile manager owned by this connection. */
  apx_node_manager_t *node_manager; /**< Borrowed node manager attached to this connection. */
  apx_connection_base_vtable_t vtable; /**< Subclass lifecycle and notification vtable. */
  apx_connection_interface_t connection_interface; /**< Low-level transport transmit interface. */
  uint32_t total_bytes_received; /**< Cumulative wire bytes received on this connection. */
  uint32_t total_bytes_sent; /**< Cumulative wire bytes transmitted on this connection. */
  uint32_t connection_id; /**< Unique connection identifier assigned by the server. */
  apx_size_t num_header_size; /**< Negotiated NumHeader framing size (UINT16_SIZE or UINT32_SIZE). */
  apx_mode_t mode; /**< Connection role (APX_CLIENT_MODE or APX_SERVER_MODE). */
  rmf_version_id_t rmf_version_id; /**< Active RemoteFile protocol version (RMFP 1.0 or 1.1). */
  apx_connection_type_t connection_type; /**< Connection classification (default, monitor, etc.). */

#ifdef _WIN32
  unsigned int thread_id; /**< Win32 worker thread identifier. */
#endif
} apx_connection_base_t;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes an apx_connection_base_vtable_t with the required lifecycle callbacks.
 *
 * \param self Vtable struct to initialize.
 * \param destructor Subclass destructor function.
 * \param start Subclass start function.
 * \param close Subclass close function.
 */
void apx_connection_base_vtable_create(apx_connection_base_vtable_t *self, apx_void_ptr_func_t *destructor,
  apx_void_ptr_func_t *start, apx_void_ptr_func_t *close);

/**
 * Initializes a base connection and its embedded apx_file_manager_t.
 *
 * \param self Connection base instance to initialize.
 * \param mode Operating mode (APX_CLIENT_MODE or APX_SERVER_MODE).
 * \param base_connection_vtable Subclass vtable (copied internally).
 * \param connection_interface Low-level transport send interface (copied internally).
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_connection_base_create(apx_connection_base_t *self, apx_mode_t mode,
  apx_connection_base_vtable_t *base_connection_vtable, apx_connection_interface_t *connection_interface);

/**
 * Destroys the base connection's embedded file manager and state.
 *
 * \param self Connection base instance (no-op if NULL).
 */
void apx_connection_base_destroy(apx_connection_base_t *self);

/**
 * Invokes the subclass destructor in vtable and frees the connection object.
 *
 * \param self Connection base instance (no-op if NULL).
 */
void apx_connection_base_delete(apx_connection_base_t *self);

/**
 * Type-erased destructor wrapper calling apx_connection_base_delete().
 *
 * \param arg Pointer to an apx_connection_base_t.
 */
void apx_connection_base_vdelete(void *arg);

/** Returns a borrowed pointer to the connection's embedded apx_file_manager_t. */
apx_file_manager_t *apx_connection_base_get_file_manager(apx_connection_base_t const *self);

/** Starts the embedded file manager worker thread for this connection. */
void apx_connection_base_start(apx_connection_base_t *self);

/** Stops the embedded file manager worker thread and waits for it to exit. */
void apx_connection_base_stop(apx_connection_base_t *self);

/** Invokes the subclass close callback to close the underlying transport. */
void apx_connection_base_close(apx_connection_base_t *self);

/**
 * Attaches a node manager to this connection and links its file manager.
 *
 * \param self Connection base instance.
 * \param node_manager Borrowed node manager pointer.
 */
void apx_connection_base_attach_node_manager(apx_connection_base_t *self, apx_node_manager_t *node_manager);

/** Returns the node manager attached to this connection, or NULL if none. */
apx_node_manager_t *apx_connection_base_get_node_manager(apx_connection_base_t const *self);

/** Returns the low-level transport connection interface used for outbound writes. */
apx_connection_interface_t const *apx_connection_base_get_connection(apx_connection_base_t const *self);

/**
 * Feeds a complete framed RemoteFile message payload into the connection's file manager.
 *
 * \param self Connection base instance.
 * \param data Pointer to message payload bytes (after NumHeader framing).
 * \param size Payload length in bytes.
 * \return APX_NO_ERROR on success, or an APX protocol/parse error code.
 */
apx_error_t apx_connection_base_message_received(apx_connection_base_t *self, const uint8_t *data, apx_size_t size);

/** Returns the number of commands currently queued on the file manager worker thread. */
uint16_t apx_connection_base_get_num_pending_worker_commands(apx_connection_base_t *self);

/** Assigns the server-scoped unique connection ID. */
void apx_connection_base_set_connection_id(apx_connection_base_t *self, uint32_t connection_id);

/** Returns the connection's assigned unique connection ID. */
uint32_t apx_connection_base_get_connection_id(apx_connection_base_t const *self);

/** Sets the connection classification type (e.g. default client vs monitor). */
void apx_connection_base_set_connection_type(apx_connection_base_t *self, apx_connection_type_t connection_type);

/** Returns the connection's classification type. */
apx_connection_type_t apx_connection_base_get_connection_type(apx_connection_base_t const *self);

/** Sets the negotiated NumHeader framing width (UINT16_SIZE or UINT32_SIZE). */
void apx_connection_base_set_num_header_size(apx_connection_base_t *self, apx_size_t size);

/** Returns the negotiated NumHeader framing width in bytes. */
apx_size_t apx_connection_base_get_num_header_size(apx_connection_base_t const *self);

/** Sets the negotiated RemoteFile protocol version ID (RMFP 1.0 or 1.1). */
void apx_connection_base_set_rmf_proto_id(apx_connection_base_t *self, rmf_version_id_t version_id);

/** Returns the active RemoteFile protocol version ID. */
rmf_version_id_t apx_connection_base_get_rmf_proto_id(apx_connection_base_t const *self);


// Virtual function call-points

/** Dispatches the vtable node_created_notification hook if registered. */
void apx_connection_base_node_created_notification(
  apx_connection_base_t const *self, apx_node_instance_t *node_instance);

/** Dispatches the vtable require_port_write_notification hook if registered. */
void apx_connection_base_require_port_write_notification(
  apx_connection_base_t const *self, apx_port_instance_t *port_instance, uint8_t const *raw_data, apx_size_t data_size);

/** Dispatches the vtable port_count_change_notification hook if registered. */
void apx_connection_base_port_count_change_notification(
  apx_connection_base_t const *self, apx_port_instance_t *port_instance, apx_port_count_t count);

/** Type-erased accessor returning connection_id for use in function-pointer tables. */
uint32_t apx_connection_base_vget_connection_id(void *arg);

/** Type-erased accessor returning rmf_version_id for use in function-pointer tables. */
rmf_version_id_t apx_connection_base_vget_remotefile_protocol_version_id(void *arg);

/** Type-erased accessor returning connection_type for use in function-pointer tables. */
apx_connection_type_t apx_connection_base_vget_connection_type(void *arg);

/*** Internal Callback API ***/

/** Notifies the connection base and embedded file manager that the transport disconnected. */
void apx_connection_base_disconnect_notification(apx_connection_base_t *self);


#ifdef UNIT_TEST
/** Pumps the embedded file manager synchronously in single-threaded unit tests. */
void apx_connection_base_run(apx_connection_base_t *self);
#endif


#ifdef __cplusplus
}
#endif

#endif // APX_CONNECTION_BASE_H
