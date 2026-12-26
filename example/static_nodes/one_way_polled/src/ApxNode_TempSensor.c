/*****************************************************************************
 * \file      ApxNode_TempSensor.c
 * \brief     Provide-only, purely polled (handlers == NULL) static APX node
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_TempSensor.h"
#include "apx/static_node.h"
#include "pack.h"
#include <stddef.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_OUT_PORT_DATA_LEN 2u
#define APX_NUM_PROVIDE_PORTS 1u
#define APX_NUM_REQUIRE_PORTS 0u

#define APX_TX_OFFSET_TEMPERATURE 0u
#define APX_TX_LEN_TEMPERATURE 2u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static char const m_definition_text[] = "APX/1.3\n"
                                        "N\"TempSensor\"\n"
                                        "T\"Temperature_t\"s(-400,1250)\n"
                                        "P\"Temperature\"T[\"Temperature_t\"]:=0\n";

static apx_static_node_desc_t const m_node_desc = {
  "TempSensor",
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
  NULL, // Zero-initialized provide buffer
  APX_OUT_PORT_DATA_LEN,
  APX_NUM_REQUIRE_PORTS,
  NULL,
  0u,
  NULL,
  NULL,
};

static struct apx_node_instance_tag *m_node = NULL;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_TempSensor(struct apx_client_tag *client)
{
  if (client == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apx_client_attach_static_node(client, &m_node_desc, NULL, &m_node);
}

void ApxNode_Detach_TempSensor(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_TempSensor(void) { return m_node; }

bool ApxNode_IsConnected_TempSensor(void) { return apx_static_node_is_connected(m_node); }

bool ApxNode_IsConnected_TempSensor_Temperature(void)
{
  return ApxNode_GetConnectionCount_TempSensor_Temperature() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_TempSensor_Temperature(void)
{
  return apx_static_node_get_provide_port_connection_count(m_node, APX_TEMPSENSOR_PROVIDE_PORT_TEMPERATURE);
}

apx_error_t ApxNode_Write_TempSensor_Temperature(TempSensor_Temperature_t val)
{
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  if ((val < TempSensor_Temperature_t_LOWER_LIMIT) || (val > TempSensor_Temperature_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  uint8_t buf[APX_TX_LEN_TEMPERATURE];
  cutil_pack_i16_le(&buf[0], val);
  return apx_static_node_write_provide_data(m_node, APX_TX_OFFSET_TEMPERATURE, &buf[0], sizeof(buf));
}
