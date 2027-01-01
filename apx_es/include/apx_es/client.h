/*****************************************************************************
 * \file      client.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap dual-mode APX-ES client runtime
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_CLIENT_H
#define APX_ES_CLIENT_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_byte_ringbuf.h"
#include "apx/error.h"
#include "apx/remotefile.h"
#include "apx/static_node.h"
#include "apx_es/cfg.h"
#include "apx_es/file_manager.h"
#include "apx_es/node.h"
#include "apx_es/platform.h"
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

/** Framing mode used between apx_es_client_t and the underlying transport. */
typedef enum apx_es_framing_mode_tag
{
  /** Byte-stream mode with NumHeader16 framing (default MCU framing: Message-Size: 16). */
  APX_ES_FRAMING_NUMHEADER16 = 0,
  /** Byte-stream mode with NumHeader32 framing (Message-Size: 32). */
  APX_ES_FRAMING_NUMHEADER32 = 1,
  /** Message-framed mode (e.g. bifrost-ipc where IPC channel owns NumHeader16 framing). */
  APX_ES_FRAMING_MESSAGE = 2
} apx_es_framing_mode_t;

/** Client session lifecycle state. */
typedef enum apx_es_client_state_tag
{
  APX_ES_CLIENT_STATE_DISCONNECTED = 0,    /**< Transport link is closed. */
  APX_ES_CLIENT_STATE_WAIT_GREETING_TX,    /**< Waiting for TX space to send RMFP greeting. */
  APX_ES_CLIENT_STATE_WAIT_GREETING_ACK,   /**< Greeting sent; awaiting server ACK / ACCEPT_HEADER. */
  APX_ES_CLIENT_STATE_CONNECTED            /**< Handshake complete; normal RMFP session active. */
} apx_es_client_state_t;

/** Callback invoked when the server accepts the client's RMFP greeting. */
typedef void (*apx_es_client_connected_cb)(void *arg, uint32_t connection_id);

/** Callback invoked when the client session disconnects. */
typedef void (*apx_es_client_disconnected_cb)(void *arg);

/**
 * \brief Caller-supplied configuration and static buffers for apx_es_client_create().
 */
typedef struct apx_es_client_config_tag
{
  uint8_t *cmd_queue_buf; /**< Command queue storage (cmd_queue_capacity * sizeof(apx_es_cmd_t)). */
  uint8_t *tx_buf; /**< TX frame buffer (includes NumHeader prefix in stream modes). */
  uint8_t *rx_buf; /**< Optional file_manager RX reassembly buffer for more_bit frames. */
  uint8_t *stream_rx_buf; /**< Byte ring-buffer storage for NUMHEADER16/32 modes (NULL in MESSAGE mode). */
  uint8_t *stream_frame_buf; /**< Single-frame decode buffer for NUMHEADER16/32 modes (NULL in MESSAGE mode). */
  void *cb_arg; /**< Opaque context pointer passed to client callbacks. */
  apx_es_client_connected_cb on_connected; /**< Optional connected notification callback. */
  apx_es_client_disconnected_cb on_disconnected; /**< Optional disconnected notification callback. */
  apx_es_error_cb on_error; /**< Optional error callback. */
  apx_es_nack_cb on_nack; /**< Optional RMFP 1.1 NACK callback. */
  apx_es_transport_t transport; /**< Transport send_avail / send vtable. */
  apx_es_lock_t lock; /**< Optional critical-section lock protecting queue & port buffers. */
  uint32_t tx_buf_size; /**< Capacity of tx_buf in bytes. */
  uint32_t rx_buf_size; /**< Capacity of rx_buf in bytes. */
  uint32_t stream_rx_buf_size; /**< Capacity of stream_rx_buf in bytes. */
  uint32_t stream_frame_buf_size; /**< Capacity of stream_frame_buf in bytes. */
  uint16_t cmd_queue_capacity; /**< Number of apx_es_cmd_t slots in cmd_queue_buf. */
  apx_es_framing_mode_t framing_mode; /**< APX_ES_FRAMING_NUMHEADER16 (default), NUMHEADER32, or MESSAGE. */
  rmf_version_id_t protocol_version; /**< RMF_PROTOCOL_VERSION_ID_1_1 (default if 0) or RMF_PROTOCOL_VERSION_ID_1_0. */
} apx_es_client_config_t;

/**
 * \brief Self-contained zero-heap APX-ES client instance (one per IPC channel / socket).
 */
typedef struct apx_es_client_tag
{
  apx_es_file_manager_t file_manager; /**< Embedded cooperative RMFP file manager. */
  adt_byte_ringbuf_t stream_rx_rb; /**< Circular byte stream buffer (used in NUMHEADER16/32 modes). */
  apx_es_transport_t user_transport; /**< Integrator-provided transport vtable. */
  apx_es_lock_t lock; /**< Optional critical-section lock shared with nodes & file_manager. */
  apx_es_node_t *nodes[APX_ES_MAX_NODES]; /**< Attached static nodes (non-owning). */
  apx_es_node_t *pending_node; /**< Next node slot bound via apx_es_client_bind_node_storage(). */
  uint8_t *tx_buf; /**< Full caller-supplied TX buffer (starts at NumHeader prefix). */
  uint8_t *fm_tx_buf; /**< Sub-slice of tx_buf passed to file_manager (tx_buf + nh_max_size). */
  uint8_t *stream_frame_buf; /**< Single-frame extraction buffer for byte-stream RX. */
  void *cb_arg; /**< Opaque callback user context. */
  apx_es_client_connected_cb on_connected; /**< Optional connected callback. */
  apx_es_client_disconnected_cb on_disconnected; /**< Optional disconnected callback. */
  apx_es_error_cb on_error; /**< Optional error callback. */
  apx_es_nack_cb on_nack; /**< Optional NACK callback. */
  apx_es_node_buffers_t pending_buffers; /**< Buffers bound for the next ApxNode_Attach_*() call. */
  uint32_t tx_buf_size; /**< Full capacity of tx_buf in bytes. */
  uint32_t stream_frame_buf_size; /**< Capacity of stream_frame_buf in bytes. */
  uint32_t connection_id; /**< Server-assigned connection ID (from RMFP 1.1 ACCEPT_HEADER). */
  uint32_t greeting_len; /**< Encoded greeting payload length in bytes. */
  uint16_t num_nodes; /**< Number of attached static nodes. */
  apx_es_framing_mode_t framing_mode; /**< Active framing mode. */
  apx_es_client_state_t state; /**< Current session lifecycle state. */
  rmf_version_id_t protocol_version; /**< Active RMFP protocol version (1.0 or 1.1). */
  uint8_t nh_max_size; /**< Max NumHeader bytes reserved at front of tx_buf (0, 2, or 4). */
  bool has_pending_node; /**< True if bind_node_storage() has primed a slot. */
  uint8_t greeting_buf[40]; /**< Pre-formatted RMFP greeting text (without NumHeader). */
} apx_es_client_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes a zero-heap APX-ES client instance.
 */
apx_error_t apx_es_client_create(apx_es_client_t *self, apx_es_client_config_t const *cfg);

/**
 * \brief Primes static storage for the next ApxNode_Attach_<Name>() call.
 *
 * Call this immediately before invoking a generated
 * `ApxNode_Attach_<Name>((struct apx_client_tag *)&client)` function.
 */
apx_error_t apx_es_client_bind_node_storage(
  apx_es_client_t *self, apx_es_node_t *node_slot, apx_es_node_buffers_t const *buffers);

/**
 * \brief Notifies the client that the underlying transport / IPC channel opened.
 *
 * Formats and transmits (or queues) the RMFP greeting header.
 */
apx_error_t apx_es_client_on_open(apx_es_client_t *self);

/**
 * \brief Notifies the client that the underlying transport / IPC channel closed.
 *
 * Resets greeting/stream/file_manager state and notifies attached nodes (zeroing
 * `.cin`/`.cout` connection counts).
 */
void apx_es_client_on_close(apx_es_client_t *self);

/**
 * \brief Feeds one complete RMFP message (address header + payload) in MESSAGE
 *        framing mode (e.g. bifrost-ipc channel callback).
 */
apx_error_t apx_es_client_on_message(apx_es_client_t *self, uint8_t const *msg_data, uint32_t msg_len);

/**
 * \brief Feeds raw received bytes in NUMHEADER16 or NUMHEADER32 byte-stream mode
 *        (e.g. TCP/UNIX socket or UART/SPI byte stream).
 */
apx_error_t apx_es_client_on_rx_bytes(apx_es_client_t *self, uint8_t const *bytes, uint32_t len);

/**
 * \brief Cooperative non-blocking transmit pump (call from superloop / MainFunction).
 *
 * Retries greeting transmission if backpressured, then drains queued RMFP
 * commands and fragments via apx_es_file_manager_run().
 *
 * \return Number of frames transmitted during this call.
 */
uint32_t apx_es_client_run(apx_es_client_t *self);

/**
 * \brief Returns true if the RMFP greeting has been accepted and the session is active.
 */
bool apx_es_client_is_connected(apx_es_client_t const *self);

/**
 * \brief Returns the current client lifecycle state.
 */
apx_es_client_state_t apx_es_client_get_state(apx_es_client_t const *self);

/**
 * \brief Returns the server-assigned connection ID (APX_INVALID_CONNECTION_ID if unset).
 */
uint32_t apx_es_client_get_connection_id(apx_es_client_t const *self);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_CLIENT_H
