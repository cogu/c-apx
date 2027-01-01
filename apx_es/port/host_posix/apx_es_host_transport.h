/*****************************************************************************
 * \file      apx_es_host_transport.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     msocket-backed POSIX host transport adapter for APX-ES
 *
 * Bridges msocket's background I/O thread to APX-ES's cooperative single-task
 * superloop via a mutex/condvar-protected circular byte ring buffer.
 * Supports UNIX domain sockets and TCP ("host:port"), plus an optional MTU
 * throttle to simulate small MCU / SPI frame budgets against live apx-server.
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_HOST_TRANSPORT_H
#define APX_ES_HOST_TRANSPORT_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_byte_ringbuf.h"
#include "apx/error.h"
#include "apx_es/client.h"
#include "apx_es/transport.h"
#include "msocket.h"
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/** Default RX ring buffer capacity for host simulation bridge (bytes). */
#define APX_ES_HOST_RX_RB_CAPACITY 65536u
/** Default reported TX MTU when no explicit throttle is requested (bytes). */
#define APX_ES_HOST_DEFAULT_MTU 4096u

/**
 * \brief msocket-backed POSIX transport bridge for apx_es_client_t.
 */
typedef struct apx_es_host_transport_tag
{
  msocket_t *sock; /**< Owned msocket client instance (NULL when closed). */
  pthread_mutex_t mutex; /**< Protects rx_rb and pending lifecycle event flags. */
  pthread_cond_t cond; /**< Wakes the superloop thread on RX or link events. */
  adt_byte_ringbuf_t rx_rb; /**< Incoming raw bytes staged by msocket I/O thread. */
  uint32_t mtu_cap; /**< Max bytes reported by send_avail() (0 -> default). */
  bool evt_opened; /**< Set by msocket stream_connected callback. */
  bool evt_closed; /**< Set by msocket stream_disconnected callback. */
  bool link_up; /**< True while socket is connected from superloop perspective. */
  uint8_t rx_rb_storage[APX_ES_HOST_RX_RB_CAPACITY]; /**< Backing storage for rx_rb. */
} apx_es_host_transport_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Initializes the host transport bridge.
 *
 * \param self Caller-owned transport instance.
 * \param mtu_cap Optional TX MTU cap in bytes (e.g. 32 for fragmentation tests, 0 for default 4096).
 * \return APX_NO_ERROR or an error code.
 */
apx_error_t apx_es_host_transport_create(apx_es_host_transport_t *self, uint32_t mtu_cap);

/**
 * \brief Closes any active socket and destroys synchronization primitives.
 */
void apx_es_host_transport_destroy(apx_es_host_transport_t *self);

/**
 * \brief Returns the apx_es_transport_t vtable bound to \p self.
 */
apx_es_transport_t apx_es_host_transport_interface(apx_es_host_transport_t *self);

/**
 * \brief Connects to a UNIX socket path or "host:port" TCP endpoint.
 */
apx_error_t apx_es_host_transport_connect(apx_es_host_transport_t *self, char const *endpoint);

/**
 * \brief Closes the current socket connection (safe to call repeatedly).
 */
void apx_es_host_transport_close(apx_es_host_transport_t *self);

/**
 * \brief Returns true if the underlying socket link is currently up.
 */
bool apx_es_host_transport_is_link_up(apx_es_host_transport_t *self);

/**
 * \brief Pumps one superloop iteration: drains open/rx/close events into
 *        \p client, runs apx_es_client_run(), and waits up to \p wait_ms if idle.
 */
apx_error_t apx_es_host_transport_poll(apx_es_host_transport_t *self, apx_es_client_t *client, uint32_t wait_ms);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_HOST_TRANSPORT_H
