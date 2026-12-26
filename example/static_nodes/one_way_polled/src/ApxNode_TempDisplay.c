/*****************************************************************************
 * \file      ApxNode_TempDisplay.c
 * \brief     Require-only, purely polled (handlers == NULL) static APX node
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "ApxNode_TempDisplay.h"
#include "apx/static_node.h"
#include "pack.h"
#include <stddef.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
#define APX_IN_PORT_DATA_LEN 2u
#define APX_NUM_PROVIDE_PORTS 0u
#define APX_NUM_REQUIRE_PORTS 1u

#define APX_RX_OFFSET_TEMPERATURE 0u
#define APX_RX_LEN_TEMPERATURE 2u

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////
static char const m_definition_text[] = "APX/1.3\n"
                                        "N\"TempDisplay\"\n"
                                        "T\"Temperature_t\"s(-400,1250)\n"
                                        "R\"Temperature\"T[\"Temperature_t\"]:=0\n";

static apx_static_node_desc_t const m_node_desc = {
  "TempDisplay",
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
  NULL,
  0u,
  APX_NUM_REQUIRE_PORTS,
  NULL, // Zero-initialized require buffer
  APX_IN_PORT_DATA_LEN,
  NULL, // No partition offset table needed when purely polled (handlers == NULL)
  NULL,
};

static struct apx_node_instance_tag *m_node = NULL;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
apx_error_t ApxNode_Attach_TempDisplay(struct apx_client_tag *client)
{
  if (client == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  return apx_client_attach_static_node(client, &m_node_desc, NULL, &m_node);
}

void ApxNode_Detach_TempDisplay(void) { m_node = NULL; }

struct apx_node_instance_tag *ApxNode_GetNodeInstance_TempDisplay(void) { return m_node; }

bool ApxNode_IsConnected_TempDisplay(void) { return apx_static_node_is_connected(m_node); }

bool ApxNode_IsConnected_TempDisplay_Temperature(void)
{
  return ApxNode_GetConnectionCount_TempDisplay_Temperature() > 0u;
}

apx_port_count_t ApxNode_GetConnectionCount_TempDisplay_Temperature(void)
{
  return apx_static_node_get_require_port_connection_count(m_node, APX_TEMPDISPLAY_REQUIRE_PORT_TEMPERATURE);
}

apx_error_t ApxNode_Read_TempDisplay_Temperature(TempDisplay_Temperature_t *val)
{
  if (val == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (m_node == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  uint8_t buf[APX_RX_LEN_TEMPERATURE];
  apx_error_t const rc = apx_static_node_read_require_data(m_node, APX_RX_OFFSET_TEMPERATURE, &buf[0], sizeof(buf));
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  TempDisplay_Temperature_t const parsed = cutil_unpack_i16_le(&buf[0]);
  if ((parsed < TempDisplay_Temperature_t_LOWER_LIMIT) || (parsed > TempDisplay_Temperature_t_UPPER_LIMIT))
  {
    return APX_VALUE_RANGE_ERROR;
  }
  *val = parsed;
  return APX_NO_ERROR;
}
