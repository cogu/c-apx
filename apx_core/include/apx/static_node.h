/*****************************************************************************
 * \file      static_node.h
 * \author    Conny Gustafsson
 * \date      2026-12-18
 * \brief     Hosted static APX node descriptor and runtime facade API
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_STATIC_NODE_H
#define APX_STATIC_NODE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/error.h"
#include "apx/remotefile.h"
#include "apx/types.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct apx_client_tag;
struct apx_node_instance_tag;

/**
 * Low-level callback invoked when a byte range is written to a static node's require-data (.in) buffer.
 *
 * \param arg User context pointer from apx_static_node_handlers_t::arg.
 * \param offset Byte offset within the node's require-data buffer.
 * \param data Pointer to the newly written bytes (valid only during the callback).
 * \param size Number of bytes written.
 */
typedef void(apx_static_require_data_written_func_t)(void *arg, uint32_t offset, uint8_t const *data, apx_size_t size);

/**
 * Per-port callback invoked by the O(log N) ROM partition dispatcher for a single require port.
 *
 * \param arg User context pointer from apx_static_node_handlers_t::arg.
 * \param data Pointer to the port's slice of updated bytes (valid only during the callback).
 * \param size Byte length of the port's require-data slice.
 */
typedef void(apx_static_require_port_dispatch_func_t)(void *arg, uint8_t const *data, apx_size_t size);

/**
 * Callback invoked when APX IDL v1.3 connection counts (.cout or .cin) change for a contiguous range of ports.
 *
 * \param arg User context pointer from apx_static_node_handlers_t::arg.
 * \param first_port_id First zero-based port ID in the updated range.
 * \param num_ports Number of consecutive ports updated starting at first_port_id.
 */
typedef void(apx_static_port_count_written_func_t)(void *arg, apx_port_id_t first_port_id, apx_size_t num_ports);

/**
 * Callback dispatch table for a hosted static APX node.
 *
 * Pass NULL to apx_client_attach_static_node() for purely polled nodes.
 * All callbacks are invoked after internal node buffers are updated and without holding internal mutexes,
 * so calling ApxNode_Read_* / ApxNode_Write_* from inside a callback is deadlock-free.
 */
typedef struct apx_static_node_handlers_tag
{
  void *arg; /**< Opaque user context passed as the first argument to every handler. */
  /**
   * Optional ROM-resident per-port dispatch table (length: desc->num_require_ports; NULL entries skip callbacks).
   * Driven by the shared O(log N) partition dispatcher using desc->require_port_offsets_u16 or _u32.
   */
  apx_static_require_port_dispatch_func_t *const *require_port_dispatch;
  /** Optional low-level raw byte-range hook invoked on .in writes when custom dispatch is needed. */
  apx_static_require_data_written_func_t *on_require_data_written;
  /** Optional hook invoked when provide-port connection counts (.cout) are updated. */
  apx_static_port_count_written_func_t *on_provide_port_count_written;
  /** Optional hook invoked when require-port connection counts (.cin) are updated. */
  apx_static_port_count_written_func_t *on_require_port_count_written;
} apx_static_node_handlers_t;

/**
 * Immutable ROM descriptor defining a static APX node attached via apx_client_attach_static_node().
 *
 * Typically emitted as a static const struct by py-apx (apx-gen) and valid for the entire lifetime
 * of the attached node.
 */
typedef struct apx_static_node_desc_tag
{
  char const *name;      /**< Non-empty APX node name. */
  int32_t major_version; /**< APX IDL major version (must be 1). */
  int32_t minor_version; /**< APX IDL minor version (2 for APX/1.2 or 3 for APX/1.3). */

  /** Logical (uncompressed) .apx definition bytes (optional if compressed_definition_data and SHA-256 are set). */
  uint8_t const *definition_data;
  apx_size_t definition_size; /**< Byte length of definition_data (0 when omitted). */

  /** Optional pre-compressed zlib-wrapped DEFLATE definition bytes (requires RMFP 1.1). */
  uint8_t const *compressed_definition_data;
  apx_size_t compressed_definition_size;   /**< Byte length of compressed_definition_data. */
  apx_size_t uncompressed_definition_size; /**< Original uncompressed byte length of the definition. */

  /** True if definition_sha256 holds a precomputed SHA-256 of the logical definition bytes. */
  bool has_definition_sha256;
  uint8_t definition_sha256[RMF_SHA256_SIZE]; /**< Precomputed SHA-256 digest of the logical definition. */

  /** Optional precomputed signature type over the logical definition (RMF_SIGNATURE_TYPE_NONE if unsigned). */
  rmf_signature_type_t signature_type;
  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256]; /**< Raw 64-byte ECDSA P-256 signature bytes. */

  apx_size_t num_provide_ports;      /**< Number of provide ports (0 for require-only nodes). */
  uint8_t const *provide_init_data;  /**< Optional initial .out byte buffer (NULL means zero-initialized). */
  apx_size_t provide_data_size;      /**< Total byte size of the .out data buffer. */

  apx_size_t num_require_ports;      /**< Number of require ports (0 for provide-only nodes). */
  uint8_t const *require_init_data;  /**< Optional initial .in byte buffer (NULL means zero-initialized). */
  apx_size_t require_data_size;      /**< Total byte size of the .in data buffer. */

  /**
   * Optional 16-bit ROM partition table of require-port byte offsets (length: num_require_ports + 1,
   * monotonically non-decreasing, ending with require_data_size). Use when require_data_size <= 65535.
   */
  uint16_t const *require_port_offsets_u16;
  /**
   * Optional 32-bit ROM partition table of require-port byte offsets (length: num_require_ports + 1,
   * ending with require_data_size). Use when require_data_size > 65535.
   */
  uint32_t const *require_port_offsets_u32;
} apx_static_node_desc_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/**
 * Validates a static node descriptor and optional handler table for structural consistency.
 *
 * Checks node name, IDL version, definition/compression/SHA-256 invariants, port buffer sizes,
 * and monotonicity of any configured ROM partition table.
 *
 * \param desc Static node descriptor to validate.
 * \param handlers Optional callback handler table (may be NULL).
 * \return APX_NO_ERROR if valid, or APX_INVALID_ARGUMENT_ERROR / APX_UNSUPPORTED_ERROR on mismatch.
 */
apx_error_t apx_static_node_validate_desc(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers);

/**
 * Performs an O(log N) binary search in a 16-bit contiguous offset partition table.
 *
 * \param offsets Monotonic array of length num_segments + 1 defining half-open ranges [offsets[i], offsets[i+1]).
 * \param num_segments Number of segments (require ports) in the partition.
 * \param offset Byte offset to locate.
 * \return Zero-based segment index containing offset, or -1 if out of range or invalid.
 */
int32_t apx_static_partition_find_u16(uint16_t const *offsets, uint32_t num_segments, uint16_t offset);

/**
 * Performs an O(log N) binary search in a 32-bit contiguous offset partition table.
 *
 * \param offsets Monotonic array of length num_segments + 1 defining half-open ranges [offsets[i], offsets[i+1]).
 * \param num_segments Number of segments (require ports) in the partition.
 * \param offset Byte offset to locate.
 * \return Zero-based segment index containing offset, or -1 if out of range or invalid.
 */
int32_t apx_static_partition_find_u32(uint32_t const *offsets, uint32_t num_segments, uint32_t offset);

/**
 * Constructs a standalone hosted static apx_node_instance_t from a validated descriptor.
 *
 * Most applications should attach via apx_client_attach_static_node() rather than calling this directly.
 *
 * \param desc Immutable static node descriptor (must outlive the returned node instance).
 * \param handlers Optional handler table (may be NULL).
 * \return Newly allocated apx_node_instance_t owned by caller, or NULL on validation/allocation failure.
 */
struct apx_node_instance_tag *apx_node_instance_new_static(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers);

/**
 * Validates and attaches a hosted static APX node to a client runtime.
 *
 * \param self Target apx_client_t instance.
 * \param desc Immutable static node descriptor.
 * \param handlers Optional callback handler table (NULL for purely polled nodes).
 * \param out_node Optional output receiving a borrowed pointer to the attached node instance.
 * \return APX_NO_ERROR on success, or an APX error code on failure.
 */
apx_error_t apx_client_attach_static_node(struct apx_client_tag *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, struct apx_node_instance_tag **out_node);

/**
 * Thread-safely copies a byte slice from a static node's require-data (.in) buffer.
 *
 * Used by generated ApxNode_Read_<Node>_<Port>() functions.
 *
 * \param self Attached static node instance.
 * \param offset Byte offset within the require-data buffer.
 * \param dest Caller destination buffer.
 * \param size Number of bytes to copy.
 * \return APX_NO_ERROR on success, APX_INVALID_ARGUMENT_ERROR, or APX_BUFFER_BOUNDARY_ERROR if out of bounds.
 * \note Thread-safe; safe to call from inside require-port callbacks.
 */
apx_error_t apx_static_node_read_require_data(
  struct apx_node_instance_tag const *self, apx_size_t offset, uint8_t *dest, apx_size_t size);

/**
 * Thread-safely writes a byte slice into a static node's provide-data (.out) buffer and schedules transmission.
 *
 * Used by generated ApxNode_Write_<Node>_<Port>() functions.
 *
 * \param self Attached static node instance.
 * \param offset Byte offset within the provide-data buffer.
 * \param src Source bytes to write.
 * \param size Number of bytes to write.
 * \return APX_NO_ERROR on success, APX_INVALID_ARGUMENT_ERROR, or APX_BUFFER_BOUNDARY_ERROR if out of bounds.
 * \note Thread-safe; safe to call from inside require-port callbacks.
 */
apx_error_t apx_static_node_write_provide_data(
  struct apx_node_instance_tag *self, apx_size_t offset, uint8_t const *src, apx_size_t size);

/**
 * Checks whether the static node is currently connected to an APX server.
 *
 * \param self Static node instance.
 * \return True if the node's parent connection is active, false otherwise.
 * \note Thread-safe.
 */
bool apx_static_node_is_connected(struct apx_node_instance_tag const *self);

/**
 * Returns the current APX IDL v1.3 consumer count (.cout) for a provide port on a static node.
 *
 * \param self Static node instance.
 * \param port_id Zero-based provide port index.
 * \return Number of connected consumers (0 if unconnected, disconnected, out of range, or APX/1.2).
 * \note Thread-safe.
 */
apx_port_count_t apx_static_node_get_provide_port_connection_count(
  struct apx_node_instance_tag const *self, apx_port_id_t port_id);

/**
 * Returns the current APX IDL v1.3 provider count (.cin) for a require port on a static node.
 *
 * \param self Static node instance.
 * \param port_id Zero-based require port index.
 * \return Number of connected providers (0 if unconnected, disconnected, out of range, or APX/1.2).
 * \note Thread-safe.
 */
apx_port_count_t apx_static_node_get_require_port_connection_count(
  struct apx_node_instance_tag const *self, apx_port_id_t port_id);

#ifdef __cplusplus
}
#endif

#endif // APX_STATIC_NODE_H
