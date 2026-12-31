/*****************************************************************************
 * \file      file_manager.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap cooperative RMFP 1.0/1.1 embedded file manager
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_FILE_MANAGER_H
#define APX_ES_FILE_MANAGER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_ringbuf.h"
#include "apx/error.h"
#include "apx_es/cfg.h"
#include "apx_es/file.h"
#include "apx_es/file_map.h"
#include "apx_es/platform.h"
#include "apx_es/rmf_codec.h"
#include "apx_es/transport.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/** Command types queued inside apx_es_file_manager_t's static ring buffer. */
typedef enum apx_es_cmd_type_tag
{
  APX_ES_CMD_NONE = 0,     /**< Empty / unused command slot. */
  APX_ES_CMD_PUBLISH_FILE, /**< Publish a local virtual file to peer. */
  APX_ES_CMD_OPEN_FILE,    /**< Request peer to open a remote virtual file. */
  APX_ES_CMD_CLOSE_FILE,   /**< Request peer to close a remote virtual file. */
  APX_ES_CMD_REVOKE_FILE,  /**< Revoke a previously published local file. */
  APX_ES_CMD_WRITE_FILE,   /**< Transmit a byte range from a local virtual file. */
  APX_ES_CMD_ACK           /**< Transmit an RMFP ACK command. */
} apx_es_cmd_type_t;

/**
 * \brief Fixed-size command element stored in the caller-supplied cmd_queue_buf.
 *
 * Callers should allocate at least `cmd_queue_capacity * sizeof(apx_es_cmd_t)`
 * bytes for \ref apx_es_file_manager_config_t::cmd_queue_buf.
 */
typedef struct apx_es_cmd_tag
{
  uint8_t type;         /**< Command kind (apx_es_cmd_type_t). */
  uint32_t offset;      /**< File offset (WRITE_FILE) or target address (OPEN/CLOSE/REVOKE). */
  uint32_t length;      /**< Byte length for WRITE_FILE. */
  apx_es_file_t *file;  /**< Target local or remote virtual file pointer. */
} apx_es_cmd_t;

/** Callback invoked when the file manager detects a protocol, framing, or queue error. */
typedef void (*apx_es_error_cb)(void *arg, apx_error_t error_code);

/** Callback invoked when the peer sends an RMFP 1.1 NACK command. */
typedef void (*apx_es_nack_cb)(void *arg, uint32_t error_code, char const *name);

/** Callback invoked when the peer publishes a remote virtual file. */
typedef void (*apx_es_remote_file_published_cb)(void *arg, apx_es_rmf_file_info_t const *info);

/** Callback invoked when a matched remote virtual file is revoked by the peer. */
typedef void (*apx_es_remote_file_revoked_cb)(void *arg, apx_es_file_t *file);

/**
 * \brief Configuration and caller-owned buffers for apx_es_file_manager_create().
 */
typedef struct apx_es_file_manager_config_tag
{
  uint8_t *cmd_queue_buf;       /**< Caller-owned storage for cmd_queue_capacity * sizeof(apx_es_cmd_t) bytes. */
  uint16_t cmd_queue_capacity;  /**< Number of apx_es_cmd_t slots in cmd_queue_buf (must be > 0). */
  uint8_t *tx_buf;              /**< Caller-owned TX frame staging buffer (size >= RMF_HIGH_ADDR_SIZE + 1). */
  uint32_t tx_buf_size;         /**< Capacity of tx_buf in bytes. */
  uint8_t *rx_buf;              /**< Optional caller-owned RX reassembly buffer for fragmented messages. */
  uint32_t rx_buf_size;         /**< Capacity of rx_buf in bytes (0 if rx_buf is NULL). */
  apx_es_transport_t transport; /**< Transport send_avail / send vtable. */
  apx_es_lock_t lock;           /**< Optional critical section protecting command queue access. */
  void *cb_arg;                 /**< Opaque context pointer passed to file manager callbacks. */
  apx_es_error_cb on_error;     /**< Optional error callback. */
  apx_es_nack_cb on_nack;       /**< Optional RMFP 1.1 NACK callback. */
  apx_es_remote_file_published_cb on_remote_file_published; /**< Optional remote publish notification. */
  apx_es_remote_file_revoked_cb on_remote_file_revoked;     /**< Optional remote revoke notification. */
} apx_es_file_manager_config_t;

/**
 * \brief Zero-heap cooperative RMFP 1.0/1.1 embedded file manager.
 */
typedef struct apx_es_file_manager_tag
{
  adt_rbfs_t cmd_queue;                                   /**< Static FIFO queue of pending apx_es_cmd_t items. */
  apx_es_file_map_t local_map;                            /**< Local published virtual files. */
  apx_es_file_map_t remote_map;                           /**< Matched remote virtual files. */
  apx_es_file_t *requested_files[APX_ES_MAX_REQUESTED_FILES]; /**< Remote files awaiting publication by name. */
  uint16_t num_requested_files;                           /**< Count of entries in requested_files. */

  uint8_t *tx_buf;                                        /**< Caller-supplied TX frame buffer. */
  uint32_t tx_buf_size;                                   /**< Capacity of tx_buf in bytes. */
  uint8_t *rx_buf;                                        /**< Optional caller-supplied RX reassembly buffer. */
  uint32_t rx_buf_size;                                   /**< Capacity of rx_buf in bytes. */

  apx_es_transport_t transport;                           /**< Transport callbacks. */
  apx_es_lock_t lock;                                     /**< Optional critical-section lock for cmd_queue. */

  void *cb_arg;                                           /**< Opaque callback context. */
  apx_es_error_cb on_error;                               /**< Optional error callback. */
  apx_es_nack_cb on_nack;                                 /**< Optional NACK callback. */
  apx_es_remote_file_published_cb on_remote_file_published; /**< Optional remote publish callback. */
  apx_es_remote_file_revoked_cb on_remote_file_revoked;   /**< Optional remote revoke callback. */

  /* Active incremental TX state (for both commands and file writes) */
  uint8_t cmd_encode_buf[APX_ES_MAX_CMD_BUF_SIZE];        /**< Staging buffer for outgoing RMFP command payloads. */
  bool tx_active;                                         /**< True when a multi-chunk or pending TX is in flight. */
  bool tx_is_cmd;                                         /**< True if active TX reads from cmd_encode_buf. */
  uint32_t tx_base_addr;                                  /**< Starting RMFP address of current TX transfer. */
  uint32_t tx_file_offset;                                /**< Starting byte offset inside tx_file (data writes). */
  uint32_t tx_total_len;                                  /**< Total payload length of active TX transfer. */
  uint32_t tx_offset;                                     /**< Bytes already transmitted in active TX transfer. */
  apx_es_file_t *tx_file;                                 /**< Local file pointer when !tx_is_cmd. */

  /* Active fragmented RX reassembly state */
  bool rx_active;                                         /**< True while reassembling a more_bit sequence. */
  uint32_t rx_start_addr;                                 /**< RMFP start address of active RX sequence. */
  uint32_t rx_len;                                        /**< Accumulated payload bytes in rx_buf. */

  bool is_connected;                                      /**< True while transport session is connected. */
  bool ack_received;                                      /**< True once peer ACK command has been observed. */
  apx_error_t last_error;                                 /**< Most recent recorded error code. */
} apx_es_file_manager_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes an embedded file manager using caller-owned buffers.
 *
 * \param self File manager instance.
 * \param cfg Configuration and static buffer pointers.
 * \return APX_NO_ERROR or APX_INVALID_ARGUMENT_ERROR.
 */
apx_error_t apx_es_file_manager_create(apx_es_file_manager_t *self, apx_es_file_manager_config_t const *cfg);

/**
 * \brief Replaces the transport vtable on an initialized file manager.
 */
void apx_es_file_manager_set_transport(apx_es_file_manager_t *self, apx_es_transport_t const *transport);

/**
 * \brief Attaches a local virtual file (e.g. `.apx`, `.out`).
 *
 * If the file manager is already connected, immediately enqueues a publish
 * command for the new file.
 */
apx_error_t apx_es_file_manager_attach_local_file(apx_es_file_manager_t *self, apx_es_file_t *file);

/**
 * \brief Registers interest in a remote virtual file by name (e.g. `.in`, `.cout`, `.cin`).
 *
 * When the peer publishes a file with matching name, the file manager binds
 * its remote address, opens it, and dispatches subsequent writes to it.
 */
apx_error_t apx_es_file_manager_request_remote_file(apx_es_file_manager_t *self, apx_es_file_t *file);

/**
 * \brief Queues transmission of a dirty byte range of an open local file.
 *
 * Thread-safe when a lock is configured in \ref apx_es_file_manager_config_t.
 * If the session is disconnected or the local file has not yet been opened by
 * the peer, returns APX_NO_ERROR without queuing (full contents are sent upon
 * peer OPEN_FILE).
 */
apx_error_t apx_es_file_manager_write_local_file(
  apx_es_file_manager_t *self, apx_es_file_t *file, uint32_t offset, uint32_t len);

/**
 * \brief Notifies the file manager that the transport session has connected.
 *
 * Enqueues publish commands for all attached local files.
 */
apx_error_t apx_es_file_manager_on_connected(apx_es_file_manager_t *self);

/**
 * \brief Notifies the file manager that the transport session has disconnected.
 *
 * Resets in-flight TX/RX state, clears pending commands, closes local and
 * remote files (invoking close callbacks), and moves matched remote files back
 * to the pending request list for clean reconnection.
 */
void apx_es_file_manager_on_disconnected(apx_es_file_manager_t *self);

/**
 * \brief Processes one complete incoming RMFP message frame (address header + payload).
 *
 * Never aborts on malformed wire input; reports protocol or buffer errors via
 * return value, last_error, and optional on_error callback.
 */
apx_error_t apx_es_file_manager_on_message(apx_es_file_manager_t *self, uint8_t const *msg_data, uint32_t msg_len);

/**
 * \brief Cooperative non-blocking transmit pump.
 *
 * Drains queued commands and incremental TX fragments until either all pending
 * work completes or transport send_avail() indicates temporary backpressure.
 *
 * \param self File manager instance.
 * \return Number of RMFP frames transmitted during this call.
 */
uint32_t apx_es_file_manager_run(apx_es_file_manager_t *self);

/**
 * \brief Returns true if any queued commands or partial TX fragments remain.
 */
bool apx_es_file_manager_has_pending_tx(apx_es_file_manager_t *self);

/**
 * \brief Returns the most recent recorded error code.
 */
apx_error_t apx_es_file_manager_last_error(apx_es_file_manager_t const *self);

/**
 * \brief Clears the recorded last_error back to APX_NO_ERROR.
 */
void apx_es_file_manager_clear_error(apx_es_file_manager_t *self);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_FILE_MANAGER_H
