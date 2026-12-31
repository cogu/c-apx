/*****************************************************************************
 * \file      mock_transport.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Deterministic mock transport for APX-ES unit tests
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "mock_transport.h"
#include "apx_es/rmf_codec.h"
#include <stddef.h>
#include <string.h>

static uint32_t on_send_avail(void *arg)
{
  mock_transport_t const *self = (mock_transport_t const *)arg;
  return (self != NULL) ? self->avail : 0u;
}

static apx_error_t on_send(void *arg, uint8_t const *data, uint32_t len)
{
  mock_transport_t *self = (mock_transport_t *)arg;

  if ((self == NULL) || (data == NULL) || (len == 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (self->forced_error != APX_NO_ERROR)
  {
    apx_error_t const err = self->forced_error;
    self->forced_error = APX_NO_ERROR;
    return err;
  }
  if (self->busy_fail_count > 0u)
  {
    self->busy_fail_count--;
    return APX_BUSY_ERROR;
  }
  if ((len > self->avail) || (len > self->mtu) || (len > MOCK_MAX_FRAME_LEN))
  {
    return APX_BUFFER_FULL_ERROR;
  }
  if (self->frame_count >= MOCK_MAX_FRAMES)
  {
    return APX_BUFFER_FULL_ERROR;
  }

  memcpy(self->frames[self->frame_count].data, data, (size_t)len);
  self->frames[self->frame_count].len = len;
  self->frame_count++;
  return APX_NO_ERROR;
}

void mock_transport_init(mock_transport_t *self, uint32_t mtu)
{
  if (self != NULL)
  {
    memset(self, 0, sizeof(*self));
    self->mtu = mtu;
    self->avail = mtu;
    self->forced_error = APX_NO_ERROR;
  }
}

void mock_transport_reset(mock_transport_t *self)
{
  if (self != NULL)
  {
    uint32_t const mtu = self->mtu;
    mock_transport_init(self, mtu);
  }
}

void mock_transport_set_avail(mock_transport_t *self, uint32_t avail)
{
  if (self != NULL)
  {
    self->avail = avail;
  }
}

apx_es_transport_t mock_transport_interface(mock_transport_t *self)
{
  apx_es_transport_t t;
  t.arg = self;
  t.send_avail = on_send_avail;
  t.send = on_send;
  return t;
}

bool mock_transport_pop_reassembled(mock_transport_t *self, uint32_t *out_addr, uint8_t *out_payload, uint32_t out_cap,
  uint32_t *out_len, uint32_t *out_chunk_count)
{
  uint32_t start_addr = RMF_INVALID_ADDRESS;
  uint32_t total = 0u;
  uint32_t chunks = 0u;

  if ((self == NULL) || (out_addr == NULL) || (out_payload == NULL) || (out_len == NULL))
  {
    return false;
  }

  while (self->read_cursor < self->frame_count)
  {
    mock_frame_t const *f = &self->frames[self->read_cursor++];
    uint32_t addr = RMF_INVALID_ADDRESS;
    bool more = false;
    apx_size_t const hdr_len = apx_es_rmf_address_decode(f->data, f->data + f->len, &addr, &more);
    uint32_t payload_len;

    if (hdr_len == 0u)
    {
      return false;
    }
    payload_len = f->len - hdr_len;

    if (chunks == 0u)
    {
      start_addr = addr;
    }
    else if ((start_addr + total) != addr)
    {
      return false;
    }

    if (payload_len > (out_cap - total))
    {
      return false;
    }
    if (payload_len > 0u)
    {
      memcpy(out_payload + total, f->data + hdr_len, (size_t)payload_len);
      total += payload_len;
    }
    chunks++;

    if (!more)
    {
      *out_addr = start_addr;
      *out_len = total;
      if (out_chunk_count != NULL)
      {
        *out_chunk_count = chunks;
      }
      return true;
    }
  }

  return false;
}
