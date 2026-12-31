/*****************************************************************************
 * \file      file_manager.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Zero-heap cooperative RMFP 1.0/1.1 embedded file manager
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx_es/file_manager.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define MIN_TX_BUF_SIZE (RMF_HIGH_ADDR_SIZE + 1u)

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void record_error(apx_es_file_manager_t *self, apx_error_t err);
static apx_error_t enqueue_cmd(apx_es_file_manager_t *self, apx_es_cmd_t const *cmd);
static bool dequeue_cmd(apx_es_file_manager_t *self, apx_es_cmd_t *cmd);
static void clear_cmd_queue(apx_es_file_manager_t *self);
static void reset_tx_rx_state(apx_es_file_manager_t *self);
static apx_error_t prepare_next_tx(apx_es_file_manager_t *self, apx_es_cmd_t const *cmd);
static apx_error_t transmit_active_chunk(apx_es_file_manager_t *self, bool *sent_frame, bool *backpressured);
static apx_error_t dispatch_complete_message(
  apx_es_file_manager_t *self, uint32_t address, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_cmd_message(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_data_message(
  apx_es_file_manager_t *self, uint32_t address, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_remote_publish(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_open_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_close_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_revoke_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static apx_error_t handle_nack_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len);
static int32_t find_requested_file_index(apx_es_file_manager_t const *self, char const *name);
static void remove_requested_file_at(apx_es_file_manager_t *self, uint16_t index);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_es_file_manager_create(apx_es_file_manager_t *self, apx_es_file_manager_config_t const *cfg)
{
  adt_error_t rbf_rc;

  if ((self == NULL) || (cfg == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((cfg->cmd_queue_buf == NULL) || (cfg->cmd_queue_capacity == 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((cfg->tx_buf == NULL) || (cfg->tx_buf_size < MIN_TX_BUF_SIZE))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((cfg->rx_buf == NULL) && (cfg->rx_buf_size != 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if ((cfg->lock.lock == NULL) != (cfg->lock.unlock == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  memset(self, 0, sizeof(*self));

  rbf_rc =
    adt_rbfs_create(&self->cmd_queue, cfg->cmd_queue_buf, cfg->cmd_queue_capacity, (uint8_t)sizeof(apx_es_cmd_t));
  if (rbf_rc != ADT_NO_ERROR)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  apx_es_file_map_create(&self->local_map, false);
  apx_es_file_map_create(&self->remote_map, true);

  self->tx_buf = cfg->tx_buf;
  self->tx_buf_size = cfg->tx_buf_size;
  self->rx_buf = cfg->rx_buf;
  self->rx_buf_size = cfg->rx_buf_size;
  self->transport = cfg->transport;
  self->lock = cfg->lock;
  self->cb_arg = cfg->cb_arg;
  self->on_error = cfg->on_error;
  self->on_nack = cfg->on_nack;
  self->on_remote_file_published = cfg->on_remote_file_published;
  self->on_remote_file_revoked = cfg->on_remote_file_revoked;
  self->last_error = APX_NO_ERROR;
  reset_tx_rx_state(self);

  return APX_NO_ERROR;
}

void apx_es_file_manager_set_transport(apx_es_file_manager_t *self, apx_es_transport_t const *transport)
{
  if (self != NULL)
  {
    if (transport != NULL)
    {
      self->transport = *transport;
    }
    else
    {
      memset(&self->transport, 0, sizeof(self->transport));
    }
  }
}

apx_error_t apx_es_file_manager_attach_local_file(apx_es_file_manager_t *self, apx_es_file_t *file)
{
  apx_error_t rc;

  if ((self == NULL) || (file == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  rc = apx_es_file_map_insert(&self->local_map, file);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }

  if (self->is_connected)
  {
    apx_es_cmd_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = (uint8_t)APX_ES_CMD_PUBLISH_FILE;
    cmd.file = file;
    rc = enqueue_cmd(self, &cmd);
    if (rc != APX_NO_ERROR)
    {
      record_error(self, rc);
      return rc;
    }
  }

  return APX_NO_ERROR;
}

apx_error_t apx_es_file_manager_request_remote_file(apx_es_file_manager_t *self, apx_es_file_t *file)
{
  if ((self == NULL) || (file == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (apx_es_file_map_find_by_name(&self->remote_map, file->info.name) != NULL)
  {
    return APX_FILE_ALREADY_EXISTS_ERROR;
  }
  if (find_requested_file_index(self, file->info.name) >= 0)
  {
    return APX_NO_ERROR;
  }
  if (self->num_requested_files >= APX_ES_MAX_REQUESTED_FILES)
  {
    return APX_BUFFER_FULL_ERROR;
  }

  file->is_remote = true;
  file->is_open = false;
  file->has_first_write = false;
  file->info.address = RMF_INVALID_ADDRESS;
  self->requested_files[self->num_requested_files++] = file;
  return APX_NO_ERROR;
}

apx_error_t apx_es_file_manager_write_local_file(
  apx_es_file_manager_t *self, apx_es_file_t *file, uint32_t offset, uint32_t len)
{
  apx_es_cmd_t cmd;
  apx_error_t rc;

  if ((self == NULL) || (file == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (file->is_remote)
  {
    return APX_INVALID_FILE_ERROR;
  }
  if ((offset > file->info.size) || (len > (file->info.size - offset)))
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }
  if ((len == 0u) || (!self->is_connected) || (!file->is_open))
  {
    return APX_NO_ERROR;
  }

  memset(&cmd, 0, sizeof(cmd));
  cmd.type = (uint8_t)APX_ES_CMD_WRITE_FILE;
  cmd.offset = offset;
  cmd.length = len;
  cmd.file = file;

  rc = enqueue_cmd(self, &cmd);
  if (rc != APX_NO_ERROR)
  {
    record_error(self, rc);
  }
  return rc;
}

apx_error_t apx_es_file_manager_on_connected(apx_es_file_manager_t *self)
{
  uint16_t i;
  uint16_t count;

  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  reset_tx_rx_state(self);
  clear_cmd_queue(self);
  self->is_connected = true;
  self->ack_received = false;

  count = apx_es_file_map_length(&self->local_map);
  for (i = 0u; i < count; i++)
  {
    apx_es_file_t *file = apx_es_file_map_get(&self->local_map, i);
    if (file != NULL)
    {
      apx_es_cmd_t cmd;
      apx_error_t rc;
      file->is_open = false;
      memset(&cmd, 0, sizeof(cmd));
      cmd.type = (uint8_t)APX_ES_CMD_PUBLISH_FILE;
      cmd.file = file;
      rc = enqueue_cmd(self, &cmd);
      if (rc != APX_NO_ERROR)
      {
        record_error(self, rc);
        return rc;
      }
    }
  }

  return APX_NO_ERROR;
}

void apx_es_file_manager_on_disconnected(apx_es_file_manager_t *self)
{
  uint16_t i;
  uint16_t remote_count;
  uint16_t local_count;
  apx_es_file_t *closed_remotes[APX_ES_MAX_FILES];

  if (self == NULL)
  {
    return;
  }

  self->is_connected = false;
  self->ack_received = false;
  reset_tx_rx_state(self);
  clear_cmd_queue(self);

  /* Snapshot and clear remote_map before invoking callbacks or re-adding requests */
  remote_count = apx_es_file_map_length(&self->remote_map);
  for (i = 0u; i < remote_count; i++)
  {
    closed_remotes[i] = apx_es_file_map_get(&self->remote_map, i);
  }
  apx_es_file_map_clear(&self->remote_map);

  for (i = 0u; i < remote_count; i++)
  {
    apx_es_file_t *file = closed_remotes[i];
    if (file != NULL)
    {
      bool const was_open = file->is_open;
      file->is_open = false;
      file->has_first_write = false;
      file->info.address = RMF_INVALID_ADDRESS;
      if (was_open && (file->on_close != NULL))
      {
        (void)file->on_close(file->cb_arg, file);
      }
      if ((find_requested_file_index(self, file->info.name) < 0) &&
        (self->num_requested_files < APX_ES_MAX_REQUESTED_FILES))
      {
        self->requested_files[self->num_requested_files++] = file;
      }
    }
  }

  local_count = apx_es_file_map_length(&self->local_map);
  for (i = 0u; i < local_count; i++)
  {
    apx_es_file_t *file = apx_es_file_map_get(&self->local_map, i);
    if (file != NULL)
    {
      bool const was_open = file->is_open;
      file->is_open = false;
      if (was_open && (file->on_close != NULL))
      {
        (void)file->on_close(file->cb_arg, file);
      }
    }
  }
}

apx_error_t apx_es_file_manager_on_message(apx_es_file_manager_t *self, uint8_t const *msg_data, uint32_t msg_len)
{
  uint32_t address = RMF_INVALID_ADDRESS;
  bool more_bit = false;
  apx_size_t hdr_len;
  uint8_t const *payload;
  uint32_t payload_len;

  if ((self == NULL) || ((msg_len > 0u) && (msg_data == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (msg_len == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  hdr_len = apx_es_rmf_address_decode(msg_data, msg_data + msg_len, &address, &more_bit);
  if (hdr_len == 0u)
  {
    self->rx_active = false;
    self->rx_len = 0u;
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  payload = msg_data + hdr_len;
  payload_len = msg_len - hdr_len;

  /* Fast zero-copy path for unfragmented single-frame messages */
  if (!self->rx_active && !more_bit)
  {
    return dispatch_complete_message(self, address, payload, payload_len);
  }

  /* Fragmented RX reassembly path */
  if (!self->rx_active)
  {
    if ((self->rx_buf == NULL) || (payload_len > self->rx_buf_size))
    {
      record_error(self, APX_BUFFER_FULL_ERROR);
      return APX_BUFFER_FULL_ERROR;
    }
    if (payload_len > 0u)
    {
      memcpy(self->rx_buf, payload, (size_t)payload_len);
    }
    self->rx_active = true;
    self->rx_start_addr = address;
    self->rx_len = payload_len;
    return APX_NO_ERROR;
  }

  /* Continue existing fragmented sequence: verify contiguous address */
  if ((self->rx_start_addr + self->rx_len) != address)
  {
    self->rx_active = false;
    self->rx_len = 0u;
    self->rx_start_addr = RMF_INVALID_ADDRESS;
    record_error(self, APX_INVALID_ADDRESS_ERROR);
    return APX_INVALID_ADDRESS_ERROR;
  }

  if ((self->rx_buf == NULL) || (payload_len > (self->rx_buf_size - self->rx_len)))
  {
    self->rx_active = false;
    self->rx_len = 0u;
    self->rx_start_addr = RMF_INVALID_ADDRESS;
    record_error(self, APX_BUFFER_FULL_ERROR);
    return APX_BUFFER_FULL_ERROR;
  }

  if (payload_len > 0u)
  {
    memcpy(self->rx_buf + self->rx_len, payload, (size_t)payload_len);
    self->rx_len += payload_len;
  }

  if (!more_bit)
  {
    uint32_t const complete_addr = self->rx_start_addr;
    uint32_t const complete_len = self->rx_len;
    self->rx_active = false;
    self->rx_len = 0u;
    self->rx_start_addr = RMF_INVALID_ADDRESS;
    return dispatch_complete_message(self, complete_addr, self->rx_buf, complete_len);
  }

  return APX_NO_ERROR;
}

uint32_t apx_es_file_manager_run(apx_es_file_manager_t *self)
{
  uint32_t frames_sent = 0u;

  if ((self == NULL) || (!self->is_connected))
  {
    return 0u;
  }
  if ((self->transport.send_avail == NULL) || (self->transport.send == NULL))
  {
    return 0u;
  }

  for (;;)
  {
    if (self->tx_active)
    {
      bool sent_frame = false;
      bool backpressured = false;
      apx_error_t const rc = transmit_active_chunk(self, &sent_frame, &backpressured);
      if (sent_frame)
      {
        frames_sent++;
      }
      if (backpressured || (rc != APX_NO_ERROR))
      {
        break;
      }
      continue;
    }

    {
      apx_es_cmd_t cmd;
      if (!dequeue_cmd(self, &cmd))
      {
        break;
      }
      (void)prepare_next_tx(self, &cmd);
    }
  }

  return frames_sent;
}

bool apx_es_file_manager_has_pending_tx(apx_es_file_manager_t *self)
{
  bool has_queued;

  if (self == NULL)
  {
    return false;
  }
  if (self->tx_active)
  {
    return true;
  }

  apx_es_lock_acquire(&self->lock);
  has_queued = !adt_rbfs_is_empty(&self->cmd_queue);
  apx_es_lock_release(&self->lock);

  return has_queued;
}

apx_error_t apx_es_file_manager_last_error(apx_es_file_manager_t const *self)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return self->last_error;
}

void apx_es_file_manager_clear_error(apx_es_file_manager_t *self)
{
  if (self != NULL)
  {
    self->last_error = APX_NO_ERROR;
  }
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void record_error(apx_es_file_manager_t *self, apx_error_t err)
{
  self->last_error = err;
  if (self->on_error != NULL)
  {
    self->on_error(self->cb_arg, err);
  }
}

static apx_error_t enqueue_cmd(apx_es_file_manager_t *self, apx_es_cmd_t const *cmd)
{
  adt_error_t rbf_rc;

  apx_es_lock_acquire(&self->lock);
  rbf_rc = adt_rbfs_insert(&self->cmd_queue, (uint8_t const *)cmd);
  apx_es_lock_release(&self->lock);

  if (rbf_rc == ADT_OVERFLOW_ERROR)
  {
    return APX_QUEUE_FULL_ERROR;
  }
  return (rbf_rc == ADT_NO_ERROR) ? APX_NO_ERROR : APX_INTERNAL_ERROR;
}

static bool dequeue_cmd(apx_es_file_manager_t *self, apx_es_cmd_t *cmd)
{
  adt_error_t rbf_rc;

  apx_es_lock_acquire(&self->lock);
  rbf_rc = adt_rbfs_remove(&self->cmd_queue, (uint8_t *)cmd);
  apx_es_lock_release(&self->lock);

  return (rbf_rc == ADT_NO_ERROR);
}

static void clear_cmd_queue(apx_es_file_manager_t *self)
{
  apx_es_lock_acquire(&self->lock);
  adt_rbfs_clear(&self->cmd_queue);
  apx_es_lock_release(&self->lock);
}

static void reset_tx_rx_state(apx_es_file_manager_t *self)
{
  self->tx_active = false;
  self->tx_is_cmd = false;
  self->tx_base_addr = RMF_INVALID_ADDRESS;
  self->tx_file_offset = 0u;
  self->tx_total_len = 0u;
  self->tx_offset = 0u;
  self->tx_file = NULL;

  self->rx_active = false;
  self->rx_start_addr = RMF_INVALID_ADDRESS;
  self->rx_len = 0u;
}

static apx_error_t prepare_next_tx(apx_es_file_manager_t *self, apx_es_cmd_t const *cmd)
{
  apx_size_t encoded_len = 0u;

  switch ((apx_es_cmd_type_t)cmd->type)
  {
  case APX_ES_CMD_PUBLISH_FILE:
    if (cmd->file == NULL)
    {
      return APX_INVALID_ARGUMENT_ERROR;
    }
    encoded_len =
      apx_es_rmf_encode_publish_file(self->cmd_encode_buf, (apx_size_t)sizeof(self->cmd_encode_buf), &cmd->file->info);
    if (encoded_len == 0u)
    {
      record_error(self, APX_PACK_ERROR);
      return APX_PACK_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = true;
    self->tx_base_addr = RMF_CMD_AREA_START_ADDRESS;
    self->tx_file_offset = 0u;
    self->tx_total_len = encoded_len;
    self->tx_offset = 0u;
    self->tx_file = NULL;
    return APX_NO_ERROR;

  case APX_ES_CMD_OPEN_FILE:
    encoded_len =
      apx_es_rmf_encode_open_file(self->cmd_encode_buf, (apx_size_t)sizeof(self->cmd_encode_buf), cmd->offset);
    if (encoded_len == 0u)
    {
      record_error(self, APX_PACK_ERROR);
      return APX_PACK_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = true;
    self->tx_base_addr = RMF_CMD_AREA_START_ADDRESS;
    self->tx_file_offset = 0u;
    self->tx_total_len = encoded_len;
    self->tx_offset = 0u;
    self->tx_file = NULL;
    return APX_NO_ERROR;

  case APX_ES_CMD_CLOSE_FILE:
    encoded_len =
      apx_es_rmf_encode_close_file(self->cmd_encode_buf, (apx_size_t)sizeof(self->cmd_encode_buf), cmd->offset);
    if (encoded_len == 0u)
    {
      record_error(self, APX_PACK_ERROR);
      return APX_PACK_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = true;
    self->tx_base_addr = RMF_CMD_AREA_START_ADDRESS;
    self->tx_file_offset = 0u;
    self->tx_total_len = encoded_len;
    self->tx_offset = 0u;
    self->tx_file = NULL;
    return APX_NO_ERROR;

  case APX_ES_CMD_REVOKE_FILE:
    encoded_len =
      apx_es_rmf_encode_revoke_file(self->cmd_encode_buf, (apx_size_t)sizeof(self->cmd_encode_buf), cmd->offset);
    if (encoded_len == 0u)
    {
      record_error(self, APX_PACK_ERROR);
      return APX_PACK_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = true;
    self->tx_base_addr = RMF_CMD_AREA_START_ADDRESS;
    self->tx_file_offset = 0u;
    self->tx_total_len = encoded_len;
    self->tx_offset = 0u;
    self->tx_file = NULL;
    return APX_NO_ERROR;

  case APX_ES_CMD_ACK:
    encoded_len = apx_es_rmf_encode_ack(self->cmd_encode_buf, (apx_size_t)sizeof(self->cmd_encode_buf));
    if (encoded_len == 0u)
    {
      record_error(self, APX_PACK_ERROR);
      return APX_PACK_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = true;
    self->tx_base_addr = RMF_CMD_AREA_START_ADDRESS;
    self->tx_file_offset = 0u;
    self->tx_total_len = encoded_len;
    self->tx_offset = 0u;
    self->tx_file = NULL;
    return APX_NO_ERROR;

  case APX_ES_CMD_WRITE_FILE:
    if ((cmd->file == NULL) || (!cmd->file->is_open) || (cmd->length == 0u))
    {
      return APX_NO_ERROR;
    }
    if ((cmd->offset > cmd->file->info.size) || (cmd->length > (cmd->file->info.size - cmd->offset)))
    {
      record_error(self, APX_BUFFER_BOUNDARY_ERROR);
      return APX_BUFFER_BOUNDARY_ERROR;
    }
    self->tx_active = true;
    self->tx_is_cmd = false;
    self->tx_base_addr = apx_es_file_get_address_without_flags(cmd->file) + cmd->offset;
    self->tx_file_offset = cmd->offset;
    self->tx_total_len = cmd->length;
    self->tx_offset = 0u;
    self->tx_file = cmd->file;
    return APX_NO_ERROR;

  default:
    return APX_NO_ERROR;
  }
}

static apx_error_t transmit_active_chunk(apx_es_file_manager_t *self, bool *sent_frame, bool *backpressured)
{
  uint32_t current_addr;
  apx_size_t addr_hdr_len;
  uint32_t avail;
  uint32_t max_frame;
  uint32_t max_payload;
  uint32_t remaining;
  uint32_t chunk_len;
  bool more_bit;
  apx_error_t rc;

  *sent_frame = false;
  *backpressured = false;

  if (!self->tx_is_cmd && ((self->tx_file == NULL) || (!self->tx_file->is_open)))
  {
    self->tx_active = false;
    self->tx_file = NULL;
    return APX_NO_ERROR;
  }

  current_addr = self->tx_base_addr + self->tx_offset;
  addr_hdr_len = apx_es_rmf_address_encoded_size(current_addr);
  avail = self->transport.send_avail(self->transport.arg);
  max_frame = (avail < self->tx_buf_size) ? avail : self->tx_buf_size;

  if (max_frame <= addr_hdr_len)
  {
    *backpressured = true;
    return APX_NO_ERROR;
  }

  max_payload = max_frame - addr_hdr_len;
#if (APX_ES_FRAGMENT_THRESHOLD > 0u)
  if (max_payload > APX_ES_FRAGMENT_THRESHOLD)
  {
    max_payload = APX_ES_FRAGMENT_THRESHOLD;
  }
#endif

  remaining = self->tx_total_len - self->tx_offset;
  chunk_len = (remaining > max_payload) ? max_payload : remaining;
  more_bit = (chunk_len < remaining);

  if (apx_es_rmf_address_encode(self->tx_buf, self->tx_buf_size, current_addr, more_bit) != addr_hdr_len)
  {
    self->tx_active = false;
    record_error(self, APX_INVALID_ADDRESS_ERROR);
    return APX_INVALID_ADDRESS_ERROR;
  }

  if (self->tx_is_cmd)
  {
    memcpy(self->tx_buf + addr_hdr_len, self->cmd_encode_buf + self->tx_offset, (size_t)chunk_len);
  }
  else
  {
    rc =
      apx_es_file_read(self->tx_file, self->tx_file_offset + self->tx_offset, self->tx_buf + addr_hdr_len, chunk_len);
    if (rc != APX_NO_ERROR)
    {
      self->tx_active = false;
      record_error(self, rc);
      return rc;
    }
  }

  rc = self->transport.send(self->transport.arg, self->tx_buf, addr_hdr_len + chunk_len);
  if (rc == APX_NO_ERROR)
  {
    *sent_frame = true;
    self->tx_offset += chunk_len;
    if (self->tx_offset >= self->tx_total_len)
    {
      self->tx_active = false;
      self->tx_file = NULL;
    }
    return APX_NO_ERROR;
  }

  if ((rc == APX_BUSY_ERROR) || (rc == APX_BUFFER_FULL_ERROR))
  {
    *backpressured = true;
    return APX_NO_ERROR;
  }

  self->tx_active = false;
  self->tx_file = NULL;
  record_error(self, rc);
  return rc;
}

static apx_error_t dispatch_complete_message(
  apx_es_file_manager_t *self, uint32_t address, uint8_t const *payload, uint32_t payload_len)
{
  if (address >= RMF_CMD_AREA_START_ADDRESS)
  {
    if (address != RMF_CMD_AREA_START_ADDRESS)
    {
      record_error(self, APX_INVALID_ADDRESS_ERROR);
      return APX_INVALID_ADDRESS_ERROR;
    }
    return handle_cmd_message(self, payload, payload_len);
  }

  return handle_data_message(self, address, payload, payload_len);
}

static apx_error_t handle_cmd_message(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  uint32_t cmd_type = 0u;

  if (apx_es_rmf_decode_cmd_type(payload, payload + payload_len, &cmd_type) == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  switch (cmd_type)
  {
  case RMF_CMD_ACK_MSG:
    self->ack_received = true;
    return APX_NO_ERROR;

  case RMF_CMD_NACK_MSG:
    return handle_nack_cmd(self, payload, payload_len);

  case RMF_CMD_PUBLISH_FILE_MSG:
  case RMF_CMD_PUBLISH_SIGNED_FILE_MSG:
  case RMF_CMD_PUBLISH_COMPRESSED_FILE_MSG:
  case RMF_CMD_PUBLISH_SIGNED_COMPRESSED_FILE_MSG:
    return handle_remote_publish(self, payload, payload_len);

  case RMF_CMD_OPEN_FILE_MSG:
    return handle_open_file_cmd(self, payload, payload_len);

  case RMF_CMD_CLOSE_FILE_MSG:
    return handle_close_file_cmd(self, payload, payload_len);

  case RMF_CMD_REVOKE_FILE_MSG:
    return handle_revoke_file_cmd(self, payload, payload_len);

  default:
    record_error(self, APX_UNSUPPORTED_ERROR);
    return APX_UNSUPPORTED_ERROR;
  }
}

static apx_error_t handle_data_message(
  apx_es_file_manager_t *self, uint32_t address, uint8_t const *payload, uint32_t payload_len)
{
  apx_es_file_t *file = apx_es_file_map_find_by_address(&self->remote_map, address);
  uint32_t start_addr;
  uint32_t offset;

  if (file == NULL)
  {
    record_error(self, APX_INVALID_ADDRESS_ERROR);
    return APX_INVALID_ADDRESS_ERROR;
  }
  if (!file->is_open)
  {
    record_error(self, APX_FILE_NOT_OPEN_ERROR);
    return APX_FILE_NOT_OPEN_ERROR;
  }

  start_addr = apx_es_file_get_address_without_flags(file);
  offset = address - start_addr;
  if ((offset > file->info.size) || (payload_len > (file->info.size - offset)))
  {
    record_error(self, APX_BUFFER_BOUNDARY_ERROR);
    return APX_BUFFER_BOUNDARY_ERROR;
  }

  if (file->ram_data != NULL)
  {
    if ((offset > file->data_cap) || (payload_len > (file->data_cap - offset)))
    {
      record_error(self, APX_BUFFER_BOUNDARY_ERROR);
      return APX_BUFFER_BOUNDARY_ERROR;
    }
    if (payload_len > 0u)
    {
      memcpy(file->ram_data + offset, payload, (size_t)payload_len);
    }
  }

  file->has_first_write = true;
  if (file->on_write != NULL)
  {
    return file->on_write(file->cb_arg, file, offset, payload, payload_len);
  }

  return APX_NO_ERROR;
}

static apx_error_t handle_remote_publish(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  apx_es_rmf_file_info_t remote_info;
  apx_error_t decode_err = APX_NO_ERROR;
  int32_t req_index;

  if (apx_es_rmf_decode_publish_file(payload, payload + payload_len, &remote_info, &decode_err) == 0u)
  {
    apx_error_t const err = (decode_err != APX_NO_ERROR) ? decode_err : APX_INVALID_MSG_ERROR;
    record_error(self, err);
    return err;
  }

  if (self->on_remote_file_published != NULL)
  {
    self->on_remote_file_published(self->cb_arg, &remote_info);
  }

  req_index = find_requested_file_index(self, remote_info.name);
  if (req_index >= 0)
  {
    apx_es_file_t *req_file = self->requested_files[req_index];
    apx_error_t rc;
    apx_es_cmd_t open_cmd;

    if ((req_file->info.size != 0u) && (req_file->info.size != remote_info.size))
    {
      record_error(self, APX_LENGTH_ERROR);
      return APX_LENGTH_ERROR;
    }
    if ((req_file->ram_data != NULL) && (remote_info.size > req_file->data_cap))
    {
      record_error(self, APX_BUFFER_BOUNDARY_ERROR);
      return APX_BUFFER_BOUNDARY_ERROR;
    }

    req_file->info = remote_info;
    req_file->is_remote = true;

    rc = apx_es_file_map_insert(&self->remote_map, req_file);
    if (rc != APX_NO_ERROR)
    {
      req_file->info.address = RMF_INVALID_ADDRESS;
      record_error(self, rc);
      return rc;
    }

    remove_requested_file_at(self, (uint16_t)req_index);
    req_file->is_open = true;
    req_file->has_first_write = false;

    if (req_file->on_open != NULL)
    {
      (void)req_file->on_open(req_file->cb_arg, req_file);
    }

    memset(&open_cmd, 0, sizeof(open_cmd));
    open_cmd.type = (uint8_t)APX_ES_CMD_OPEN_FILE;
    open_cmd.offset = apx_es_file_get_address_without_flags(req_file);
    open_cmd.file = req_file;
    rc = enqueue_cmd(self, &open_cmd);
    if (rc != APX_NO_ERROR)
    {
      record_error(self, rc);
      return rc;
    }
  }

  return APX_NO_ERROR;
}

static apx_error_t handle_open_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  uint32_t address = RMF_INVALID_ADDRESS;
  apx_es_file_t *file;

  if (apx_es_rmf_decode_open_file(payload, payload + payload_len, &address) == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  file = apx_es_file_map_find_by_address(&self->local_map, address);
  if ((file == NULL) || (apx_es_file_get_address_without_flags(file) != address))
  {
    record_error(self, APX_FILE_NOT_FOUND_ERROR);
    return APX_FILE_NOT_FOUND_ERROR;
  }

  file->is_open = true;
  if (file->on_open != NULL)
  {
    (void)file->on_open(file->cb_arg, file);
  }

  if (file->info.size > 0u)
  {
    apx_es_cmd_t write_cmd;
    apx_error_t rc;
    memset(&write_cmd, 0, sizeof(write_cmd));
    write_cmd.type = (uint8_t)APX_ES_CMD_WRITE_FILE;
    write_cmd.offset = 0u;
    write_cmd.length = file->info.size;
    write_cmd.file = file;
    rc = enqueue_cmd(self, &write_cmd);
    if (rc != APX_NO_ERROR)
    {
      record_error(self, rc);
      return rc;
    }
  }

  return APX_NO_ERROR;
}

static apx_error_t handle_close_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  uint32_t address = RMF_INVALID_ADDRESS;
  apx_es_file_t *file;

  if (apx_es_rmf_decode_close_file(payload, payload + payload_len, &address) == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  file = apx_es_file_map_find_by_address(&self->local_map, address);
  if ((file == NULL) || (apx_es_file_get_address_without_flags(file) != address))
  {
    record_error(self, APX_FILE_NOT_FOUND_ERROR);
    return APX_FILE_NOT_FOUND_ERROR;
  }

  file->is_open = false;
  if ((self->tx_active) && (!self->tx_is_cmd) && (self->tx_file == file))
  {
    self->tx_active = false;
    self->tx_file = NULL;
  }

  if (file->on_close != NULL)
  {
    (void)file->on_close(file->cb_arg, file);
  }

  return APX_NO_ERROR;
}

static apx_error_t handle_revoke_file_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  uint32_t address = RMF_INVALID_ADDRESS;
  apx_es_file_t *file;

  if (apx_es_rmf_decode_revoke_file(payload, payload + payload_len, &address) == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  file = apx_es_file_map_find_by_address(&self->remote_map, address);
  if (file != NULL)
  {
    bool const was_open = file->is_open;
    (void)apx_es_file_map_remove(&self->remote_map, file);
    file->is_open = false;
    file->has_first_write = false;
    file->info.address = RMF_INVALID_ADDRESS;

    if (was_open && (file->on_close != NULL))
    {
      (void)file->on_close(file->cb_arg, file);
    }
    if (self->on_remote_file_revoked != NULL)
    {
      self->on_remote_file_revoked(self->cb_arg, file);
    }
    if ((find_requested_file_index(self, file->info.name) < 0) &&
      (self->num_requested_files < APX_ES_MAX_REQUESTED_FILES))
    {
      self->requested_files[self->num_requested_files++] = file;
    }
  }

  return APX_NO_ERROR;
}

static apx_error_t handle_nack_cmd(apx_es_file_manager_t *self, uint8_t const *payload, uint32_t payload_len)
{
  apx_es_rmf_nack_t nack;

  if (apx_es_rmf_decode_nack(payload, payload + payload_len, &nack) == 0u)
  {
    record_error(self, APX_INVALID_MSG_ERROR);
    return APX_INVALID_MSG_ERROR;
  }

  self->last_error = (apx_error_t)nack.error_code;
  if (self->on_nack != NULL)
  {
    self->on_nack(self->cb_arg, nack.error_code, nack.name);
  }
  return APX_NO_ERROR;
}

static int32_t find_requested_file_index(apx_es_file_manager_t const *self, char const *name)
{
  uint16_t i;

  for (i = 0u; i < self->num_requested_files; i++)
  {
    if (strcmp(self->requested_files[i]->info.name, name) == 0)
    {
      return (int32_t)i;
    }
  }
  return -1;
}

static void remove_requested_file_at(apx_es_file_manager_t *self, uint16_t index)
{
  uint16_t i;

  if (index >= self->num_requested_files)
  {
    return;
  }
  for (i = index; (i + 1u) < self->num_requested_files; i++)
  {
    self->requested_files[i] = self->requested_files[i + 1u];
  }
  self->num_requested_files--;
  self->requested_files[self->num_requested_files] = NULL;
}
