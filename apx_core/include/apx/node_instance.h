/*****************************************************************************
 * \file      node_instance.h
 * \author    Conny Gustafsson
 * \date      2019-12-02
 * \brief     Parent container for all things node-related.
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_NODE_INSTANCE_H
#define APX_NODE_INSTANCE_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_ary.h"
#include "adt_range_list.h"
#include "apx/byte_port_map.h"
#include "apx/computation.h"
#include "apx/data_element.h"
#include "apx/error.h"
#include "apx/file.h"
#include "apx/node_data.h"
#include "apx/port_connector_change_table.h"
#include "apx/port_connector_list.h"
#include "apx/port_instance.h"
#include "apx/program.h"
#include "apx/remotefile.h"
#include "apx/static_node.h"
#include "apx/types.h"
#ifdef _WIN32
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <Windows.h>
#else
# include <pthread.h>
#endif
#include "osmacro.h"

#ifdef __cplusplus
extern "C"
{
#endif

//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
// forward declarations
struct apx_node_manager_tag;
struct apx_file_manager_tag;
struct apx_server_tag;
struct apx_connection_base_tag;

/** Indicates whether a server-side node instance was constructed from a cached definition. */
typedef enum apx_cache_hit_type_tag
{
  APX_CACHE_HIT_NONE = 0,  /**< Cache miss: definition was transferred, parsed, and compiled. */
  APX_CACHE_HIT_TEXT = 1,  /**< Level 1 RAM cache hit using cached definition text. */
  APX_CACHE_HIT_BINARY = 2 /**< Level 2 persistent (.apxc) binary artifact cache hit. */
} apx_cache_hit_type_t;

/**
 * Runtime representation of an attached dynamic or static APX node on a client or server.
 *
 * Owns compiled port metadata (for dynamic nodes), runtime virtual-file buffers (apx_node_data_t),
 * server routing connector tables, and optional static-node ROM dispatch tables.
 */
typedef struct apx_node_instance_tag
{
  char *name;                                 /**< Heap-allocated APX node name. */
  apx_size_t num_provide_ports;               /**< Total number of provide ports in this node. */
  apx_size_t num_require_ports;               /**< Total number of require ports in this node. */
  apx_size_t num_data_elements;               /**< Number of owned data elements (dynamic nodes). */
  apx_size_t num_computation_lists;           /**< Number of owned computation lists (dynamic nodes). */
  apx_size_t provide_port_init_data_size;     /**< Byte length of provide_port_init_data. */
  apx_size_t require_port_init_data_size;     /**< Byte length of require_port_init_data. */
  apx_port_instance_t *provide_ports; /**< Owned array of provide port instances (length: num_provide_ports). */
  apx_port_instance_t *require_ports; /**< Owned array of require port instances (length: num_require_ports). */
  apx_data_element_t **data_elements; /**< Owned array of data elements (length: num_data_elements). */
  apx_computation_list_t **computation_lists; /**< Owned array of computation lists (length: num_computation_lists). */
  uint8_t *require_port_init_data; /**< Computed initial byte buffer for require ports (.in). */
  uint8_t *provide_port_init_data; /**< Computed initial byte buffer for provide ports (.out). */
  apx_node_data_t *node_data; /**< Owned runtime buffers (.apx, .out, .in, .cout, .cin). */
  uint8_t *compressed_definition_data; /**< Heap-allocated compressed .apx bytes (if dynamically compressed). */
  uint8_t const *const_compressed_definition_data; /**< Borrowed ROM compressed .apx bytes (static nodes). */
  apx_size_t compressed_definition_size; /**< Byte length of compressed definition data. */
  apx_size_t uncompressed_definition_size; /**< Original uncompressed byte length of the definition. */
  uint16_t const *static_require_offsets_u16; /**< Borrowed 16-bit ROM require-port offset partition (static nodes). */
  uint32_t const *static_require_offsets_u32; /**< Borrowed 32-bit ROM require-port offset partition (static nodes). */
  apx_static_node_handlers_t static_handlers; /**< Copied static-node callback handler table. */
  /** Server-side routing table mapping each provide port ID to connected require ports. */
  apx_port_connector_list_t *connector_table;
  apx_byte_port_map_t *provide_byte_port_map; /**< Byte-offset to provide port ID lookup map (server/monitor). */
  apx_byte_port_map_t *require_byte_port_map; /**< Byte-offset to require port ID lookup map (client/monitor). */
  apx_port_connector_change_table_t *require_port_changes; /**< Pending server routing changes for require ports. */
  apx_port_connector_change_table_t *provide_port_changes; /**< Pending server routing changes for provide ports. */
  apx_mode_t mode; /**< Operating mode (client, server, or monitor). */
  apx_data_state_t definition_data_state; /**< Transfer state of the .apx definition file. */
  apx_data_state_t require_port_data_state; /**< Sync state of the .in require-port data file. */
  apx_data_state_t provide_port_data_state; /**< Sync state of the .out provide-port data file. */
  apx_data_state_t provide_port_count_data_state; /**< Sync state of the .cout provide count file. */
  apx_data_state_t require_port_count_data_state; /**< Sync state of the .cin require count file. */
  struct apx_node_manager_tag *parent; /**< Borrowed owning node manager. */
  struct apx_server_tag *server; /**< Borrowed owning APX server (server mode only). */
  apx_file_t *definition_file; /**< Borrowed handle to the .apx RemoteFile. */
  apx_file_t *provide_port_data_file; /**< Borrowed handle to the .out RemoteFile. */
  apx_file_t *require_port_data_file; /**< Borrowed handle to the .in RemoteFile. */
  apx_file_t *provide_port_count_file; /**< Borrowed handle to the .cout RemoteFile. */
  apx_file_t *require_port_count_file; /**< Borrowed handle to the .cin RemoteFile. */
  int32_t major_version; /**< APX IDL major version of this node. */
  int32_t minor_version; /**< APX IDL minor version of this node. */
  rmf_signature_type_t signature_type; /**< Definition signature algorithm type. */
  uint8_t signature_data[RMF_SIGNATURE_SIZE_ECDSA_P256]; /**< Raw 64-byte ECDSA P-256 definition signature. */
  volatile bool is_closing; /**< True while the node is being torn down. */
  bool server_files_published; /**< True once server-side .in/.cin/.cout files are published. */
  bool require_ports_connected; /**< True once require ports have been wired in the server. */
  bool signature_preverified; /**< True if signature was pre-verified against a cached digest. */
  bool is_static; /**< True for hosted static nodes attached via static_node.h. */
  apx_cache_hit_type_t cache_hit_type; /**< Cache hit classification on the server. */
  uint64_t definition_memory_reservation; /**< Bytes reserved from the server definition budget. */
  uint32_t batch_depth; /**< Nesting depth of active write-coalescing batches. */
  adt_u32_range_list_t dirty_in; /**< Dirty byte ranges accumulated in .in during batching. */
  adt_u32_range_list_t dirty_cin; /**< Dirty byte ranges accumulated in .cin during batching. */
  adt_u32_range_list_t dirty_cout; /**< Dirty byte ranges accumulated in .cout during batching. */
  MUTEX_T lock; /**< Internal mutex guarding connector table and state. */
  MUTEX_T batch_lock; /**< Internal mutex guarding batch_depth and dirty lists. */
} apx_node_instance_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////

/** Initializes a caller-allocated dynamic apx_node_instance_t. */
void apx_node_instance_create(apx_node_instance_t *self, apx_mode_t mode, char const *name);
/** Releases all memory, port instances, and runtime buffers owned by a node instance. */
void apx_node_instance_destroy(apx_node_instance_t *self);
/** Allocates and initializes a new heap-allocated dynamic apx_node_instance_t. */
apx_node_instance_t *apx_node_instance_new(apx_mode_t mode, char const *name);
/** Destroys and frees a heap-allocated apx_node_instance_t. */
void apx_node_instance_delete(apx_node_instance_t *self);
/** Type-erased destructor wrapper calling apx_node_instance_delete(). */
void apx_node_instance_vdelete(void *arg);

/**
 * Attaches a cryptographic signature over the node's logical definition text.
 *
 * \param self Node instance.
 * \param sig_type Signature algorithm identifier (e.g. RMF_SIGNATURE_TYPE_ECDSA_P256).
 * \param sig_data Pointer to the raw signature bytes (64 bytes for ECDSA P-256).
 * \return APX_NO_ERROR on success, or APX_INVALID_ARGUMENT_ERROR if invalid.
 */
apx_error_t apx_node_instance_set_signature(
  apx_node_instance_t *self, rmf_signature_type_t sig_type, uint8_t const *sig_data);

/** Returns the node's null-terminated name string, or NULL if unset. */
char const *apx_node_instance_get_name(apx_node_instance_t const *self);
/** Returns the number of data elements owned by a dynamic node instance. */
apx_size_t apx_node_instance_get_num_data_elements(apx_node_instance_t const *self);
/** Returns the number of computation lists owned by a dynamic node instance. */
apx_size_t apx_node_instance_get_num_computation_lists(apx_node_instance_t const *self);
/** Returns the number of provide ports in this node instance. */
apx_size_t apx_node_instance_get_num_provide_ports(apx_node_instance_t const *self);
/** Returns the number of require ports in this node instance. */
apx_size_t apx_node_instance_get_num_require_ports(apx_node_instance_t const *self);
/** Returns the byte size of the node's provide-port initial data buffer (.out). */
apx_size_t apx_node_instance_get_provide_port_init_data_size(apx_node_instance_t const *self);
/** Returns the byte size of the node's require-port initial data buffer (.in). */
apx_size_t apx_node_instance_get_require_port_init_data_size(apx_node_instance_t const *self);
/** Returns a borrowed pointer to the provide-port initial data bytes, or NULL if none. */
uint8_t const *apx_node_instance_get_provide_port_init_data(apx_node_instance_t const *self);
/** Returns a borrowed pointer to the require-port initial data bytes, or NULL if none. */
uint8_t const *apx_node_instance_get_require_port_init_data(apx_node_instance_t const *self);
/** Returns a borrowed pointer to the provide port at zero-based port_id, or NULL if out of range or static. */
apx_port_instance_t *apx_node_instance_get_provide_port(apx_node_instance_t const *self, apx_port_id_t port_id);
/** Returns a borrowed pointer to the require port at zero-based port_id, or NULL if out of range or static. */
apx_port_instance_t *apx_node_instance_get_require_port(apx_node_instance_t const *self, apx_port_id_t port_id);
/** Returns a borrowed pointer to the data element at index id, or NULL if out of range. */
apx_data_element_t const *apx_node_instance_get_data_element(apx_node_instance_t const *self, apx_element_id_t id);
/** Returns a borrowed pointer to the computation list at index id, or NULL if out of range. */
apx_computation_list_t const *apx_node_instance_get_computation_list(
  apx_node_instance_t *self, apx_computation_list_id_t id);
/** Allocates the provide_ports and require_ports arrays for a dynamic node instance. */
apx_error_t apx_node_instance_alloc_port_instance_memory(
  apx_node_instance_t *self, apx_size_t num_provide_ports, apx_size_t num_require_ports);
/** Initializes a single provide port instance and derives its wire offset and size. */
apx_error_t apx_node_instance_create_provide_port(apx_node_instance_t *self, apx_port_id_t port_id, char const *name,
  apx_program_t const *pack_program, uint32_t data_offset, uint32_t *data_size);
/** Initializes a single require port instance and derives its wire offset and size. */
apx_error_t apx_node_instance_create_require_port(apx_node_instance_t *self, apx_port_id_t port_id, char const *name,
  apx_program_t const *pack_program, apx_program_t const *unpack_program, uint32_t data_offset, uint32_t *data_size);
/** Allocates provide and require init-data buffers sized to the sum of compiled port sizes. */
apx_error_t apx_node_instance_alloc_init_data_memory(apx_node_instance_t *self, uint8_t **provide_port_data,
  apx_size_t *provide_port_data_size, uint8_t **require_port_data, apx_size_t *require_port_data_size);
/** Copies precomputed provide and require init-data buffers from a binary node cache entry. */
apx_error_t apx_node_instance_set_init_data_from_cache(apx_node_instance_t *self, uint8_t const *provide_data,
  apx_size_t provide_data_size, uint8_t const *require_data, apx_size_t require_data_size);
/** Initializes apx_node_data_t buffers from the logical definition bytes and computed init buffers. */
apx_error_t apx_node_instance_init_node_data(
  apx_node_instance_t *self, uint8_t const *definition_data, apx_size_t definition_size);
/** Allocates an empty apx_node_data_t container to be populated lazily as files arrive. */
apx_error_t apx_node_instance_init_empty_node_data(apx_node_instance_t *self);
/** Populates .out, .in, .cout, and .cin buffers on an existing apx_node_data_t after compilation. */
apx_error_t apx_node_instance_finalize_node_data(apx_node_instance_t *self);
/** Records whether this server-side node instance came from L1 text cache, L2 binary cache, or a cache miss. */
void apx_node_instance_set_cache_hit_type(apx_node_instance_t *self, apx_cache_hit_type_t hit_type);
/** Returns the cache hit classification for this node instance. */
apx_cache_hit_type_t apx_node_instance_get_cache_hit_type(apx_node_instance_t const *self);
/** Returns true if the node has a non-empty provide-port data file (.out). */
bool apx_node_instance_has_provide_port_data(apx_node_instance_t const *self);
/** Returns true if the node has a non-empty require-port data file (.in). */
bool apx_node_instance_has_require_port_data(apx_node_instance_t const *self);
/** Returns true if the node uses an APX IDL v1.3 provide-port connection-count file (.cout). */
bool apx_node_instance_has_provide_port_count_data(apx_node_instance_t const *self);
/** Returns true if the node uses an APX IDL v1.3 require-port connection-count file (.cin). */
bool apx_node_instance_has_require_port_count_data(apx_node_instance_t const *self);
/** Returns a const borrowed pointer to the node's runtime apx_node_data_t, or NULL if uninitialized. */
apx_node_data_t const *apx_node_instance_get_const_node_data(apx_node_instance_t const *self);
/** Returns a mutable borrowed pointer to the node's runtime apx_node_data_t, or NULL if uninitialized. */
apx_node_data_t *apx_node_instance_get_node_data(apx_node_instance_t const *self);
/** Returns true if node_data has been allocated for this node instance. */
bool apx_node_instance_has_node_data(apx_node_instance_t const *self);
/** Returns the byte length of the node's logical definition data. */
apx_size_t apx_node_instance_get_definition_size(apx_node_instance_t const *self);
/** Returns a borrowed pointer to the node's logical definition bytes, or NULL if absent. */
uint8_t const *apx_node_instance_get_definition_data(apx_node_instance_t const *self);
/** Transfers compiled data elements into the node instance. */
apx_error_t apx_node_instance_create_data_element_list(apx_node_instance_t *self, adt_ary_t *data_element_list);
/** Transfers compiled computation lists into the node instance. */
apx_error_t apx_node_instance_create_computation_lists(apx_node_instance_t *self, adt_ary_t *computation_lists);
/** Builds byte-offset-to-port-ID lookup maps required by the node's operating mode. */
apx_error_t apx_node_instance_create_byte_port_map(apx_node_instance_t *self);
/** Returns the provide byte-offset lookup map, or NULL if not built. */
apx_byte_port_map_t const *apx_node_instance_get_provide_byte_port_map(apx_node_instance_t const *self);
/** Returns the require byte-offset lookup map, or NULL if not built. */
apx_byte_port_map_t const *apx_node_instance_get_require_byte_port_map(apx_node_instance_t const *self);
/** Returns the transfer state of the node's .apx definition file. */
apx_data_state_t apx_node_instance_get_definition_data_state(apx_node_instance_t const *self);
/** Returns the synchronization state of the node's .in require-port data file. */
apx_data_state_t apx_node_instance_get_require_port_data_state(apx_node_instance_t const *self);
/** Returns the synchronization state of the node's .out provide-port data file. */
apx_data_state_t apx_node_instance_get_provide_port_data_state(apx_node_instance_t const *self);
/** Sets the transfer state of the node's .apx definition file. */
void apx_node_instance_set_definition_data_state(apx_node_instance_t *self, apx_data_state_t state);
/** Sets the synchronization state of the node's .in require-port data file. */
void apx_node_instance_set_require_port_data_state(apx_node_instance_t *self, apx_data_state_t state);
/** Sets the synchronization state of the node's .out provide-port data file. */
void apx_node_instance_set_provide_port_data_state(apx_node_instance_t *self, apx_data_state_t state);
/** Sets the owning node manager back-pointer. */
void apx_node_instance_set_parent(apx_node_instance_t *self, struct apx_node_manager_tag *parent);
/** Returns the owning node manager, or NULL if detached. */
struct apx_node_manager_tag *apx_node_instance_get_parent(apx_node_instance_t const *self);
/** Looks up the require port ID covering byte_offset in .in, or APX_INVALID_PORT_ID if none. */
apx_port_id_t apx_node_instance_lookup_require_port_id(apx_node_instance_t const *self, apx_size_t byte_offset);
/** Looks up the provide port ID covering byte_offset in .out, or APX_INVALID_PORT_ID if none. */
apx_port_id_t apx_node_instance_lookup_provide_port_id(apx_node_instance_t const *self, apx_size_t byte_offset);
/** Finds a provide or require port instance by name (alias of apx_node_instance_find_port_by_name()). */
apx_port_instance_t *apx_node_instance_find(apx_node_instance_t const *self, char const *name);
/** Creates and publishes the node's virtual RemoteFiles on file_manager. */
apx_error_t apx_node_instance_attach_to_file_manager(
  apx_node_instance_t *self, struct apx_file_manager_tag *file_manager);
/** Handles notification that the remote peer published one of this node's virtual files. */
apx_error_t apx_node_instance_remote_file_published_notification(apx_node_instance_t *self, apx_file_t *file);
/** Binds the server pointer for a server-mode node instance. */
void apx_node_instance_set_server(apx_node_instance_t *self, struct apx_server_tag *server);
/** Returns the owning apx_server_t in server mode, or NULL in client mode. */
struct apx_server_tag *apx_node_instance_get_server(apx_node_instance_t const *self);
/** Returns a borrowed pointer to the node's .apx RemoteFile handle, or NULL if not attached. */
apx_file_t *apx_node_instance_get_definition_file(apx_node_instance_t const *self);
/** Finds a provide or require port instance by exact port name, or returns NULL if not found. */
apx_port_instance_t *apx_node_instance_find_port_by_name(apx_node_instance_t const *self, char const *name);
/** Writes raw serialized bytes into the node's provide-data buffer (.out) and transmits changes if open. */
apx_error_t apx_node_instance_write_provide_port_data(
  apx_node_instance_t *self, apx_size_t offset, uint8_t const *data, apx_size_t size);

// Static Node API

/** Constructs a hosted static apx_node_instance_t from a validated descriptor and stores it in out_node. */
apx_error_t apx_node_instance_create_static_node(
  apx_static_node_desc_t const *desc, apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node);
/** Returns true if this node instance was constructed as a hosted static node. */
bool apx_node_instance_is_static(apx_node_instance_t const *self);
/** Returns true if this node carries pre-compressed or dynamically compressed definition bytes. */
bool apx_node_instance_has_compressed_definition(apx_node_instance_t const *self);
/** Returns true if the node's client connection is currently connected to an APX server. */
bool apx_node_instance_is_client_connected(apx_node_instance_t const *self);
/** Resets runtime file handles and .cin/.cout counts to 0 (emitting count-to-0 callbacks) on disconnect. */
void apx_node_instance_on_client_disconnected(apx_node_instance_t *self);

// FileNotificationHandler API

/** RemoteFile open notification callback registered with apx_file_t. */
apx_error_t apx_node_instance_vfile_open_notify(void *arg, apx_file_t *file);
/** RemoteFile close notification callback registered with apx_file_t. */
apx_error_t apx_node_instance_vfile_close_notify(void *arg, apx_file_t *file);
/** RemoteFile write notification callback registered with apx_file_t. */
apx_error_t apx_node_instance_vfile_write_notify(
  void *arg, apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size);

// Port Connector Change API

/** Returns the pending require-port connector change table, optionally creating it if absent. */
apx_port_connector_change_table_t *apx_node_instance_get_require_port_connector_changes(
  apx_node_instance_t *self, bool auto_create);
/** Returns the pending provide-port connector change table, optionally creating it if absent. */
apx_port_connector_change_table_t *apx_node_instance_get_provide_port_connector_changes(
  apx_node_instance_t *self, bool auto_create);
/** Clears (and optionally frees) pending require-port connector changes. */
void apx_node_instance_clear_require_port_connector_changes(apx_node_instance_t *self, bool release_memory);
/** Clears (and optionally frees) pending provide-port connector changes. */
void apx_node_instance_clear_provide_port_connector_changes(apx_node_instance_t *self, bool release_memory);
/** Processes server-side disconnect cleanup for require ports listed in connector_changes. */
apx_error_t apx_node_instance_handle_require_ports_disconnected(
  apx_node_instance_t *self, apx_port_connector_change_table_t *connector_changes);
/** Processes server-side disconnect cleanup for provide ports listed in connector_changes. */
apx_error_t apx_node_instance_handle_provide_ports_disconnected(
  apx_node_instance_t *self, apx_port_connector_change_table_t *connector_changes);

// Data Routing API

/** Copies initial/current data from provide_port to require_port and updates .cin count on connect. */
apx_error_t apx_node_instance_handle_require_port_connected_to_provide_port(
  apx_port_instance_t *require_port, apx_port_instance_t *provide_port);
/** Updates the provide port's connector list and .cout count when a new require port subscribes. */
apx_error_t apx_node_instance_handle_provide_port_connected_to_require_port(
  apx_port_instance_t *provide_port, apx_port_instance_t *require_port);
/** Resets require_port to its init value (when last provider leaves) and updates .cin count. */
apx_error_t apx_node_instance_handle_require_port_disconnected_from_provide_port(
  apx_port_instance_t *require_port, apx_port_instance_t *provide_port);

// ConnectorTable API

/** Allocates the server-side provide-port connector table for this node instance. */
apx_error_t apx_node_instance_build_connector_table(apx_node_instance_t *self);
/** Acquires the node instance's internal connector-table mutex. */
void apx_node_instance_lock_port_connector_table(apx_node_instance_t *self);
/** Releases the node instance's internal connector-table mutex. */
void apx_node_instance_unlock_port_connector_table(apx_node_instance_t *self);
/** Returns the list of connected require ports for provide port port_id (caller must hold connector lock). */
apx_port_connector_list_t *apx_node_instance_get_provide_port_connectors(
  apx_node_instance_t *self, apx_port_id_t port_id);
/** Clears and frees all entries in the node's provide-port connector table. */
void apx_node_instance_clear_connector_table(apx_node_instance_t *self);

// Version API

/** Sets the APX IDL major and minor version numbers for this node instance. */
void apx_node_instance_set_version(apx_node_instance_t *self, int32_t major_version, int32_t minor_version);
/** Returns the APX IDL major version number of this node instance. */
int32_t apx_node_instance_get_major_version(const apx_node_instance_t *self);
/** Returns the APX IDL minor version number of this node instance. */
int32_t apx_node_instance_get_minor_version(const apx_node_instance_t *self);

// Port Count File API

/** Returns a borrowed pointer to the node's .cout RemoteFile, or NULL if absent. */
apx_file_t *apx_node_instance_get_provide_port_count_file(const apx_node_instance_t *self);
/** Returns a borrowed pointer to the node's .cin RemoteFile, or NULL if absent. */
apx_file_t *apx_node_instance_get_require_port_count_file(const apx_node_instance_t *self);
/** Associates the .cout RemoteFile handle with this node instance. */
void apx_node_instance_set_provide_port_count_file(apx_node_instance_t *self, apx_file_t *file);
/** Associates the .cin RemoteFile handle with this node instance. */
void apx_node_instance_set_require_port_count_file(apx_node_instance_t *self, apx_file_t *file);
/** Updates and transmits the APX IDL v1.3 consumer count (.cout) for a provide port (server side). */
apx_error_t apx_node_instance_send_provide_port_count_data(
  apx_node_instance_t *self, apx_port_id_t port_id, apx_port_count_t count);
/** Updates and transmits the APX IDL v1.3 provider count (.cin) for a require port (server side). */
apx_error_t apx_node_instance_send_require_port_count_data(
  apx_node_instance_t *self, apx_port_id_t port_id, apx_port_count_t count);
/** Thread-safely reads the current .cout consumer count for a provide port. */
apx_port_count_t apx_node_instance_get_provide_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id);
/** Thread-safely reads the current .cin provider count for a require port. */
apx_port_count_t apx_node_instance_get_require_port_connection_count(
  apx_node_instance_t const *self, apx_port_id_t port_id);
/** Thread-safely reads the current peer connection count for a port of the given direction and ID. */
apx_port_count_t apx_node_instance_get_port_connection_count(
  apx_node_instance_t const *self, apx_port_type_t port_type, apx_port_id_t port_id);
/** Marks the node instance as closing to prevent new routing writes during teardown. */
void apx_node_instance_set_closing(apx_node_instance_t *self, bool is_closing);
/** Returns true if the node instance has been marked as closing. */
bool apx_node_instance_is_closing(const apx_node_instance_t *self);
/** Returns the parent connection base associated with this node instance, or NULL if detached. */
struct apx_connection_base_tag *apx_node_instance_get_connection(apx_node_instance_t const *self);
/** Returns the unique connection ID of this node's parent connection, or 0 if detached. */
uint32_t apx_node_instance_get_connection_id(apx_node_instance_t const *self);

// Batch API

/** Begins (or nests) a write-coalescing batch for .in, .cin, and .cout updates on this node. */
void apx_node_instance_begin_batch(apx_node_instance_t *self);
/** Ends a write-coalescing batch and flushes coalesced dirty ranges when the outermost batch closes. */
apx_error_t apx_node_instance_end_batch(apx_node_instance_t *self);

#ifdef __cplusplus
}
#endif

#endif // APX_NODE_INSTANCE_H
