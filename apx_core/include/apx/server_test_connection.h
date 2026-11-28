/*****************************************************************************
 * \file      server_test_connection.h
 * \author    Conny Gustafsson
 * \date      2018-12-09
 * \brief     Server unit test connection
 *
 * Copyright (c) 2018-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#ifndef APX_SERVER_TEST_CONNECTION_H
#define APX_SERVER_TEST_CONNECTION_H

//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "adt_ary.h"
#include "adt_bytearray.h"
#include "apx/error.h"
#include "apx/file_info.h"
#include "apx/server_connection.h"
#include <stdbool.h>


//////////////////////////////////////////////////////////////////////////////
// PUBLIC CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
typedef struct apx_server_test_connection_tag
{
  apx_server_connection_t base;
  adt_ary_t *transmit_log; // strong references to adt_bytearray_t
  adt_bytearray_t transmit_buffer;
  apx_size_t default_buffer_size;
  apx_size_t pending_bytes;
  apx_node_manager_t node_manager;
  bool compatibility_mode;
  rmf_version_id_t protocol_version_id;
  apx_connection_type_t connection_type;
} apx_server_test_connection_t;

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
apx_error_t apx_server_test_connection_create(apx_server_test_connection_t *self);
void apx_server_test_connection_destroy(apx_server_test_connection_t *self);
void apx_server_test_connection_vdestroy(void *arg);
apx_server_test_connection_t *apx_server_test_connection_new(void);
void apx_server_test_connection_delete(apx_server_test_connection_t *self);
apx_connection_type_t apx_server_test_connection_get_connection_type(apx_server_test_connection_t const *self);
apx_size_t apx_server_test_connection_get_num_header_size(apx_server_test_connection_t const *self);
rmf_version_id_t apx_server_test_connection_get_rmf_proto_id(apx_server_test_connection_t const *self);
apx_error_t apx_server_test_connection_get_last_error(apx_server_test_connection_t const *self);


// BaseConnection API
void apx_server_test_connection_start(apx_server_test_connection_t *self);
void apx_server_test_connection_vstart(void *arg);
void apx_server_test_connection_close(apx_server_test_connection_t *self);
void apx_server_test_connection_vclose(void *arg);

// ConnectionInterface API
int32_t apx_server_test_connection_vtransmit_max_bytes_avaiable(void *arg);
int32_t apx_server_test_connection_vtransmit_current_bytes_avaiable(void *arg);
void apx_server_test_connection_vtransmit_begin(void *arg);
void apx_server_test_connection_vtransmit_end(void *arg);
apx_error_t apx_server_test_connection_vtransmit_data_message(void *arg, uint32_t write_address, bool more_bit,
  uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
apx_error_t apx_server_test_connection_vtransmit_direct_message(
  void *arg, uint8_t const *msg_data, int32_t msg_size, int32_t *bytes_available);
apx_error_t apx_server_test_connection_remote_file_published_notification(
  apx_server_test_connection_t *self, apx_file_t *file);
apx_error_t apx_server_test_connection_remote_file_write_notification(
  apx_server_test_connection_t *self, apx_file_t *file, uint32_t offset, uint8_t const *data, apx_size_t size);

// Log API
int32_t apx_server_test_connection_log_length(apx_server_test_connection_t *self);
adt_bytearray_t *apx_server_test_connection_get_log_packet(apx_server_test_connection_t *self, int32_t index);
void apx_server_test_connection_clear_log(apx_server_test_connection_t *self);

// Test-case API
void apx_server_test_connection_set_tester_protocol_version(apx_server_test_connection_t *self, rmf_version_id_t id);
void apx_server_test_connection_set_tester_connection_type(
  apx_server_test_connection_t *self, apx_connection_type_t connection_type);
apx_file_manager_t *apx_server_test_connection_get_file_manager(apx_server_test_connection_t *self);
apx_node_manager_t *apx_server_test_connection_get_node_manager(apx_server_test_connection_t *self);
apx_error_t apx_server_test_connection_send_greeting_header(apx_server_test_connection_t *self);
apx_error_t apx_server_test_connection_send_custom_greeting_header(
  apx_server_test_connection_t *self, char const *greeting);
apx_error_t apx_server_test_connection_request_open_local_file(
  apx_server_test_connection_t *self, char const *file_name);
apx_error_t apx_server_test_connection_publish_remote_file(
  apx_server_test_connection_t *self, uint32_t address, char const *file_name, apx_size_t file_size);
apx_error_t apx_server_test_connection_publish_remote_signed_file(apx_server_test_connection_t *self, uint32_t address,
  char const *file_name, apx_size_t file_size, uint8_t const *digest_data, uint8_t signature_type,
  uint8_t const *signature_data);
apx_error_t apx_server_test_connection_write_remote_data(
  apx_server_test_connection_t *self, uint32_t address, uint8_t const *payload_data, apx_size_t payload_size);
apx_node_instance_t *apx_server_test_connection_find_node(apx_server_test_connection_t *self, char const *name);
apx_error_t apx_server_test_connection_build_node(apx_server_test_connection_t *self, char const *definition_text);
void apx_server_test_connection_run(apx_server_test_connection_t *self);
void apx_server_test_connection_enable_compatibility_mode(apx_server_test_connection_t *self);
void apx_server_test_connection_set_connection_id(apx_server_test_connection_t *self, uint32_t connection_id);


#endif // APX_SERVER_TEST_CONNECTION_H
