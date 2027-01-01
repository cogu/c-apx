/*****************************************************************************
 * \file      client.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap dual-mode APX-ES client runtime
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/client.h"
#include "apx/numheader.h"
#include "apx_es/rmf_codec.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define GREETING_1_1_NH16 "RMFP/1.1\nMessage-Size: 16\n\n"
#define GREETING_1_1_NH32 "RMFP/1.1\nMessage-Size: 32\n\n"
#define GREETING_1_0_NH16 "RMFP/1.0\nNumHeader-Format: 16\n\n"
#define GREETING_1_0_NH32 "RMFP/1.0\nNumHeader-Format: 32\n\n"

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void notify_error(apx_es_client_t *self, apx_error_t err);
static uint32_t framed_send_avail(void *arg);
static apx_error_t framed_send(void *arg, uint8_t const *data, uint32_t len);
static apx_error_t try_send_greeting(apx_es_client_t *self, bool *sent);
static apx_error_t handle_greeting_response(apx_es_client_t *self, uint8_t const *msg_data, uint32_t msg_len);
static apx_error_t drain_stream_rx(apx_es_client_t *self);
static void prepare_greeting(apx_es_client_t *self);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_es_client_create(apx_es_client_t *self, apx_es_client_config_t const *cfg)
{
  apx_es_file_manager_config_t fm_cfg;
  apx_error_t rc;
  uint8_t nh_max;

  if ((self == NULL) || (cfg == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  switch (cfg->framing_mode)
  {
  case APX_ES_FRAMING_NUMHEADER16:
    nh_max = (uint8_t)NUMHEADER16_LONG_SIZE;
    break;
  case APX_ES_FRAMING_NUMHEADER32:
    nh_max = (uint8_t)NUMHEADER32_LONG_SIZE;
    break;
  case APX_ES_FRAMING_MESSAGE:
    nh_max = 0u;
    break;
  default:
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if ((cfg->tx_buf == NULL) || (cfg->tx_buf_size < ((uint32_t)nh_max + RMF_HIGH_ADDR_SIZE + 1u)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if (nh_max > 0u)
  {
    if ((cfg->stream_rx_buf == NULL) || (cfg->stream_rx_buf_size < ((uint32_t)nh_max + 8u)) ||
      (cfg->stream_frame_buf == NULL) || (cfg->stream_frame_buf_size < 8u))
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
  }

  memset(self, 0, sizeof(*self));
  self->user_transport = cfg->transport;
  self->lock = cfg->lock;
  self->tx_buf = cfg->tx_buf;
  self->tx_buf_size = cfg->tx_buf_size;
  self->fm_tx_buf = cfg->tx_buf + nh_max;
  self->stream_frame_buf = cfg->stream_frame_buf;
  self->stream_frame_buf_size = cfg->stream_frame_buf_size;
  self->cb_arg = cfg->cb_arg;
  self->on_connected = cfg->on_connected;
  self->on_disconnected = cfg->on_disconnected;
  self->on_error = cfg->on_error;
  self->on_nack = cfg->on_nack;
  self->framing_mode = cfg->framing_mode;
  self->protocol_version =
    (cfg->protocol_version == RMF_PROTOCOL_VERSION_ID_NONE) ? RMF_PROTOCOL_VERSION_ID_1_1 : cfg->protocol_version;
  self->nh_max_size = nh_max;
  self->state = APX_ES_CLIENT_STATE_DISCONNECTED;
  self->connection_id = APX_INVALID_CONNECTION_ID;

  if (nh_max > 0u)
  {
    adt_error_t const rb_rc =
      adt_byte_ringbuf_create(&self->stream_rx_rb, cfg->stream_rx_buf, cfg->stream_rx_buf_size, NULL, NULL, NULL);
    if (rb_rc != ADT_NO_ERROR)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
  }

  prepare_greeting(self);

  memset(&fm_cfg, 0, sizeof(fm_cfg));
  fm_cfg.cmd_queue_buf = cfg->cmd_queue_buf;
  fm_cfg.cmd_queue_capacity = cfg->cmd_queue_capacity;
  fm_cfg.tx_buf = self->fm_tx_buf;
  fm_cfg.tx_buf_size = cfg->tx_buf_size - (uint32_t)nh_max;
  fm_cfg.rx_buf = cfg->rx_buf;
  fm_cfg.rx_buf_size = cfg->rx_buf_size;
  fm_cfg.lock = cfg->lock;
  fm_cfg.cb_arg = cfg->cb_arg;
  fm_cfg.on_error = cfg->on_error;
  fm_cfg.on_nack = cfg->on_nack;

  if (nh_max > 0u)
  {
    fm_cfg.transport.arg = self;
    fm_cfg.transport.send_avail = framed_send_avail;
    fm_cfg.transport.send = framed_send;
  }
  else
  {
    fm_cfg.transport = cfg->transport;
  }

  rc = apx_es_file_manager_create(&self->file_manager, &fm_cfg);
  return rc;
}

apx_error_t apx_es_client_bind_node_storage(
  apx_es_client_t *self, apx_es_node_t *node_slot, apx_es_node_buffers_t const *buffers)
{
  if ((self == NULL) || (node_slot == NULL) || (buffers == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (self->num_nodes >= APX_ES_MAX_NODES)
  {
    return APX_TOO_MANY_NODES_ERROR;
  }
  self->pending_node = node_slot;
  self->pending_buffers = *buffers;
  self->has_pending_node = true;
  return APX_NO_ERROR;
}

apx_error_t apx_client_attach_static_node(struct apx_client_tag *client_arg, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, struct apx_node_instance_tag **out_node)
{
  apx_es_client_t *self = (apx_es_client_t *)client_arg;
  apx_es_node_t *node;
  apx_es_node_buffers_t buffers;
  apx_error_t rc;

  if ((self == NULL) || (desc == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (!self->has_pending_node || (self->pending_node == NULL))
  {
    return APX_INVALID_STATE_ERROR;
  }
  if (self->num_nodes >= APX_ES_MAX_NODES)
  {
    return APX_TOO_MANY_NODES_ERROR;
  }

  node = self->pending_node;
  buffers = self->pending_buffers;
  self->pending_node = NULL;
  self->has_pending_node = false;

  rc = apx_es_node_init(node, desc, handlers, &buffers, &self->file_manager, &self->lock);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  rc = apx_es_node_attach_files(node, &self->file_manager);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  self->nodes[self->num_nodes++] = node;
  if (self->state == APX_ES_CLIENT_STATE_CONNECTED)
  {
    apx_es_node_on_connected(node);
  }

  if (out_node != NULL)
  {
    *out_node = (struct apx_node_instance_tag *)node;
  }
  return APX_NO_ERROR;
}

apx_error_t apx_es_client_on_open(apx_es_client_t *self)
{
  bool sent = false;

  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if (self->nh_max_size > 0u)
  {
    (void)adt_byte_ringbuf_clear(&self->stream_rx_rb);
  }
  self->connection_id = APX_INVALID_CONNECTION_ID;
  self->state = APX_ES_CLIENT_STATE_WAIT_GREETING_TX;

  return try_send_greeting(self, &sent);
}

void apx_es_client_on_close(apx_es_client_t *self)
{
  uint16_t i;
  bool was_active;

  if (self == NULL)
  {
    return;
  }

  was_active = (self->state != APX_ES_CLIENT_STATE_DISCONNECTED);
  self->state = APX_ES_CLIENT_STATE_DISCONNECTED;
  self->connection_id = APX_INVALID_CONNECTION_ID;

  if (self->nh_max_size > 0u)
  {
    (void)adt_byte_ringbuf_clear(&self->stream_rx_rb);
  }

  apx_es_file_manager_on_disconnected(&self->file_manager);

  for (i = 0u; i < self->num_nodes; i++)
  {
    apx_es_node_on_disconnected(self->nodes[i]);
  }

  if (was_active && (self->on_disconnected != NULL))
  {
    self->on_disconnected(self->cb_arg);
  }
}

apx_error_t apx_es_client_on_message(apx_es_client_t *self, uint8_t const *msg_data, uint32_t msg_len)
{
  if ((self == NULL) || ((msg_len > 0u) && (msg_data == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if (self->state == APX_ES_CLIENT_STATE_WAIT_GREETING_ACK)
  {
    return handle_greeting_response(self, msg_data, msg_len);
  }
  if (self->state == APX_ES_CLIENT_STATE_CONNECTED)
  {
    return apx_es_file_manager_on_message(&self->file_manager, msg_data, msg_len);
  }

  return APX_INVALID_STATE_ERROR;
}

apx_error_t apx_es_client_on_rx_bytes(apx_es_client_t *self, uint8_t const *bytes, uint32_t len)
{
  uint32_t offset = 0u;

  if ((self == NULL) || ((len > 0u) && (bytes == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (self->nh_max_size == 0u)
  {
    return APX_INVALID_STATE_ERROR;
  }

  while (offset < len)
  {
    uint32_t const avail = adt_byte_ringbuf_write_avail(&self->stream_rx_rb);
    uint32_t chunk;
    apx_error_t rc;

    if (avail == 0u)
    {
      rc = drain_stream_rx(self);
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
      if (adt_byte_ringbuf_write_avail(&self->stream_rx_rb) == 0u)
      {
        notify_error(self, APX_BUFFER_FULL_ERROR);
        return APX_BUFFER_FULL_ERROR;
      }
      continue;
    }

    chunk = ((len - offset) < avail) ? (len - offset) : avail;
    if (adt_byte_ringbuf_write(&self->stream_rx_rb, bytes + offset, chunk) != ADT_NO_ERROR)
    {
      notify_error(self, APX_BUFFER_FULL_ERROR);
      return APX_BUFFER_FULL_ERROR;
    }
    offset += chunk;

    rc = drain_stream_rx(self);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }

  return APX_NO_ERROR;
}

uint32_t apx_es_client_run(apx_es_client_t *self)
{
  uint32_t sent_frames = 0u;

  if (self == NULL)
  {
    return 0u;
  }

  if (self->state == APX_ES_CLIENT_STATE_WAIT_GREETING_TX)
  {
    bool sent = false;
    (void)try_send_greeting(self, &sent);
    if (sent)
    {
      sent_frames++;
    }
    return sent_frames;
  }

  if (self->state == APX_ES_CLIENT_STATE_CONNECTED)
  {
    sent_frames += apx_es_file_manager_run(&self->file_manager);
  }

  return sent_frames;
}

bool apx_es_client_is_connected(apx_es_client_t const *self)
{
  if (self == NULL)
  {
    return false;
  }
  return self->state == APX_ES_CLIENT_STATE_CONNECTED;
}

apx_es_client_state_t apx_es_client_get_state(apx_es_client_t const *self)
{
  if (self == NULL)
  {
    return APX_ES_CLIENT_STATE_DISCONNECTED;
  }
  return self->state;
}

uint32_t apx_es_client_get_connection_id(apx_es_client_t const *self)
{
  if (self == NULL)
  {
    return APX_INVALID_CONNECTION_ID;
  }
  return self->connection_id;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void notify_error(apx_es_client_t *self, apx_error_t err)
{
  if (self->on_error != NULL)
  {
    self->on_error(self->cb_arg, err);
  }
}

static uint32_t framed_send_avail(void *arg)
{
  apx_es_client_t *self = (apx_es_client_t *)arg;
  uint32_t raw_avail;
  uint32_t max_payload;

  if ((self == NULL) || (self->user_transport.send_avail == NULL))
  {
    return 0u;
  }
  raw_avail = self->user_transport.send_avail(self->user_transport.arg);
  if (raw_avail <= (uint32_t)self->nh_max_size)
  {
    return 0u;
  }
  max_payload = raw_avail - (uint32_t)self->nh_max_size;
  if ((self->framing_mode == APX_ES_FRAMING_NUMHEADER16) && (max_payload > NUMHEADER16_MAX_NUM_LONG))
  {
    max_payload = NUMHEADER16_MAX_NUM_LONG;
  }
  return max_payload;
}

static apx_error_t framed_send(void *arg, uint8_t const *data, uint32_t len)
{
  apx_es_client_t *self = (apx_es_client_t *)arg;
  uint8_t nh[NUMHEADER32_LONG_SIZE];
  int32_t nh_len;
  uint8_t *frame_start;

  if ((self == NULL) || (self->user_transport.send == NULL) || (data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  if (self->framing_mode == APX_ES_FRAMING_NUMHEADER16)
  {
    if (len > NUMHEADER16_MAX_NUM_LONG)
    {
      return APX_MSG_TOO_LARGE_ERROR;
    }
    nh_len = numheader_encode16(nh, (int32_t)sizeof(nh), (uint16_t)len);
  }
  else
  {
    nh_len = numheader_encode32(nh, (int32_t)sizeof(nh), len);
  }

  if ((nh_len <= 0) || ((uint32_t)nh_len > (uint32_t)self->nh_max_size))
  {
    return APX_MSG_TOO_LARGE_ERROR;
  }

  /* Zero-copy in-place prefix when file_manager passes its reserved fm_tx_buf */
  if (data == self->fm_tx_buf)
  {
    frame_start = self->fm_tx_buf - (uint32_t)nh_len;
    memcpy(frame_start, nh, (size_t)nh_len);
    return self->user_transport.send(self->user_transport.arg, frame_start, (uint32_t)nh_len + len);
  }

  if (((uint32_t)nh_len + len) > self->tx_buf_size)
  {
    return APX_MSG_TOO_LARGE_ERROR;
  }
  memcpy(self->tx_buf, nh, (size_t)nh_len);
  memcpy(self->tx_buf + (uint32_t)nh_len, data, (size_t)len);
  return self->user_transport.send(self->user_transport.arg, self->tx_buf, (uint32_t)nh_len + len);
}

static apx_error_t try_send_greeting(apx_es_client_t *self, bool *sent)
{
  uint32_t avail;
  apx_error_t rc;

  *sent = false;
  if ((self->user_transport.send_avail == NULL) || (self->user_transport.send == NULL))
  {
    return APX_NO_ERROR;
  }

  if (self->nh_max_size > 0u)
  {
    uint32_t const needed = 1u + self->greeting_len; /* Greeting is < 127 bytes -> 1-byte NumHeader */
    avail = self->user_transport.send_avail(self->user_transport.arg);
    if (avail < needed)
    {
      return APX_NO_ERROR; /* Backpressured; retry in apx_es_client_run() */
    }
    rc = framed_send(self, self->greeting_buf, self->greeting_len);
  }
  else
  {
    avail = self->user_transport.send_avail(self->user_transport.arg);
    if (avail < self->greeting_len)
    {
      return APX_NO_ERROR;
    }
    rc = self->user_transport.send(self->user_transport.arg, self->greeting_buf, self->greeting_len);
  }

  if (rc == APX_NO_ERROR)
  {
    *sent = true;
    self->state = APX_ES_CLIENT_STATE_WAIT_GREETING_ACK;
    return APX_NO_ERROR;
  }
  if ((rc == APX_BUSY_ERROR) || (rc == APX_BUFFER_FULL_ERROR))
  {
    return APX_NO_ERROR;
  }

  notify_error(self, rc);
  return rc;
}

static apx_error_t handle_greeting_response(apx_es_client_t *self, uint8_t const *msg_data, uint32_t msg_len)
{
  uint32_t addr = RMF_INVALID_ADDRESS;
  bool more = false;
  apx_size_t hdr_len;
  uint8_t const *payload;
  uint32_t payload_len;
  uint32_t cmd_type = 0u;
  uint16_t i;
  apx_error_t rc;

  hdr_len = apx_es_rmf_address_decode(msg_data, msg_data + msg_len, &addr, &more);
  if ((hdr_len == 0u) || more || (addr != RMF_CMD_AREA_START_ADDRESS))
  {
    notify_error(self, APX_INVALID_HEADER_ERROR);
    return APX_INVALID_HEADER_ERROR;
  }

  payload = msg_data + hdr_len;
  payload_len = msg_len - hdr_len;
  if (apx_es_rmf_decode_cmd_type(payload, payload + payload_len, &cmd_type) == 0u)
  {
    notify_error(self, APX_INVALID_HEADER_ERROR);
    return APX_INVALID_HEADER_ERROR;
  }

  if (cmd_type == RMF_CMD_ACCEPT_HEADER)
  {
    uint32_t conn_id = APX_INVALID_CONNECTION_ID;
    if (apx_es_rmf_decode_header_accepted(payload, payload + payload_len, &conn_id) == 0u)
    {
      notify_error(self, APX_INVALID_HEADER_ERROR);
      return APX_INVALID_HEADER_ERROR;
    }
    self->connection_id = conn_id;
  }
  else if (cmd_type == RMF_CMD_ACK_MSG)
  {
    self->connection_id = APX_INVALID_CONNECTION_ID;
  }
  else if (cmd_type == RMF_CMD_NACK_MSG)
  {
    apx_es_rmf_nack_t nack;
    self->state = APX_ES_CLIENT_STATE_DISCONNECTED;
    if (apx_es_rmf_decode_nack(payload, payload + payload_len, &nack) > 0u)
    {
      if (self->on_nack != NULL)
      {
        self->on_nack(self->cb_arg, nack.error_code, nack.name);
      }
      return (apx_error_t)nack.error_code;
    }
    notify_error(self, APX_INVALID_HEADER_ERROR);
    return APX_INVALID_HEADER_ERROR;
  }
  else
  {
    notify_error(self, APX_INVALID_HEADER_ERROR);
    return APX_INVALID_HEADER_ERROR;
  }

  self->state = APX_ES_CLIENT_STATE_CONNECTED;
  rc = apx_es_file_manager_on_connected(&self->file_manager);
  for (i = 0u; i < self->num_nodes; i++)
  {
    apx_es_node_on_connected(self->nodes[i]);
  }
  if (self->on_connected != NULL)
  {
    self->on_connected(self->cb_arg, self->connection_id);
  }
  return rc;
}

static apx_error_t drain_stream_rx(apx_es_client_t *self)
{
  for (;;)
  {
    uint32_t const avail = adt_byte_ringbuf_read_avail(&self->stream_rx_rb);
    uint8_t hdr[NUMHEADER32_LONG_SIZE];
    uint32_t peek_len;
    uint32_t msg_len = 0u;
    uint32_t hdr_len = 0u;
    uint8_t const *after_hdr;
    apx_error_t rc;

    if (avail == 0u)
    {
      return APX_NO_ERROR;
    }

    peek_len = (avail < (uint32_t)self->nh_max_size) ? avail : (uint32_t)self->nh_max_size;
    if (adt_byte_ringbuf_peek(&self->stream_rx_rb, 0u, hdr, peek_len) != ADT_NO_ERROR)
    {
      return APX_INTERNAL_ERROR;
    }

    if (self->framing_mode == APX_ES_FRAMING_NUMHEADER16)
    {
      uint16_t len16 = 0u;
      after_hdr = numheader_decode16(hdr, hdr + peek_len, &len16);
      msg_len = (uint32_t)len16;
    }
    else
    {
      after_hdr = numheader_decode32(hdr, hdr + peek_len, &msg_len);
    }

    if (after_hdr == NULL)
    {
      (void)adt_byte_ringbuf_clear(&self->stream_rx_rb);
      notify_error(self, APX_PARSE_ERROR);
      return APX_PARSE_ERROR;
    }
    if (after_hdr == hdr)
    {
      /* Incomplete NumHeader, wait for more bytes */
      return APX_NO_ERROR;
    }

    hdr_len = (uint32_t)(after_hdr - hdr);
    if (msg_len > self->stream_frame_buf_size)
    {
      (void)adt_byte_ringbuf_clear(&self->stream_rx_rb);
      notify_error(self, APX_MSG_TOO_LARGE_ERROR);
      return APX_MSG_TOO_LARGE_ERROR;
    }

    if (avail < (hdr_len + msg_len))
    {
      /* Incomplete message payload, wait for more bytes */
      return APX_NO_ERROR;
    }

    (void)adt_byte_ringbuf_read(&self->stream_rx_rb, NULL, hdr_len);
    if (msg_len > 0u)
    {
      (void)adt_byte_ringbuf_read(&self->stream_rx_rb, self->stream_frame_buf, msg_len);
    }

    rc = apx_es_client_on_message(self, self->stream_frame_buf, msg_len);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }
}

static void prepare_greeting(apx_es_client_t *self)
{
  char const *text;

  if (self->protocol_version == RMF_PROTOCOL_VERSION_ID_1_0)
  {
    text = (self->framing_mode == APX_ES_FRAMING_NUMHEADER32) ? GREETING_1_0_NH32 : GREETING_1_0_NH16;
  }
  else
  {
    text = (self->framing_mode == APX_ES_FRAMING_NUMHEADER32) ? GREETING_1_1_NH32 : GREETING_1_1_NH16;
  }

  self->greeting_len = (uint32_t)strlen(text);
  memcpy(self->greeting_buf, text, (size_t)self->greeting_len);
}
