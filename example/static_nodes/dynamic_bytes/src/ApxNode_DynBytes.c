/*****************************************************************************
 * \file      ApxNode_DynBytes.c
 * \brief     Hand-written static APX node implementation (DynBytes)
 *
 * Demonstrates:
 *   - 1-byte length prefix (B[128*]):   uint8_t  header + 128-byte slot   =   129 B
 *   - 2-byte length prefix (B[4095*]):  uint16_t LE header + 4095-byte slot =  4097 B
 *   - 4-byte length prefix (B[68000*]): uint32_t LE header + 68000-byte slot = 68004 B
 *   - 32-bit ROM partition offset table (total buffer 72230 B > 65535 B)
 *   - NULL init_data pointers (runtime zero-initializes 72230 B without ROM bloat)
 *   - Zero-copy require-port dispatch callbacks (no 68 KiB stack temporaries)
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_DynBytes.h"
#include "ApxNode_DynBytes_Cbk.h"
#include "apx/static_node.h"
#include "pack.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_NUM_PROVIDE_PORTS 3u
#define APX_NUM_REQUIRE_PORTS 3u

// Wire slot sizes = length-prefix size + maximum payload capacity
#define APX_LEN_PREFIX_SMALL 1u
#define APX_LEN_PREFIX_UDS 2u
#define APX_LEN_PREFIX_LARGE 4u

#define APX_TX_OFFSET_SMALLRSP 0u
#define APX_TX_LEN_SMALLRSP (APX_LEN_PREFIX_SMALL + (uint32_t)SMALL_BYTES_MAX_LEN) // 129

#define APX_TX_OFFSET_UDSRSP (APX_TX_OFFSET_SMALLRSP + APX_TX_LEN_SMALLRSP) // 129
#define APX_TX_LEN_UDSRSP (APX_LEN_PREFIX_UDS + (uint32_t)UDS_PAYLOAD_MAX_LEN) // 4097

#define APX_TX_OFFSET_LARGERSP (APX_TX_OFFSET_UDSRSP + APX_TX_LEN_UDSRSP) // 4226
#define APX_TX_LEN_LARGERSP (APX_LEN_PREFIX_LARGE + LARGE_BYTES_MAX_LEN) // 68004

#define APX_OUT_PORT_DATA_LEN (APX_TX_OFFSET_LARGERSP + APX_TX_LEN_LARGERSP) // 72230

#define APX_RX_OFFSET_SMALLRQST 0u
#define APX_RX_LEN_SMALLRQST (APX_LEN_PREFIX_SMALL + (uint32_t)SMALL_BYTES_MAX_LEN) // 129

#define APX_RX_OFFSET_UDSRQST (APX_RX_OFFSET_SMALLRQST + APX_RX_LEN_SMALLRQST) // 129
#define APX_RX_LEN_UDSRQST (APX_LEN_PREFIX_UDS + (uint32_t)UDS_PAYLOAD_MAX_LEN) // 4097

#define APX_RX_OFFSET_LARGERQST (APX_RX_OFFSET_UDSRQST + APX_RX_LEN_UDSRQST) // 4226
#define APX_RX_LEN_LARGERQST (APX_LEN_PREFIX_LARGE + LARGE_BYTES_MAX_LEN) // 68004

#define APX_IN_PORT_DATA_LEN (APX_RX_OFFSET_LARGERQST + APX_RX_LEN_LARGERQST) // 72230

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void on_require_port_SmallRqst_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_UdsRqst_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_require_port_LargeRqst_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static char const m_definition_text[] = "APX/1.3\n"
                                        "N\"DynBytes\"\n"
                                        "T\"SmallBytes_t\"B[128*]\n"
                                        "T\"UdsPayload_t\"B[4095*]\n"
                                        "T\"LargeBytes_t\"B[68000*]\n"
                                        "P\"SmallRsp\"T[\"SmallBytes_t\"]:={}\n"
                                        "P\"UdsRsp\"T[\"UdsPayload_t\"]:={}\n"
                                        "P\"LargeRsp\"T[\"LargeBytes_t\"]:={}\n"
                                        "R\"SmallRqst\"T[\"SmallBytes_t\"]:={}\n"
                                        "R\"UdsRqst\"T[\"UdsPayload_t\"]:={}\n"
                                        "R\"LargeRqst\"T[\"LargeBytes_t\"]:={}\n";

// 32-bit ROM partition boundaries required because APX_IN_PORT_DATA_LEN (72230) > UINT16_MAX
static uint32_t const m_require_port_offsets[APX_NUM_REQUIRE_PORTS + 1u] = {
  APX_RX_OFFSET_SMALLRQST, // 0
  APX_RX_OFFSET_UDSRQST, // 129
  APX_RX_OFFSET_LARGERQST, // 4226
  APX_IN_PORT_DATA_LEN, // 72230
};

static apx_static_require_port_dispatch_func_t *const m_require_port_dispatch[APX_NUM_REQUIRE_PORTS] = {
  on_require_port_SmallRqst_written,
  on_require_port_UdsRqst_written,
  on_require_port_LargeRqst_written,
};

static apx_static_node_desc_t const m_node_desc = {
  "DynBytes",
  1,
  3,
  (uint8_t const *)&m_definition_text[0],
  (apx_size_t)(sizeof(m_definition_text) - 1u),
  NULL,
  0u,
  0u,
  false,
  {0u},
  RMF_SIGNATURE_TYPE_NONE,
  {0u},
  APX_NUM_PROVIDE_PORTS,
  NULL, // All provide ports initialize to {} (zero-filled by runtime)
  APX_OUT_PORT_DATA_LEN,
  APX_NUM_REQUIRE_PORTS,
  NULL, // All require ports initialize to {} (zero-filled by runtime)
  APX_IN_PORT_DATA_LEN,
  NULL, // > 64 KiB total size -> use 32-bit offset table below
  &m_require_port_offsets[0],
};

static struct apx_node_instance_tag *m_node = NULL;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_DynBytes(struct apx_client_tag *client)
{
  if (client == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_static_node_handlers_t handlers;
  memset(&handlers, 0, sizeof(handlers));
  handlers.require_port_dispatch = &m_require_port_dispatch[0];
  handlers.on_provide_port_count_written = on_provide_port_count_written;
  handlers.on_require_port_count_written = on_require_port_count_written;
  return apx_client_attach_static_node(client, &m_node_desc, &handlers, &m_node);
}

void ApxNode_Detach_DynBytes(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_DynBytes(void) { return m_node; }

bool ApxNode_IsConnected_DynBytes(void) { return apx_static_node_is_connected(m_node); }

apx_port_count_t ApxNode_GetProvidePortConnectionCount_DynBytes(apx_port_id_t port_id)
{
  return apx_static_node_get_provide_port_connection_count(m_node, port_id);
}

apx_port_count_t ApxNode_GetRequirePortConnectionCount_DynBytes(apx_port_id_t port_id)
{
  return apx_static_node_get_require_port_connection_count(m_node, port_id);
}

// 1-byte length prefix (B[128*]): fits comfortably on the stack (129 bytes)
apx_error_t ApxNode_Write_DynBytes_SmallRsp(uint8_t const *data, uint8_t length)
{
  if ((length > 0u) && (data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (length > SMALL_BYTES_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t buf[APX_TX_LEN_SMALLRSP];
  memset(&buf[0], 0, sizeof(buf));
  cutil_pack_u8(&buf[0], length);
  if (length > 0u)
  {
    memcpy(&buf[APX_LEN_PREFIX_SMALL], data, length);
  }
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_SMALLRSP, &buf[0], sizeof(buf));
}

// 2-byte LE length prefix (B[4095*]): heap-allocated scratch buffer (4097 bytes)
apx_error_t ApxNode_Write_DynBytes_UdsRsp(uint8_t const *data, uint16_t length)
{
  if ((length > 0u) && (data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (length > UDS_PAYLOAD_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t *buf = (uint8_t *)calloc(1u, APX_TX_LEN_UDSRSP);
  if (buf == NULL)
  {
    return APX_MEM_ERROR;
  }
  cutil_pack_u16_le(&buf[0], length);
  if (length > 0u)
  {
    memcpy(&buf[APX_LEN_PREFIX_UDS], data, length);
  }
  apx_error_t const rc = apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_UDSRSP, buf, APX_TX_LEN_UDSRSP);
  free(buf);
  return rc;
}

// 4-byte LE length prefix (B[68000*]): heap-allocated scratch buffer (68004 bytes)
apx_error_t ApxNode_Write_DynBytes_LargeRsp(uint8_t const *data, uint32_t length)
{
  if ((length > 0u) && (data == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if (length > LARGE_BYTES_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  uint8_t *buf = (uint8_t *)calloc(1u, APX_TX_LEN_LARGERSP);
  if (buf == NULL)
  {
    return APX_MEM_ERROR;
  }
  cutil_pack_u32_le(&buf[0], length);
  if (length > 0u)
  {
    memcpy(&buf[APX_LEN_PREFIX_LARGE], data, length);
  }
  apx_error_t const rc = apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_LARGERSP, buf, APX_TX_LEN_LARGERSP);
  free(buf);
  return rc;
}

apx_error_t ApxNode_Read_DynBytes_SmallRqst(uint8_t *dest, uint8_t dest_capacity, uint8_t *length)
{
  if ((length == NULL) || ((dest_capacity > 0u) && (dest == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_RX_LEN_SMALLRQST];
  apx_error_t const rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_SMALLRQST, &buf[0], sizeof(buf));
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  uint8_t const wire_len = cutil_unpack_u8(&buf[0]);
  if (wire_len > SMALL_BYTES_MAX_LEN)
  {
    return APX_VALUE_LENGTH_ERROR;
  }
  if (wire_len > dest_capacity)
  {
    return APX_BUFFER_BOUNDARY_ERROR;
  }
  if (wire_len > 0u)
  {
    memcpy(dest, &buf[APX_LEN_PREFIX_SMALL], wire_len);
  }
  *length = wire_len;
  return APX_NO_ERROR;
}

apx_error_t ApxNode_Read_DynBytes_UdsRqst(uint8_t *dest, uint16_t dest_capacity, uint16_t *length)
{
  if ((length == NULL) || ((dest_capacity > 0u) && (dest == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t *buf = (uint8_t *)malloc(APX_RX_LEN_UDSRQST);
  if (buf == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_UDSRQST, buf, APX_RX_LEN_UDSRQST);
  if (rc == APX_NO_ERROR)
  {
    uint16_t const wire_len = cutil_unpack_u16_le(&buf[0]);
    if (wire_len > UDS_PAYLOAD_MAX_LEN)
    {
      rc = APX_VALUE_LENGTH_ERROR;
    }
    else if (wire_len > dest_capacity)
    {
      rc = APX_BUFFER_BOUNDARY_ERROR;
    }
    else
    {
      if (wire_len > 0u)
      {
        memcpy(dest, &buf[APX_LEN_PREFIX_UDS], wire_len);
      }
      *length = wire_len;
    }
  }
  free(buf);
  return rc;
}

apx_error_t ApxNode_Read_DynBytes_LargeRqst(uint8_t *dest, uint32_t dest_capacity, uint32_t *length)
{
  if ((length == NULL) || ((dest_capacity > 0u) && (dest == NULL)))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t *buf = (uint8_t *)malloc(APX_RX_LEN_LARGERQST);
  if (buf == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_error_t rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_LARGERQST, buf, APX_RX_LEN_LARGERQST);
  if (rc == APX_NO_ERROR)
  {
    uint32_t const wire_len = cutil_unpack_u32_le(&buf[0]);
    if (wire_len > LARGE_BYTES_MAX_LEN)
    {
      rc = APX_VALUE_LENGTH_ERROR;
    }
    else if (wire_len > dest_capacity)
    {
      rc = APX_BUFFER_BOUNDARY_ERROR;
    }
    else
    {
      if (wire_len > 0u)
      {
        memcpy(dest, &buf[APX_LEN_PREFIX_LARGE], wire_len);
      }
      *length = wire_len;
    }
  }
  free(buf);
  return rc;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void on_require_port_SmallRqst_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  if ((data == NULL) || (size < APX_RX_LEN_SMALLRQST))
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_SMALLRQST, APX_INVALID_ARGUMENT_ERROR);
    return;
  }
  uint8_t const len = cutil_unpack_u8(&data[0]);
  if (len > SMALL_BYTES_MAX_LEN)
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_SMALLRQST, APX_VALUE_LENGTH_ERROR);
    return;
  }
  DynBytes_SmallRqst_Cbk(&data[APX_LEN_PREFIX_SMALL], len);
}

static void on_require_port_UdsRqst_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  if ((data == NULL) || (size < APX_RX_LEN_UDSRQST))
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_UDSRQST, APX_INVALID_ARGUMENT_ERROR);
    return;
  }
  uint16_t const len = cutil_unpack_u16_le(&data[0]);
  if (len > UDS_PAYLOAD_MAX_LEN)
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_UDSRQST, APX_VALUE_LENGTH_ERROR);
    return;
  }
  DynBytes_UdsRqst_Cbk(&data[APX_LEN_PREFIX_UDS], len);
}

static void on_require_port_LargeRqst_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  if ((data == NULL) || (size < APX_RX_LEN_LARGERQST))
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_LARGERQST, APX_INVALID_ARGUMENT_ERROR);
    return;
  }
  uint32_t const len = cutil_unpack_u32_le(&data[0]);
  if (len > LARGE_BYTES_MAX_LEN)
  {
    DynBytes_OnReadError_Cbk(APX_DYNBYTES_REQUIRE_PORT_LARGERQST, APX_VALUE_LENGTH_ERROR);
    return;
  }
  DynBytes_LargeRqst_Cbk(&data[APX_LEN_PREFIX_LARGE], len);
}

static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    DynBytes_ProvidePortConnectionCount_Cbk(
      port_id, apx_static_node_get_provide_port_connection_count(m_node, port_id));
  }
}

static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    DynBytes_RequirePortConnectionCount_Cbk(
      port_id, apx_static_node_get_require_port_connection_count(m_node, port_id));
  }
}
