/*****************************************************************************
 * \file      file_manager.h
 * \author    Conny Gustafsson
 * \date      2020-01-22
 * \brief     APX file manager
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_FILE_MANAGER_H
#define APX_FILE_MANAGER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/file.h"
#include "apx/types.h"
// #include "apx/file_manager_defs.h"
#include "adt_bytearray.h"
#include "apx/file_manager_receiver.h"
#include "apx/file_manager_shared.h"
#include "apx/file_manager_worker.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declaration


/**
 * Remote File Protocol (RMFP) manager coordinating local and remote virtual files for a connection.
 *
 * Combines shared file-map state, an outbound transmit worker thread, and an inbound frame receiver.
 */
typedef struct apx_file_manager_tag
{
  apx_file_manager_shared_t shared;     /**< Thread-safe shared local and remote virtual file maps. */
  apx_file_manager_worker_t worker;     /**< Outbound worker thread serializing and transmitting RMFP commands. */
  apx_file_manager_receiver_t receiver; /**< Inbound RMFP frame parser and reassembler. */
  apx_mode_t mode;                      /**< Operating mode (APX_CLIENT_MODE or APX_SERVER_MODE). */
} apx_file_manager_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_file_manager_t bound to a transport connection interface.
 *
 * \param self File manager instance to initialize.
 * \param mode Operating mode (APX_CLIENT_MODE or APX_SERVER_MODE).
 * \param parent_connection Transport send/buffer interface used by the outbound worker.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_create(
  apx_file_manager_t *self, uint8_t mode, apx_connection_interface_t const *parent_connection);

/**
 * Stops the worker thread if running and releases all virtual files and queues.
 *
 * \param self File manager instance to destroy (no-op if NULL).
 */
void apx_file_manager_destroy(apx_file_manager_t *self);

/**
 * Starts the outbound RMFP worker thread.
 *
 * \param self File manager instance.
 * \return APX_NO_ERROR on success, or an APX error code if thread creation fails.
 */
apx_error_t apx_file_manager_start(apx_file_manager_t *self);

/**
 * Signals the outbound RMFP worker thread to stop and waits for it to exit.
 *
 * \param self File manager instance (no-op if NULL).
 */
void apx_file_manager_stop(apx_file_manager_t *self);

/**
 * Notifies the file manager that the transport handshake succeeded and publishes queued local files.
 *
 * \param self File manager instance.
 */
void apx_file_manager_connected(apx_file_manager_t *self);

/**
 * Notifies the file manager that the underlying transport disconnected and resets connection state.
 *
 * \param self File manager instance.
 */
void apx_file_manager_disconnected(apx_file_manager_t *self);

/**
 * Registers a local virtual file in the shared file map without immediately publishing it on the wire.
 *
 * \param self File manager instance.
 * \param file_info File metadata (name, size, address, digest, signature).
 * \return Borrowed pointer to the created apx_file_t, or NULL on error.
 */
apx_file_t *apx_file_manager_create_local_file(apx_file_manager_t *self, rmf_file_info_t const *file_info);

/**
 * Queues a RemoteFile FILE_INFO command to publish an already-created local file to the remote peer.
 *
 * \param self File manager instance.
 * \param file_info File metadata to advertise.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_publish_local_file(apx_file_manager_t *self, rmf_file_info_t const *file_info);

/**
 * Revokes a previously published local virtual file at the given RMFP address.
 *
 * \param self File manager instance.
 * \param address RemoteFile start address of the local file to revoke.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_revoke_local_file(apx_file_manager_t *self, uint32_t address);

/**
 * Finds a local or remote virtual file covering the given RMFP address.
 *
 * \param self File manager instance.
 * \param address RMFP address to look up.
 * \return Borrowed apx_file_t pointer, or NULL if not found.
 */
apx_file_t *apx_file_manager_find_file_by_address(apx_file_manager_t *self, uint32_t address);

/**
 * Finds a local virtual file by exact file name (e.g. "Node.out").
 *
 * \param self File manager instance.
 * \param name Null-terminated virtual file name.
 * \return Borrowed apx_file_t pointer, or NULL if not found.
 */
apx_file_t *apx_file_manager_find_local_file_by_name(apx_file_manager_t *self, char const *name);

/**
 * Finds a remote virtual file advertised by the peer by exact file name.
 *
 * \param self File manager instance.
 * \param name Null-terminated virtual file name.
 * \return Borrowed apx_file_t pointer, or NULL if not found.
 */
apx_file_t *apx_file_manager_find_remote_file_by_name(apx_file_manager_t *self, char const *name);

/**
 * Processes an inbound framed RMFP message received from the transport layer.
 *
 * \param self File manager instance.
 * \param msg_data Pointer to RMFP message bytes.
 * \param msg_len Length of msg_data in bytes.
 * \return APX_NO_ERROR on success, or an APX protocol/parse error code.
 */
apx_error_t apx_file_manager_message_received(apx_file_manager_t *self, uint8_t const *msg_data, apx_size_t msg_len);

/**
 * Queues a zero-copy write from an immutable static/ROM buffer to a local virtual file address.
 *
 * The caller must guarantee data remains valid until the file manager stops or disconnects.
 *
 * \param self File manager instance.
 * \param address Destination RMFP address (file start + offset).
 * \param data Immutable source byte buffer.
 * \param size Byte length to transmit.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_send_local_const_data(
  apx_file_manager_t *self, uint32_t address, uint8_t const *data, apx_size_t size);

/**
 * Queues a small inline data write copied directly into the worker command entry without heap allocation.
 *
 * \param self File manager instance.
 * \param address Destination RMFP address (file start + offset).
 * \param data Source bytes (copied immediately; size must not exceed APX_SMALL_DATA_SIZE).
 * \param size Byte length to transmit.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_send_local_small_data(
  apx_file_manager_t *self, uint32_t address, uint8_t const *data, apx_size_t size);

/**
 * Convenience helper copying data and queuing a local virtual file write (inline for small payloads, heap copy
 * otherwise).
 *
 * \param self File manager instance.
 * \param address Destination RMFP address (file start + offset).
 * \param data Source bytes (copied internally before returning).
 * \param size Byte length to transmit.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_write_local_data(
  apx_file_manager_t *self, uint32_t address, uint8_t const *data, apx_size_t size);

/**
 * Queues a heap-allocated data buffer for transmission, transferring ownership of data to the file manager.
 *
 * The worker frees data after transmission (or on error/shutdown).
 *
 * \param self File manager instance.
 * \param address Destination RMFP address (file start + offset).
 * \param data Heap-allocated buffer (allocated with malloc; owned by file manager after call).
 * \param size Byte length to transmit.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_file_manager_send_local_data(
  apx_file_manager_t *self, uint32_t address, uint8_t *data, apx_size_t size);

/** Sends an RMFP FILE_OPEN request for a remote virtual file at address. */
apx_error_t apx_file_manager_send_open_file_request(apx_file_manager_t *self, uint32_t address);

/** Sends an RMFP FILE_CLOSE request for a remote virtual file at address. */
apx_error_t apx_file_manager_send_close_file_request(apx_file_manager_t *self, uint32_t address);

/** Opens a flow-controlled RemoteFile v1.1 FileStream for the given virtual file address. */
apx_error_t apx_file_manager_open_stream(
  apx_file_manager_t *self, uint32_t address, uint32_t max_block_size, uint16_t window_blocks);

/** Aborts an active RemoteFile v1.1 FileStream with the given status code. */
apx_error_t apx_file_manager_abort_stream(apx_file_manager_t *self, uint32_t address, apx_error_t status);

/** Grants additional flow-control credits (count blocks) on an open FileStream. */
apx_error_t apx_file_manager_consume_stream_blocks(apx_file_manager_t *self, uint32_t address, uint32_t count);

/** Sends a RemoteFile v1.1 NACK / error notification frame to the peer. */
apx_error_t apx_file_manager_send_error_code(apx_file_manager_t *self, apx_error_t error_code, char const *name);

/** Returns the number of outbound commands currently queued on the file manager worker. */
uint16_t apx_file_manager_get_num_pending_worker_commands(apx_file_manager_t *self);

#ifdef UNIT_TEST
/** Pumps one outbound worker command synchronously in single-threaded unit tests. */
bool apx_file_manager_run(apx_file_manager_t *self);
#endif

#ifdef __cplusplus
}
#endif

#endif // APX_FILE_MANAGER_H
