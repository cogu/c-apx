/*****************************************************************************
 * \file      server_extension.h
 * \author    Conny Gustafsson
 * \date      2019-09-05
 * \brief     APX server extension data structure
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_SERVER_EXTENTION_H
#define APX_SERVER_EXTENTION_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/types.h"
#include "dtl_type.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct apx_server_tag;

/**
 * Lifecycle callback table implemented by an APX server extension plugin.
 */
typedef struct apx_server_extension_handler_tag
{
  /** Initializes the extension against apx_server using optional JSON-derived config. */
  apx_error_t (*init)(struct apx_server_tag *apx_server, dtl_dv_t *config);
  /** Tears down the extension and releases all resources during server shutdown. */
  void (*shutdown)(void);
  /** Optional hook called before connection teardown to stop accepting new incoming connections. */
  void (*stop_accepting)(void);
} apx_server_extension_handler_t;

/**
 * Registered server extension entry holding its name, lifecycle handlers, and configuration.
 */
typedef struct apx_server_extension_tag
{
  apx_server_extension_handler_t handler; /**< Lifecycle callback table for this extension. */
  dtl_dv_t *config;                       /**< Reference-counted configuration value (or NULL). */
  char *name;                             /**< Heap-allocated extension name. */
} apx_server_extension_t;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_server_extension_t entry.
 *
 * \param self Entry to initialize.
 * \param name Extension name string (copied internally).
 * \param handler Lifecycle callback table (copied internally).
 * \param config Optional dynamic configuration value (reference count incremented if non-NULL).
 */
void apx_server_extension_create(
  apx_server_extension_t *self, const char *name, const apx_server_extension_handler_t *handler, dtl_dv_t *config);

/**
 * Releases resources owned by a caller-allocated apx_server_extension_t entry.
 *
 * \param self Entry to destroy (no-op if NULL).
 */
void apx_server_extension_destroy(apx_server_extension_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_server_extension_t entry.
 *
 * \param name Extension name string (copied internally).
 * \param handler Lifecycle callback table (copied internally).
 * \param config Optional dynamic configuration value (may be NULL).
 * \return Newly allocated entry, or NULL on allocation failure.
 */
apx_server_extension_t *apx_server_extension_new(
  const char *name, const apx_server_extension_handler_t *handler, dtl_dv_t *config);

/**
 * Destroys and frees a heap-allocated apx_server_extension_t entry.
 *
 * \param self Entry to delete (no-op if NULL).
 */
void apx_server_extension_delete(apx_server_extension_t *self);

/**
 * Type-erased destructor wrapper calling apx_server_extension_delete().
 *
 * \param arg Pointer to an apx_server_extension_t entry.
 */
void apx_server_extension_vdelete(void *arg);

#endif // APX_SERVER_EXTENTION_H
