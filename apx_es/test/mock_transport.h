/*****************************************************************************
 * \file      mock_transport.h
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Deterministic mock transport for APX-ES unit tests
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef MOCK_TRANSPORT_H
#define MOCK_TRANSPORT_H

#include "apx_es/transport.h"
#include <stdbool.h>
#include <stdint.h>

#define MOCK_MAX_FRAMES 128u
#define MOCK_MAX_FRAME_LEN 1024u

typedef struct mock_frame_tag
{
  uint8_t data[MOCK_MAX_FRAME_LEN];
  uint32_t len;
} mock_frame_t;

typedef struct mock_transport_tag
{
  uint32_t mtu;
  uint32_t avail;
  uint32_t busy_fail_count;
  apx_error_t forced_error;
  uint32_t frame_count;
  uint32_t read_cursor;
  mock_frame_t frames[MOCK_MAX_FRAMES];
} mock_transport_t;

void mock_transport_init(mock_transport_t *self, uint32_t mtu);
void mock_transport_reset(mock_transport_t *self);
void mock_transport_set_avail(mock_transport_t *self, uint32_t avail);
apx_es_transport_t mock_transport_interface(mock_transport_t *self);

/**
 * Reassembles the next complete RMFP message (1 or more frames with more_bit)
 * from the captured frames starting at read_cursor.
 * Returns true if a complete valid message was reassembled.
 */
bool mock_transport_pop_reassembled(mock_transport_t *self, uint32_t *out_addr, uint8_t *out_payload, uint32_t out_cap,
  uint32_t *out_len, uint32_t *out_chunk_count);

#endif // MOCK_TRANSPORT_H
