/*****************************************************************************
 * \file      node.h
 * \author    Conny Gustafsson
 * \date      2027-01-01
 * \brief     Zero-heap APX-ES static node runtime storage and dispatch
 *
 * Copyright (c) 2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_ES_NODE_H
#define APX_ES_NODE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/static_node.h"
#include "apx/types.h"
#include "apx_es/file.h"
#include "apx_es/file_manager.h"
#include "apx_es/platform.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Caller-owned static RAM buffers backing a single APX-ES static node.
 */
typedef struct apx_es_node_buffers_tag
{
  uint8_t *provide_data;            /**< RAM buffer for .out (NULL if num_provide_ports == 0). */
  uint8_t *require_data;            /**< RAM buffer for .in (NULL if num_require_ports == 0). */
  apx_port_count_t *provide_counts; /**< Optional RAM buffer for .cout (NULL skips .cout tracking). */
  apx_port_count_t *require_counts; /**< Optional RAM buffer for .cin (NULL skips .cin tracking). */
  uint32_t provide_data_cap;        /**< Capacity of provide_data in bytes. */
  uint32_t require_data_cap;        /**< Capacity of require_data in bytes. */
  uint32_t provide_counts_cap;      /**< Capacity of provide_counts in port entries. */
  uint32_t require_counts_cap;      /**< Capacity of require_counts in port entries. */
} apx_es_node_buffers_t;

/**
 * \brief Zero-heap embedded static APX node instance.
 *
 * Embeds all 5 virtual RemoteFile descriptors (.apx, .out, .in, .cout, .cin)
 * inline and stores port data and connection counts in caller-owned RAM.
 */
typedef struct apx_es_node_tag
{
  apx_static_node_desc_t const *desc;     /**< Immutable ROM node descriptor. */
  apx_es_file_manager_t *file_manager;    /**< Borrowed parent file manager. */
  apx_es_lock_t const *lock;              /**< Borrowed critical-section lock (may be NULL). */
  apx_static_node_handlers_t handlers;    /**< Copied callback dispatch table. */
  apx_es_node_buffers_t buffers;          /**< Caller-owned static RAM buffers. */
  apx_es_file_t def_file;                 /**< Local ROM .apx definition virtual file. */
  apx_es_file_t out_file;                 /**< Local RAM .out provide-data virtual file. */
  apx_es_file_t in_file;                  /**< Remote RAM .in require-data virtual file. */
  apx_es_file_t cout_file;                /**< Remote RAM .cout provide-count virtual file. */
  apx_es_file_t cin_file;                 /**< Remote RAM .cin require-count virtual file. */
  bool has_out_file;                      /**< True if .out file is active. */
  bool has_in_file;                       /**< True if .in file is active. */
  bool has_cout_file;                     /**< True if .cout file is active. */
  bool has_cin_file;                      /**< True if .cin file is active. */
  bool is_connected;                      /**< True while parent client session is connected. */
} apx_es_node_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * \brief Validates descriptor/buffers and initializes an APX-ES static node.
 *
 * Populates provide_data and require_data with their initial values so
 * ApxNode_Read_* / ApxNode_Write_* work safely even before transport open.
 *
 * \param self Caller-owned apx_es_node_t storage.
 * \param desc Immutable static node descriptor (must outlive \p self).
 * \param handlers Optional callback handler table (may be NULL for polled nodes).
 * \param buffers Caller-owned RAM buffers for .out/.in/.cout/.cin.
 * \param file_manager Parent file manager (may be NULL before attachment).
 * \param lock Optional critical-section lock protecting port data & counts.
 * \return APX_NO_ERROR or an apx_error_t failure code.
 */
apx_error_t apx_es_node_init(apx_es_node_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_es_node_buffers_t const *buffers, apx_es_file_manager_t *file_manager,
  apx_es_lock_t const *lock);

/**
 * \brief Registers the node's local (.apx, .out) and remote (.in, .cout, .cin)
 *        virtual files with a file manager.
 */
apx_error_t apx_es_node_attach_files(apx_es_node_t *self, apx_es_file_manager_t *file_manager);

/**
 * \brief Marks the node as connected (called on RMFP greeting acceptance).
 */
void apx_es_node_on_connected(apx_es_node_t *self);

/**
 * \brief Marks the node as disconnected, zeroes .cout/.cin counts, and invokes
 *        port-count callbacks outside the critical-section lock for any port
 *        whose count transitioned to 0.
 */
void apx_es_node_on_disconnected(apx_es_node_t *self);

#ifdef __cplusplus
}
#endif

#endif // APX_ES_NODE_H
