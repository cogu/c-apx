/*****************************************************************************
 * \file      vm.h
 * \author    Conny Gustafsson
 * \date      2020-02-24
 * \brief     APX virtual machine for APX VM 2.1 standard
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_VM_H
#define APX_VM_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/deserializer.h"
#include "apx/program.h"
#include "apx/program_decoder.h"
#include "apx/serializer.h"
#include "apx/types.h"
#include "dtl_type.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
/**
 * APX VM 2.1 interpreter state for serializing and deserializing dynamic port values.
 */
typedef struct apx_vm_tag
{
  apx_vm_serializer_t serializer;      /**< Bytecode serializer writing wire bytes from dtl_dv_t values. */
  apx_vm_deserializer_t deserializer;  /**< Bytecode deserializer decoding wire bytes into dtl_dv_t values. */
  apx_program_decoder_t decoder;       /**< Bytecode instruction decoder traversing the selected program. */
  apx_program_header_t program_header; /**< Decoded header metadata of the currently selected program. */
} apx_vm_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_vm_t instance.
 *
 * \param self VM struct to initialize.
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR / APX_MEM_ERROR on failure.
 */
apx_error_t apx_vm_create(apx_vm_t *self);

/**
 * Releases internal serializer, deserializer, and decoder resources owned by a caller-allocated apx_vm_t.
 *
 * \param self VM instance to destroy (no-op if NULL).
 */
void apx_vm_destroy(apx_vm_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_vm_t instance.
 *
 * \return Newly allocated apx_vm_t owned by caller, or NULL on allocation failure.
 */
apx_vm_t *apx_vm_new(void);

/**
 * Destroys and frees a heap-allocated apx_vm_t instance.
 *
 * \param self VM instance to delete (no-op if NULL).
 */
void apx_vm_delete(apx_vm_t *self);

/**
 * Selects a compiled pack or unpack bytecode program for subsequent pack/unpack execution.
 *
 * \param self VM instance.
 * \param program Compiled bytecode program (borrowed; must remain valid during execution).
 * \return APX_NO_ERROR on success, or APX_INVALID_PROGRAM_ERROR / APX_INVALID_ARGUMENT_ERROR on failure.
 */
apx_error_t apx_vm_select_program(apx_vm_t *self, apx_program_t const *program);

/**
 * Configures the destination wire buffer for apx_vm_pack_value().
 *
 * \param self VM instance.
 * \param data Destination byte buffer.
 * \param size Capacity of data in bytes.
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR on invalid parameters.
 */
apx_error_t apx_vm_set_write_buffer(apx_vm_t *self, uint8_t *data, uint32_t size);

/**
 * Configures the source wire buffer for apx_vm_unpack_value().
 *
 * \param self VM instance.
 * \param data Source byte buffer containing serialized port data.
 * \param size Length of data in bytes.
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR on invalid parameters.
 */
apx_error_t apx_vm_set_read_buffer(apx_vm_t *self, uint8_t const *data, uint32_t size);

/**
 * Executes the selected pack program to serialize a dynamic value into the configured write buffer.
 *
 * \param self VM instance with a pack program and write buffer configured.
 * \param dv Dynamic value (scalar, array, or hash) to validate and pack.
 * \return APX_NO_ERROR on success, or a type/range/length/buffer error code.
 */
apx_error_t apx_vm_pack_value(apx_vm_t *self, dtl_dv_t const *dv);

/**
 * Executes the selected unpack program to deserialize the configured read buffer into a new dtl_dv_t.
 *
 * \param self VM instance with an unpack program and read buffer configured.
 * \param dv Output pointer receiving a newly allocated dtl_dv_t (caller must release with dtl_dec_ref()).
 * \return APX_NO_ERROR on success, or a range/length/buffer error code.
 */
apx_error_t apx_vm_unpack_value(apx_vm_t *self, dtl_dv_t **dv);

/**
 * Returns the number of wire bytes written by the most recent apx_vm_pack_value() call.
 *
 * \param self VM instance.
 * \return Bytes written into the configured write buffer.
 */
size_t apx_vm_get_bytes_written(apx_vm_t *self);

/**
 * Returns the number of wire bytes consumed by the most recent apx_vm_unpack_value() call.
 *
 * \param self VM instance.
 * \return Bytes read from the configured read buffer.
 */
size_t apx_vm_get_bytes_read(apx_vm_t *self);

#endif // APX_VM_H
