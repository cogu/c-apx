/*****************************************************************************
 * \file      apx_es_host_transport.c
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     msocket-backed POSIX host transport adapter for APX-ES
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#define _POSIX_C_SOURCE 200809L
#include "apx_es_host_transport.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_socket_connected(void *arg, void *socket, char const *addr, uint16_t port);
static void on_socket_disconnected(void *arg, void *socket);
static msocket_error_t on_socket_data(
  void *arg, void *socket, uint8_t const *data, uint32_t num_bytes, uint32_t *consumed_bytes, uint32_t *msg_size_hint);
static uint32_t host_transport_send_avail(void *arg);
static apx_error_t host_transport_send(void *arg, uint8_t const *data, uint32_t len);
static bool parse_tcp_endpoint(char const *endpoint, char *host_buf, size_t host_cap, uint16_t *out_port);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_es_host_transport_create(apx_es_host_transport_t *self, uint32_t mtu_cap)
{
  if (self == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  memset(self, 0, sizeof(*self));
  self->mtu_cap = (mtu_cap > 0u) ? mtu_cap : APX_ES_HOST_DEFAULT_MTU;
  if (adt_byte_ringbuf_create(
        &self->rx_rb, self->rx_rb_storage, (uint32_t)sizeof(self->rx_rb_storage), NULL, NULL, NULL) != ADT_NO_ERROR)
  {
    return APX_INTERNAL_ERROR;
  }
  if (pthread_mutex_init(&self->mutex, NULL) != 0)
  {
    return APX_INTERNAL_ERROR;
  }
  if (pthread_cond_init(&self->cond, NULL) != 0)
  {
    (void)pthread_mutex_destroy(&self->mutex);
    return APX_INTERNAL_ERROR;
  }
  return APX_NO_ERROR;
}

void apx_es_host_transport_destroy(apx_es_host_transport_t *self)
{
  if (self == NULL)
  {
    return;
  }
  apx_es_host_transport_close(self);
  (void)pthread_cond_destroy(&self->cond);
  (void)pthread_mutex_destroy(&self->mutex);
}

apx_es_transport_t apx_es_host_transport_interface(apx_es_host_transport_t *self)
{
  apx_es_transport_t tr;
  tr.arg = self;
  tr.send_avail = host_transport_send_avail;
  tr.send = host_transport_send;
  return tr;
}

apx_error_t apx_es_host_transport_connect(apx_es_host_transport_t *self, char const *endpoint)
{
  msocket_handler_t handler;
  char host_buf[128];
  uint16_t port = 0u;
  msocket_error_t merr;
  msocket_t *sock;

  if ((self == NULL) || (endpoint == NULL) || (endpoint[0] == '\0'))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  apx_es_host_transport_close(self);

  (void)pthread_mutex_lock(&self->mutex);
  (void)adt_byte_ringbuf_clear(&self->rx_rb);
  self->evt_opened = false;
  self->evt_closed = false;
  self->link_up = false;
  (void)pthread_mutex_unlock(&self->mutex);

  memset(&handler, 0, sizeof(handler));
  handler.stream_connected = on_socket_connected;
  handler.stream_disconnected = on_socket_disconnected;
  handler.stream_data = on_socket_data;

  if (parse_tcp_endpoint(endpoint, host_buf, sizeof(host_buf), &port))
  {
    sock = msocket_new(MSOCKET_ADDR_INET);
    if (sock == NULL)
    {
      return APX_MEM_ERROR;
    }
    msocket_set_handler(sock, &handler, self);
    self->sock = sock;
    merr = msocket_connect(sock, host_buf, port);
  }
  else
  {
    sock = msocket_new(MSOCKET_ADDR_UNIX);
    if (sock == NULL)
    {
      return APX_MEM_ERROR;
    }
    msocket_set_handler(sock, &handler, self);
    self->sock = sock;
    merr = msocket_unix_connect(sock, endpoint);
  }

  if (merr != MSOCKET_NO_ERROR)
  {
    msocket_delete(self->sock);
    self->sock = NULL;
    return APX_CONNECTION_ERROR;
  }

  return APX_NO_ERROR;
}

void apx_es_host_transport_close(apx_es_host_transport_t *self)
{
  msocket_t *sock;
  if (self == NULL)
  {
    return;
  }
  sock = self->sock;
  self->sock = NULL;
  if (sock != NULL)
  {
    msocket_close(sock);
    msocket_delete(sock);
  }
  (void)pthread_mutex_lock(&self->mutex);
  self->link_up = false;
  (void)pthread_mutex_unlock(&self->mutex);
}

bool apx_es_host_transport_is_link_up(apx_es_host_transport_t *self)
{
  bool up;
  if (self == NULL)
  {
    return false;
  }
  (void)pthread_mutex_lock(&self->mutex);
  up = self->link_up;
  (void)pthread_mutex_unlock(&self->mutex);
  return up;
}

apx_error_t apx_es_host_transport_poll(apx_es_host_transport_t *self, apx_es_client_t *client, uint32_t wait_ms)
{
  uint8_t chunk[2048];
  bool do_open = false;
  bool do_close = false;
  uint32_t nread = 0u;
  apx_error_t rc = APX_NO_ERROR;
  bool did_work = false;

  if ((self == NULL) || (client == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  /* 1. Drain any pending events and RX bytes from the msocket I/O thread */
  for (;;)
  {
    do_open = false;
    do_close = false;
    nread = 0u;

    (void)pthread_mutex_lock(&self->mutex);
    if (self->evt_opened)
    {
      self->evt_opened = false;
      self->link_up = true;
      do_open = true;
    }
    else
    {
      uint32_t const avail = adt_byte_ringbuf_read_avail(&self->rx_rb);
      if (avail > 0u)
      {
        nread = (avail > (uint32_t)sizeof(chunk)) ? (uint32_t)sizeof(chunk) : avail;
        (void)adt_byte_ringbuf_read(&self->rx_rb, chunk, nread);
      }
      else if (self->evt_closed)
      {
        self->evt_closed = false;
        self->link_up = false;
        do_close = true;
      }
    }
    (void)pthread_mutex_unlock(&self->mutex);

    if (do_open)
    {
      did_work = true;
      rc = apx_es_client_on_open(client);
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
      continue;
    }
    if (nread > 0u)
    {
      did_work = true;
      rc = apx_es_client_on_rx_bytes(client, chunk, nread);
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
      continue;
    }
    if (do_close)
    {
      did_work = true;
      apx_es_client_on_close(client);
      continue;
    }
    break;
  }

  /* 2. Pump cooperative TX queue (also drains any outgoing writes staged by app callbacks) */
  if (apx_es_client_run(client) > 0u)
  {
    did_work = true;
  }

  /* 3. Sleep briefly on condvar if idle and caller requested a wait */
  if (!did_work && (wait_ms > 0u))
  {
    struct timespec ts;
    (void)clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += (time_t)(wait_ms / 1000u);
    ts.tv_nsec += (long)(wait_ms % 1000u) * 1000000L;
    if (ts.tv_nsec >= 1000000000L)
    {
      ts.tv_sec += 1;
      ts.tv_nsec -= 1000000000L;
    }

    (void)pthread_mutex_lock(&self->mutex);
    if (!self->evt_opened && !self->evt_closed && (adt_byte_ringbuf_read_avail(&self->rx_rb) == 0u))
    {
      (void)pthread_cond_timedwait(&self->cond, &self->mutex, &ts);
    }
    (void)pthread_mutex_unlock(&self->mutex);
  }

  return APX_NO_ERROR;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void on_socket_connected(void *arg, void *socket, char const *addr, uint16_t port)
{
  apx_es_host_transport_t *self = (apx_es_host_transport_t *)arg;
  (void)socket;
  (void)addr;
  (void)port;
  if (self == NULL)
  {
    return;
  }
  (void)pthread_mutex_lock(&self->mutex);
  self->evt_opened = true;
  (void)pthread_cond_signal(&self->cond);
  (void)pthread_mutex_unlock(&self->mutex);
}

static void on_socket_disconnected(void *arg, void *socket)
{
  apx_es_host_transport_t *self = (apx_es_host_transport_t *)arg;
  (void)socket;
  if (self == NULL)
  {
    return;
  }
  (void)pthread_mutex_lock(&self->mutex);
  self->evt_closed = true;
  (void)pthread_cond_signal(&self->cond);
  (void)pthread_mutex_unlock(&self->mutex);
}

static msocket_error_t on_socket_data(
  void *arg, void *socket, uint8_t const *data, uint32_t num_bytes, uint32_t *consumed_bytes, uint32_t *msg_size_hint)
{
  apx_es_host_transport_t *self = (apx_es_host_transport_t *)arg;
  uint32_t space;
  uint32_t to_copy;

  (void)socket;
  if (msg_size_hint != NULL)
  {
    *msg_size_hint = 0u;
  }
  if ((self == NULL) || (consumed_bytes == NULL))
  {
    return MSOCKET_INVALID_ARGUMENT_ERROR;
  }

  (void)pthread_mutex_lock(&self->mutex);
  space = adt_byte_ringbuf_write_avail(&self->rx_rb);
  to_copy = (num_bytes <= space) ? num_bytes : space;
  if (to_copy > 0u)
  {
    (void)adt_byte_ringbuf_write(&self->rx_rb, data, to_copy);
    (void)pthread_cond_signal(&self->cond);
  }
  (void)pthread_mutex_unlock(&self->mutex);

  *consumed_bytes = to_copy;
  return MSOCKET_NO_ERROR;
}

static uint32_t host_transport_send_avail(void *arg)
{
  apx_es_host_transport_t *self = (apx_es_host_transport_t *)arg;
  if ((self == NULL) || (self->sock == NULL))
  {
    return 0u;
  }
  return self->mtu_cap;
}

static apx_error_t host_transport_send(void *arg, uint8_t const *data, uint32_t len)
{
  apx_es_host_transport_t *self = (apx_es_host_transport_t *)arg;
  msocket_error_t merr;

  if ((self == NULL) || (self->sock == NULL) || (data == NULL))
  {
    return APX_TRANSMIT_ERROR;
  }
  merr = msocket_send(self->sock, data, len);
  if (merr != MSOCKET_NO_ERROR)
  {
    return APX_TRANSMIT_ERROR;
  }
  return APX_NO_ERROR;
}

static bool parse_tcp_endpoint(char const *endpoint, char *host_buf, size_t host_cap, uint16_t *out_port)
{
  char const *colon;
  size_t host_len;
  char *endptr = NULL;
  unsigned long port_val;

  if ((endpoint == NULL) || (endpoint[0] == '/') || (endpoint[0] == '.'))
  {
    return false;
  }
  colon = strrchr(endpoint, ':');
  if ((colon == NULL) || (colon == endpoint) || (colon[1] == '\0'))
  {
    return false;
  }
  host_len = (size_t)(colon - endpoint);
  if (host_len >= host_cap)
  {
    return false;
  }
  port_val = strtoul(colon + 1, &endptr, 10);
  if ((endptr == NULL) || (*endptr != '\0') || (port_val == 0u) || (port_val > 65535u))
  {
    return false;
  }
  memcpy(host_buf, endpoint, host_len);
  host_buf[host_len] = '\0';
  *out_port = (uint16_t)port_val;
  return true;
}
