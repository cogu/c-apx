/*****************************************************************************
 * \file      ApxNode_SimpleClient.c
 * \brief     Hand-written reference static APX node implementation (SimpleClient)
 *
 * Golden reference for py-apx static C99 node generation (minimal 2-port node).
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_SimpleClient.h"
#include "ApxNode_SimpleClient_Cbk.h"
#include "apx/static_node.h"
#include "pack.h"
#include <stddef.h>
#include <string.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_OUT_PORT_DATA_LEN 1u
#define APX_IN_PORT_DATA_LEN 2u

#define APX_NUM_PROVIDE_PORTS 1u
#define APX_NUM_REQUIRE_PORTS 1u

#define APX_TX_OFFSET_ISVEHICLEMOVING 0u
#define APX_TX_LEN_ISVEHICLEMOVING 1u

#define APX_RX_OFFSET_VEHICLESPEED 0u
#define APX_RX_LEN_VEHICLESPEED 2u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t unpack_VehicleSpeed(uint8_t const *buf, apx_size_t size, VehicleSpeed_t *val);
static void on_require_port_VehicleSpeed_written(void *arg, uint8_t const *data, apx_size_t size);
static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);
static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static char const m_definition_text[] = "APX/1.3\n"
                                        "N\"SimpleClient\"\n"
                                        "P\"IsVehicleMoving\"b:=0\n"
                                        "R\"VehicleSpeed\"S:=0\n";

static uint8_t const m_provide_init_data[APX_OUT_PORT_DATA_LEN] = {
  0x00u, // IsVehicleMoving := false
};

static uint8_t const m_require_init_data[APX_IN_PORT_DATA_LEN] = {
  0x00u, 0x00u, // VehicleSpeed := 0
};

static uint16_t const m_require_port_offsets[APX_NUM_REQUIRE_PORTS + 1u] = {
  APX_RX_OFFSET_VEHICLESPEED,
  APX_IN_PORT_DATA_LEN,
};

static apx_static_require_port_dispatch_func_t *const m_require_port_dispatch[APX_NUM_REQUIRE_PORTS] = {
  on_require_port_VehicleSpeed_written,
};

static apx_static_node_desc_t const m_node_desc = {
  "SimpleClient",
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
  &m_provide_init_data[0],
  APX_OUT_PORT_DATA_LEN,
  APX_NUM_REQUIRE_PORTS,
  &m_require_init_data[0],
  APX_IN_PORT_DATA_LEN,
  &m_require_port_offsets[0],
  NULL,
};

static struct apx_node_instance_tag *m_node = NULL;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_SimpleClient(struct apx_client_tag *client)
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

void ApxNode_Detach_SimpleClient(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_SimpleClient(void) { return m_node; }

bool ApxNode_IsConnected_SimpleClient(void) { return apx_static_node_is_connected(m_node); }

bool ApxNode_IsConnected_SimpleClient_IsVehicleMoving(void)
{
  return ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_SimpleClient_IsVehicleMoving(void)
{
  return apx_static_node_get_provide_port_connection_count(m_node, APX_SIMPLECLIENT_PROVIDE_PORT_ISVEHICLEMOVING);
}

bool ApxNode_IsConnected_SimpleClient_VehicleSpeed(void)
{
  return ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_SimpleClient_VehicleSpeed(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_SIMPLECLIENT_REQUIRE_PORT_VEHICLESPEED);
}

apx_error_t ApxNode_Write_SimpleClient_IsVehicleMoving(IsVehicleMoving_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_TX_LEN_ISVEHICLEMOVING];
  buf[0] = val ? 1u : 0u;
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_ISVEHICLEMOVING, &buf[0], sizeof(buf));
}

apx_error_t ApxNode_Read_SimpleClient_VehicleSpeed(VehicleSpeed_t *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_RX_LEN_VEHICLESPEED];
  apx_error_t const rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_VEHICLESPEED, &buf[0], sizeof(buf));
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  return unpack_VehicleSpeed(&buf[0], sizeof(buf), val);
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t unpack_VehicleSpeed(uint8_t const *buf, apx_size_t size, VehicleSpeed_t *val)
{
  if ((buf == NULL) || (val == NULL) || (size < APX_RX_LEN_VEHICLESPEED))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  *val = (VehicleSpeed_t)unpackLE(&buf[0], (uint8_t)APX_RX_LEN_VEHICLESPEED);
  return APX_NO_ERROR;
}

static void on_require_port_VehicleSpeed_written(void *arg, uint8_t const *data, apx_size_t size)
{
  (void)arg;
  VehicleSpeed_t val = 0u;
  apx_error_t const rc = unpack_VehicleSpeed(data, size, &val);
  if (rc == APX_NO_ERROR)
  {
    SimpleClient_VehicleSpeed_Cbk(val);
  }
  else
  {
    SimpleClient_OnReadError_Cbk(APX_SIMPLECLIENT_REQUIRE_PORT_VEHICLESPEED, rc);
  }
}

static void on_provide_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    apx_port_count_t const count = apx_static_node_get_provide_port_connection_count(m_node, port_id);
    if (port_id == APX_SIMPLECLIENT_PROVIDE_PORT_ISVEHICLEMOVING)
    {
      SimpleClient_IsVehicleMoving_ConnectionCount_Cbk(count);
    }
  }
}

static void on_require_port_count_written(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports)
{
  (void)arg;
  for (apx_size_t i = 0u; i < num_ports; ++i)
  {
    apx_port_id_t const port_id = first_port_id + i;
    apx_port_count_t const count = apx_static_node_get_require_port_connection_count(m_node, port_id);
    if (port_id == APX_SIMPLECLIENT_REQUIRE_PORT_VEHICLESPEED)
    {
      SimpleClient_VehicleSpeed_ConnectionCount_Cbk(count);
    }
  }
}
