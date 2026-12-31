/*****************************************************************************
 * \file      compiler.h
 * \author    Conny Gustafsson
 * \date      2019-01-03
 * \brief     APX bytecode compiler
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_COMPILER_H
#define APX_COMPILER_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/port.h"
#include "apx/program.h"
#include "apx/types.h"
#include "apx/vm_defs.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


/**
 * In-memory compiler translating finalized APX port declarations into APX VM 2.1 bytecode programs.
 */
typedef struct apx_compiler_tag
{
  apx_program_t *program; /**< Working bytecode buffer owned during compilation (transferred on success). */
  apx_error_t last_error; /**< Error code recorded by the most recent compilation attempt. */
  bool has_dynamic_data;  /**< True if the port being compiled contains any dynamic arrays or strings. */
} apx_compiler_t;


//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_compiler_t instance.
 *
 * \param self Compiler struct to initialize.
 */
void apx_compiler_create(apx_compiler_t *self);

/**
 * Releases any in-progress program buffer owned by a caller-allocated apx_compiler_t.
 *
 * \param self Compiler instance to destroy (no-op if NULL).
 */
void apx_compiler_destroy(apx_compiler_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_compiler_t instance.
 *
 * \return Newly allocated apx_compiler_t owned by caller, or NULL on allocation failure.
 */
apx_compiler_t *apx_compiler_new(void);

/**
 * Destroys and frees a heap-allocated apx_compiler_t instance.
 *
 * \param self Compiler instance to delete (no-op if NULL).
 */
void apx_compiler_delete(apx_compiler_t *self);

/**
 * Compiles a finalized APX port declaration into a pack or unpack VM bytecode program.
 *
 * \param self Compiler instance.
 * \param port Finalized port AST declaration to compile.
 * \param program_type APX_PACK_PROGRAM or APX_UNPACK_PROGRAM.
 * \param error_code Optional output receiving the compilation error status (may be NULL).
 * \return Newly allocated apx_program_t owned by caller on success, or NULL on failure.
 */
apx_program_t *apx_compiler_compile_port(
  apx_compiler_t *self, apx_port_t *port, apx_program_type_t program_type, apx_error_t *error_code);

#endif // APX_COMPILER_H
