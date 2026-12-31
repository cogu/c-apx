/*****************************************************************************
 * \file      port_instance.h
 * \author    Conny Gustafsson
 * \date      2020-12-14
 * \brief     Static information about an instantiated port (things that do not change during run-time)
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_PORT_INSTANCE_H
#define APX_PORT_INSTANCE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/computation.h"
#include "apx/data_element.h"
#include "apx/error.h"
#include "apx/program.h"
#include "apx/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct apx_node_instance_tag;

/**
 * Compiled immutable metadata for a single provide or require port on an apx_node_instance_t.
 */
typedef struct apx_port_instance_tag
{
  apx_program_t const *pack_program;              /**< Owned VM bytecode program for packing port values. */
  apx_program_t const *unpack_program; /**< Owned VM bytecode program for unpacking port values (or NULL). */
  char *name; /**< Owned null-terminated port name. */
  apx_data_element_t *effective_data_element; /**< Borrowed resolved root data element (owned by parent node). */
  struct apx_node_instance_tag *parent; /**< Borrowed parent apx_node_instance_t. */
  apx_port_type_t port_type; /**< Port direction (APX_PROVIDE_PORT or APX_REQUIRE_PORT). */
  apx_port_id_t port_id; /**< Zero-based port index within its direction. */
  uint32_t data_offset; /**< Byte offset of this port within the node's .out or .in file. */
  uint32_t data_size; /**< Serialized wire byte length of this port. */
  uint32_t queue_length; /**< Queued element capacity (0 for non-queued ports). */
  uint32_t element_size; /**< Wire size of a single element (used when queue_length > 0). */
  bool has_dynamic_data; /**< True if the port contains any dynamic arrays or strings. */
  apx_computation_list_t const *computation_list; /**< Borrowed computation list owned by parent node_instance. */
  char *port_signature; /**< Canonical routing signature string (APX_SERVER_MODE only). */
} apx_port_instance_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/** Initializes a caller-allocated apx_port_instance_t and takes ownership of pack/unpack programs. */
apx_error_t apx_port_instance_create(apx_port_instance_t *self, struct apx_node_instance_tag *parent,
  apx_port_type_t port_type, apx_port_id_t port_id, char const *name, apx_program_t const *pack_program,
  apx_program_t const *unpack_program);

/** Initializes a port instance directly from a Level 2 binary cache artifact without re-deriving properties. */
apx_error_t apx_port_instance_create_from_cache(apx_port_instance_t *self, struct apx_node_instance_tag *parent,
  apx_port_type_t port_type, apx_port_id_t port_id, char const *name, char const *port_signature, uint32_t data_offset,
  uint32_t data_size, uint32_t element_size, uint32_t queue_length, bool has_dynamic_data,
  apx_program_t const *pack_program, apx_program_t const *unpack_program);

/** Replaces the pack and unpack bytecode programs owned by this port instance. */
void apx_port_instance_set_programs(
  apx_port_instance_t *self, apx_program_t const *pack_program, apx_program_t const *unpack_program);

/** Releases programs, name, and signature owned by a caller-allocated apx_port_instance_t. */
void apx_port_instance_destroy(apx_port_instance_t *self);

/** Allocates and initializes a new heap-allocated apx_port_instance_t. */
apx_port_instance_t *apx_port_instance_new(struct apx_node_instance_tag *parent, apx_port_type_t port_type,
  apx_port_id_t port_id, char const *name, apx_program_t const *pack_program, apx_program_t const *unpack_program);

/** Destroys and frees a heap-allocated apx_port_instance_t. */
void apx_port_instance_delete(apx_port_instance_t *self);

/** Type-erased destructor wrapper calling apx_port_instance_delete(). */
void apx_port_instance_vdelete(void *arg);

/** Returns a borrowed pointer to the owning apx_node_instance_t. */
struct apx_node_instance_tag *apx_port_instance_parent(apx_port_instance_t *self);

/** Returns the port's direction (APX_PROVIDE_PORT or APX_REQUIRE_PORT). */
apx_port_type_t apx_port_instance_port_type(apx_port_instance_t *self);

/** Returns the port's zero-based ID within its direction. */
apx_port_id_t apx_port_instance_port_id(apx_port_instance_t *self);

/** Returns the port's null-terminated name string. */
char const *apx_port_instance_name(apx_port_instance_t *self);

/** Returns the port's byte offset in the node's .out or .in virtual file. */
uint32_t apx_port_instance_data_offset(apx_port_instance_t const *self);

/** Returns the port's wire byte length in the node's .out or .in virtual file. */
uint32_t apx_port_instance_data_size(apx_port_instance_t const *self);

/** Returns the port's queue capacity (0 for non-queued ports). */
uint32_t apx_port_instance_queue_length(apx_port_instance_t const *self);

/** Returns the wire size of a single element (for queued ports). */
uint32_t apx_port_instance_element_size(apx_port_instance_t const *self);

/** Returns true if the port's type contains any dynamic-length arrays or strings. */
bool apx_port_instance_has_dynamic_data(apx_port_instance_t const *self);

/** Returns a borrowed pointer to the port's VM pack bytecode program. */
apx_program_t const *apx_port_instance_pack_program(apx_port_instance_t *self);

/** Returns a borrowed pointer to the port's VM unpack bytecode program, or NULL if none. */
apx_program_t const *apx_port_instance_unpack_program(apx_port_instance_t *self);

/** Associates the resolved root data element with this port instance. */
void apx_port_instance_set_effective_element(apx_port_instance_t *self, apx_data_element_t *data_element);

/** Returns the resolved root data element associated with this port instance. */
apx_data_element_t *apx_port_instance_get_effective_element(apx_port_instance_t *self);

/** Returns the element ID of the port's effective data element. */
apx_element_id_t apx_port_instance_element_id(apx_port_instance_t *self);

/** Derives data_size, element_size, queue_length, and has_dynamic_data from pack_program. */
apx_error_t apx_port_instance_derive_properties(apx_port_instance_t *self, uint32_t offset, uint32_t *size);

/** Associates a borrowed computation list with this port instance. */
void apx_port_instance_set_computation_list(apx_port_instance_t *self, apx_computation_list_t const *computation_list);

/** Returns the computation list associated with this port instance, or NULL if none. */
apx_computation_list_t const *apx_port_instance_get_computation_list(apx_port_instance_t *self);

/** Returns the computation entry at zero-based index, or NULL if out of range. */
apx_computation_t const *apx_port_instance_get_computation(apx_port_instance_t *self, int32_t index);

/** Returns the number of computation entries attached to this port instance. */
int32_t apx_port_instance_get_computation_list_length(apx_port_instance_t *self);

/** Returns the computation list ID attached to this port instance. */
apx_computation_list_id_t apx_port_instance_get_computation_list_id(apx_port_instance_t *self);

/** Builds the canonical server routing signature string from pack_program and port name. */
apx_error_t apx_port_instance_create_port_signature(apx_port_instance_t *self);

/** Returns the port's canonical routing signature string and optionally outputs has_dynamic_data. */
char const *apx_port_instance_get_port_signature(apx_port_instance_t const *self, bool *has_dynamic_data);

/** Thread-safely returns this port's APX IDL v1.3 peer connection count (.cout / .cin). */
apx_port_count_t apx_port_instance_connection_count(apx_port_instance_t const *self);

/** Alias of apx_port_instance_connection_count(). */
apx_port_count_t apx_port_instance_get_connection_count(apx_port_instance_t const *self);

#ifdef __cplusplus
}
#endif

#endif // APX_PORT_INSTANCE_H
