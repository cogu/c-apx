/*****************************************************************************
 * \file      node.h
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX (parse tree) node
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_NODE_H
#define APX_NODE_H
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_ary.h"
#include "adt_hash.h"
#include "apx/data_type.h"
#include "apx/error.h"
#include "apx/port.h"

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
/**
 * Parsed Abstract Syntax Tree (AST) representation of an APX IDL node definition.
 *
 * Populated by apx_parser_t and compiled into a runtime apx_node_instance_t by apx_node_manager_t.
 */
typedef struct apx_node_tag
{
  adt_ary_t data_types;    /**< Owned array of apx_data_type_t definitions declared in this node. */
  adt_ary_t require_ports; /**< Owned array of require apx_port_t declarations. */
  adt_ary_t provide_ports; /**< Owned array of provide apx_port_t declarations. */
  adt_hash_t type_map;     /**< Borrowed name-to-type lookup table referencing data_types. */
  adt_hash_t port_map;     /**< Borrowed name-to-port lookup table referencing require/provide ports. */
  char *name;              /**< Heap-allocated APX node name. */
  bool is_finalized;       /**< True after apx_node_finalize() has resolved type references and init values. */
  int32_t last_error_line; /**< 1-based line number of the most recent semantic error during finalization. */
  int32_t major_version;   /**< APX IDL major version declared by the node (e.g. 1). */
  int32_t minor_version;   /**< APX IDL minor version declared by the node (e.g. 2 or 3). */
} apx_node_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Initializes a caller-allocated apx_node_t parse tree with an optional node name.
 *
 * \param self Node struct to initialize.
 * \param name Optional null-terminated node name (copied internally; may be NULL).
 */
void apx_node_create(apx_node_t *self, const char *name);

/**
 * Releases all types, ports, lookup tables, and strings owned by a caller-allocated apx_node_t.
 *
 * \param self Node instance to destroy (no-op if NULL).
 */
void apx_node_destroy(apx_node_t *self);

/**
 * Allocates and initializes a new heap-allocated apx_node_t parse tree.
 *
 * \param name Optional null-terminated node name (may be NULL).
 * \return Newly allocated apx_node_t owned by caller, or NULL on allocation failure.
 */
apx_node_t *apx_node_new(const char *name);

/**
 * Destroys and frees a heap-allocated apx_node_t parse tree.
 *
 * \param self Node instance to delete (no-op if NULL).
 */
void apx_node_delete(apx_node_t *self);

/**
 * Type-erased destructor wrapper calling apx_node_delete().
 *
 * \param arg Pointer to an apx_node_t instance.
 */
void apx_node_vdelete(void *arg);

/**
 * Appends a named data type declaration to the node, transferring ownership on success.
 *
 * \param self Node instance.
 * \param data_type Data type declaration to append.
 * \return APX_NO_ERROR on success, APX_ELEMENT_NAME_ERROR on duplicate name, or an error code.
 */
apx_error_t apx_node_append_data_type(apx_node_t *self, apx_data_type_t *data_type);

/**
 * Appends a provide or require port declaration to the node, transferring ownership on success.
 *
 * \param self Node instance.
 * \param port Port declaration to append.
 * \return APX_NO_ERROR on success, APX_PORT_NAME_ERROR on duplicate name, or an error code.
 */
apx_error_t apx_node_append_port(apx_node_t *self, apx_port_t *port);

/**
 * Replaces the node's name string.
 *
 * \param self Node instance.
 * \param name New null-terminated node name (copied internally).
 */
void apx_node_set_name(apx_node_t *self, const char *name);

/**
 * Returns the node's name string.
 *
 * \param self Node instance.
 * \return Borrowed null-terminated node name, or NULL if unset.
 */
const char *apx_node_get_name(const apx_node_t *self);

/** Returns the number of named data types declared in this node (or -1 if self is NULL). */
int32_t apx_node_num_data_types(const apx_node_t *self);

/** Returns the number of require ports declared in this node (or -1 if self is NULL). */
int32_t apx_node_num_require_ports(const apx_node_t *self);

/** Returns the number of provide ports declared in this node (or -1 if self is NULL). */
int32_t apx_node_num_provide_ports(const apx_node_t *self);

/** Returns a borrowed pointer to the data type at zero-based type_id, or NULL if out of range. */
apx_data_type_t *apx_node_get_data_type(const apx_node_t *self, apx_type_id_t type_id);

/** Returns a borrowed pointer to the require port at zero-based port_id, or NULL if out of range. */
apx_port_t *apx_node_get_require_port(const apx_node_t *self, apx_port_id_t port_id);

/** Returns a borrowed pointer to the provide port at zero-based port_id, or NULL if out of range. */
apx_port_t *apx_node_get_provide_port(const apx_node_t *self, apx_port_id_t port_id);

/** Returns the most recently appended data type, or NULL if none exist. */
apx_data_type_t *apx_node_get_last_data_type(const apx_node_t *self);

/** Returns the most recently appended require port, or NULL if none exist. */
apx_port_t *apx_node_get_last_require_port(const apx_node_t *self);

/** Returns the most recently appended provide port, or NULL if none exist. */
apx_port_t *apx_node_get_last_provide_port(const apx_node_t *self);

/**
 * Resolves all type references, flattens composite types, and validates initializers across all ports.
 *
 * Must succeed before compiling the node into bytecode programs or creating an apx_node_instance_t.
 * On failure, apx_node_get_last_error_line() reports the offending line number.
 *
 * \param self Node instance to finalize.
 * \return APX_NO_ERROR on success, or a semantic/type validation error code.
 */
apx_error_t apx_node_finalize(apx_node_t *self);

/** Returns the 1-based line number of the last finalization error, or -1 if none. */
int32_t apx_node_get_last_error_line(const apx_node_t *self);

/** Sets the APX IDL major and minor version numbers declared for this node. */
void apx_node_set_version(apx_node_t *self, int32_t major_version, int32_t minor_version);

/** Returns the node's declared APX IDL major version number. */
int32_t apx_node_get_major_version(const apx_node_t *self);

/** Returns the node's declared APX IDL minor version number. */
int32_t apx_node_get_minor_version(const apx_node_t *self);

#endif // APX_NODE_H
