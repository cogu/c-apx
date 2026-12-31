/*****************************************************************************
 * \file      transport.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     APX-ES transport vtable interface
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_TRANSPORT_H
#define APX_ES_TRANSPORT_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Queries the maximum RMFP message payload size currently accepted for TX.
 *
 * Implementations that add their own framing header (such as NumHeader16 in a
 * multiplexed SPI IPC channel) should subtract that header overhead from the
 * returned value.
 *
 * \param arg Opaque transport context pointer.
 * \return Available TX byte capacity (0 if backpressured / full).
 */
typedef uint32_t (*apx_es_transport_send_avail_fn)(void *arg);

/**
 * \brief Transmits one complete RMFP message frame (address header + payload).
 *
 * \param arg Opaque transport context pointer.
 * \param data Pointer to the encoded RMFP message bytes.
 * \param len Length of \p data in bytes.
 * \return APX_NO_ERROR on success, APX_BUSY_ERROR / APX_BUFFER_FULL_ERROR for
 *         temporary backpressure, or another apx_error_t on fatal error.
 */
typedef apx_error_t (*apx_es_transport_send_fn)(void *arg, uint8_t const *data, uint32_t len);

/**
 * \brief Transport callback table supplied by the integrator or IPC channel.
 */
typedef struct apx_es_transport_tag
{
  void *arg;                                 /**< Opaque transport context. */
  apx_es_transport_send_avail_fn send_avail; /**< Query available TX bytes. */
  apx_es_transport_send_fn send;             /**< Transmit one RMFP message. */
} apx_es_transport_t;

#ifdef __cplusplus
}
#endif

#endif // APX_ES_TRANSPORT_H
