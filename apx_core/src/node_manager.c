/*****************************************************************************
 * \file      node_manager.c
 * \author    Conny Gustafsson
 * \date      2019-12-29
 * \brief     Manager for apx_node_instance objects
 *
 * Copyright (c) 2019-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/node_manager.h"
#include "apx/compress.h"
#include "apx/connection_base.h"
#include "apx/crypto.h"
#include "apx/server.h"
#include "apx/vm.h"
#include <assert.h>
#include <malloc.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t create_node_instance(
  apx_node_manager_t *self, apx_node_t const *node, uint8_t const *definition_data, apx_size_t definition_size);
static apx_error_t build_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node);
static void attach_node(apx_node_manager_t *self, apx_node_instance_t *node_instance);
static apx_error_t create_ports_on_node_instance(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  apx_node_t const *node, apx_size_t *expected_provide_port_data_size, apx_size_t *expected_require_port_data_size);
static apx_error_t create_init_data_on_node_instance(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  apx_node_t const *node, apx_size_t expected_provide_port_data_size, size_t expected_require_port_data_size);
static apx_error_t create_port_init_data(
  apx_vm_t *vm, apx_port_instance_t *port_instance, dtl_dv_t *value, uint8_t *data, size_t data_size);
static apx_error_t create_data_element_list_on_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node);
static apx_error_t update_data_element_list_on_port(
  adt_ary_t *list, adt_hash_t *map, apx_port_instance_t *port_instance, apx_port_t const *parsed_port);
static apx_error_t create_computation_list_on_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node);
static apx_error_t update_computation_list_on_port(
  adt_ary_t *list, adt_hash_t *map, apx_port_instance_t *port_instance, apx_port_t const *parsed_port);
static apx_error_t create_port_signatures_on_node_instance(apx_node_instance_t *node_instance);
static apx_error_t parse_and_compile_definition(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  uint8_t const *definition_data, size_t definition_size, bool replace_node_data,
  apx_definition_failure_stage_t *out_stage);
static apx_error_t finalize_restored_node_instance(apx_node_instance_t *node_instance);
static apx_error_t init_node_instance_from_file_info(
  apx_node_manager_t *self, rmf_file_info_t const *file_info, bool *file_open_request);
static apx_error_t ensure_dynamic_pipeline(apx_node_manager_t *self);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

void apx_node_manager_create(apx_node_manager_t *self, apx_mode_t mode)
{
  if ((self != NULL) && ((mode == APX_CLIENT_MODE) || (mode == APX_SERVER_MODE)))
  {
    self->mode = mode;
    self->definition_compression_enabled = false;
    self->definition_compression_level = APX_COMPRESSION_DEFAULT_LEVEL;
    self->last_attached = NULL;
    self->parent_connection = NULL;
    self->last_error_line = 0;
    self->parser = NULL;
    self->compiler = NULL;
    self->stream = NULL;
    adt_hash_create(&self->instance_map, apx_node_instance_vdelete);
    MUTEX_INIT(self->lock);
  }
}

void apx_node_manager_destroy(apx_node_manager_t *self)
{
  if (self != NULL)
  {
    if (self->parser != NULL)
    {
      apx_parser_delete(self->parser);
      self->parser = NULL;
    }
    if (self->stream != NULL)
    {
      apx_istream_destroy(self->stream);
      free(self->stream);
      self->stream = NULL;
    }
    adt_hash_destroy(&self->instance_map);
    if (self->compiler != NULL)
    {
      apx_compiler_delete(self->compiler);
      self->compiler = NULL;
    }
    MUTEX_DESTROY(self->lock);
  }
}

apx_node_manager_t *apx_node_manager_new(apx_mode_t mode)
{
  apx_node_manager_t *self = (apx_node_manager_t *)malloc(sizeof(apx_node_manager_t));
  if (self != NULL)
  {
    apx_node_manager_create(self, mode);
  }
  return self;
}

void apx_node_manager_delete(apx_node_manager_t *self)
{
  if (self != NULL)
  {
    apx_node_manager_destroy(self);
    free(self);
  }
}


// Client-side API
apx_error_t apx_node_manager_build_node(apx_node_manager_t *self, char const *definition_text)
{
  if ((self != NULL) && (definition_text != NULL))
  {
    self->last_error_line = 0;
    size_t definition_size = strlen(definition_text);
    if (definition_size > UINT32_MAX)
    {
      return APX_LENGTH_ERROR;
    }
    apx_error_t result = ensure_dynamic_pipeline(self);
    if (result != APX_NO_ERROR)
    {
      return result;
    }
    result = apx_parser_parse_cstr(self->parser, definition_text);
    apx_node_t *node = NULL;
    if (result != APX_NO_ERROR)
    {
      self->last_error_line = apx_parser_get_error_line(self->parser);
      return result;
    }
    node = apx_parser_take_last_node(self->parser);
    assert(node != NULL);
    result = create_node_instance(self, node, (uint8_t const *)definition_text, (apx_size_t)definition_size);
    apx_node_delete(node);
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_manager_attach_static_node(apx_node_manager_t *self, apx_static_node_desc_t const *desc,
  apx_static_node_handlers_t const *handlers, apx_node_instance_t **out_node)
{
  if (out_node != NULL)
  {
    *out_node = NULL;
  }
  if ((self == NULL) || (self->mode != APX_CLIENT_MODE) || (desc == NULL))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_error_t rc = apx_static_node_validate_desc(desc, handlers);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  if (apx_node_manager_find(self, desc->name) != NULL)
  {
    return APX_NODE_ALREADY_EXISTS_ERROR;
  }
  apx_node_instance_t *node_instance = NULL;
  rc = apx_node_instance_create_static_node(desc, handlers, &node_instance);
  if (rc != APX_NO_ERROR)
  {
    return rc;
  }
  MUTEX_LOCK(self->lock);
  if (adt_hash_value(&self->instance_map, desc->name) != NULL)
  {
    MUTEX_UNLOCK(self->lock);
    apx_node_instance_delete(node_instance);
    return APX_NODE_ALREADY_EXISTS_ERROR;
  }
  adt_hash_set(&self->instance_map, apx_node_instance_get_name(node_instance), (void *)node_instance);
  apx_node_instance_set_parent(node_instance, self);
  self->last_attached = node_instance;
  MUTEX_UNLOCK(self->lock);
  if (out_node != NULL)
  {
    *out_node = node_instance;
  }
  return APX_NO_ERROR;
}

void apx_node_manager_on_client_disconnected(apx_node_manager_t *self)
{
  if ((self != NULL) && (self->mode == APX_CLIENT_MODE))
  {
    adt_ary_t nodes;
    adt_ary_create(&nodes, NULL);
    int32_t const count = apx_node_manager_values(self, &nodes);
    for (int32_t i = 0; i < count; ++i)
    {
      apx_node_instance_t *node = (apx_node_instance_t *)adt_ary_value(&nodes, i);
      apx_node_instance_on_client_disconnected(node);
    }
    adt_ary_destroy(&nodes);
  }
}

bool apx_node_manager_has_dynamic_pipeline(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    return (self->parser != NULL) && (self->compiler != NULL) && (self->stream != NULL);
  }
  return false;
}

// Server-side API
apx_error_t apx_node_manager_init_node_from_file_info(
  apx_node_manager_t *self, rmf_file_info_t const *file_info, bool *file_open_request)
{
  if ((self != NULL) && (file_info != NULL) && (file_open_request != NULL))
  {
    if (rmf_file_info_name_ends_with(file_info, ".apx"))
    {
      return init_node_instance_from_file_info(self, file_info, file_open_request);
    }
    return APX_INVALID_FILE_ERROR;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_manager_build_node_from_data(apx_node_manager_t *self, apx_node_instance_t *node_instance)
{
  if (self != NULL && (node_instance != NULL))
  {
    self->last_error_line = 0;
    apx_file_t *def_file = apx_node_instance_get_definition_file(node_instance);
    apx_definition_failure_stage_t stage = APX_DEFINITION_STAGE_ALLOCATION;
    apx_error_t result = APX_NO_ERROR;
    apx_error_t response_code = APX_NO_ERROR;
    apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
    if (node_data == NULL)
    {
      return APX_NULL_PTR_ERROR;
    }
    size_t definition_size = (size_t)apx_node_data_definition_data_size(node_data);
    if (definition_size == 0u)
    {
      return APX_LENGTH_ERROR;
    }
    uint8_t *definition_data = apx_node_data_take_definition_data_snapshot(node_data);
    if (definition_data == NULL)
    {
      result = APX_MEM_ERROR;
      goto rejected;
    }
    if ((def_file != NULL) && apx_file_is_compressed(def_file))
    {
      uint32_t const uncompressed_size = apx_file_get_uncompressed_size(def_file);
      if ((uncompressed_size == 0u) || (uncompressed_size > APX_MAX_FILE_SIZE))
      {
        stage = APX_DEFINITION_STAGE_ADMISSION;
        result = APX_FILE_TOO_LARGE_ERROR;
        goto rejected;
      }
      uint8_t *uncompressed_data = (uint8_t *)malloc((size_t)uncompressed_size + 1u);
      if (uncompressed_data == NULL)
      {
        result = APX_MEM_ERROR;
        goto rejected;
      }
      size_t dst_len = (size_t)uncompressed_size;
      apx_error_t const dec_res =
        apx_decompress(uncompressed_data, &dst_len, definition_data, definition_size, (size_t)uncompressed_size);
      free(definition_data);
      definition_data = uncompressed_data;
      if ((dec_res != APX_NO_ERROR) || (dst_len != (size_t)uncompressed_size))
      {
        stage = dec_res == APX_MEM_ERROR ? APX_DEFINITION_STAGE_ALLOCATION : APX_DEFINITION_STAGE_DECOMPRESSION;
        result = (dec_res != APX_NO_ERROR) ? dec_res : APX_LENGTH_ERROR;
        response_code = dec_res == APX_MEM_ERROR ? APX_MEM_ERROR : APX_PARSE_ERROR;
        goto rejected;
      }
      uncompressed_data[uncompressed_size] = '\0';
      definition_size = (size_t)uncompressed_size;
    }
    bool has_verified_sha256 = false;
    bool client_advertised_sha256 = false;
    uint8_t verified_hash[RMF_SHA256_SIZE];
    if (def_file != NULL)
    {
      rmf_digest_type_t const digest_type = apx_file_get_digest_type(def_file);
      if (digest_type == RMF_DIGEST_TYPE_SHA1)
      {
        stage = APX_DEFINITION_STAGE_ADMISSION;
        result = APX_UNSUPPORTED_ERROR;
        goto rejected;
      }
      if (digest_type == RMF_DIGEST_TYPE_SHA256)
      {
        apx_error_t const hash_res = apx_crypto_sha256(definition_data, definition_size, verified_hash);
        if ((hash_res != APX_NO_ERROR) ||
          (memcmp(verified_hash, apx_file_get_digest_data(def_file), RMF_SHA256_SIZE) != 0))
        {
          if (apx_file_is_signed(def_file))
          {
            stage = APX_DEFINITION_STAGE_SIGNATURE;
            result = (hash_res != APX_NO_ERROR) ? hash_res : APX_SIGNATURE_VERIFICATION_ERROR;
            response_code = result;
          }
          else
          {
            stage = APX_DEFINITION_STAGE_DIGEST;
            result = (hash_res != APX_NO_ERROR) ? hash_res : APX_CHECKSUM_ERROR;
            response_code = APX_PARSE_ERROR;
          }
          goto rejected;
        }
        has_verified_sha256 = true;
        client_advertised_sha256 = true;
      }
    }
    apx_server_t *server = apx_node_instance_get_server(node_instance);
    if ((server != NULL) && !(node_instance->signature_preverified && has_verified_sha256))
    {
      rmf_signature_type_t sig_type =
        (def_file != NULL) ? apx_file_get_signature_type(def_file) : RMF_SIGNATURE_TYPE_NONE;
      uint8_t const *sig_data = (def_file != NULL) ? apx_file_get_signature_data(def_file) : NULL;
      size_t sig_len = (sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256) ? RMF_SIGNATURE_SIZE_ECDSA_P256 : 0;

      apx_error_t verify_result =
        apx_server_verify_node_signature(server, sig_type, sig_data, sig_len, definition_data, definition_size);
      if (verify_result != APX_NO_ERROR)
      {
        stage = APX_DEFINITION_STAGE_SIGNATURE;
        result = verify_result;
        goto rejected;
      }
    }
    bool const replace_compressed = (def_file != NULL) && apx_file_is_compressed(def_file);
    apx_node_cache_t *cache = (server != NULL) ? apx_server_get_node_cache(server) : NULL;
    bool const bin_enabled = (cache != NULL) && apx_node_cache_is_binary_enabled(cache);
    if (bin_enabled && !has_verified_sha256)
    {
      if (apx_crypto_sha256(definition_data, definition_size, verified_hash) == APX_NO_ERROR)
      {
        has_verified_sha256 = true;
      }
    }

    bool post_transfer_bin_hit = false;
    if (bin_enabled && has_verified_sha256 && (self->mode == APX_SERVER_MODE))
    {
      char const *node_name = apx_node_instance_get_name(node_instance);
      apx_error_t bin_rc = apx_node_cache_lookup_binary(
        cache, node_name, verified_hash, (uint32_t)definition_size, false, node_instance, NULL);
      if (bin_rc == APX_NO_ERROR)
      {
        if (replace_compressed)
        {
          bin_rc = apx_node_data_replace_definition_data(node_data, definition_data, (apx_size_t)definition_size);
        }
        if (bin_rc == APX_NO_ERROR)
        {
          bin_rc = finalize_restored_node_instance(node_instance);
        }
        if (bin_rc == APX_NO_ERROR)
        {
          apx_node_instance_set_cache_hit_type(node_instance, APX_CACHE_HIT_BINARY);
          post_transfer_bin_hit = true;
        }
        else
        {
          apx_node_cache_invalidate_binary(cache, node_name, verified_hash);
          apx_server_log(server, APX_LOG_LEVEL_WARNING,
            "Invalid binary cache entry for node '%s' (%s); falling back to compilation",
            (node_name != NULL) ? node_name : "<unknown>", apx_strerror(bin_rc));
        }
      }
      else if (bin_rc != APX_FILE_NOT_FOUND_ERROR)
      {
        apx_server_log(server, APX_LOG_LEVEL_WARNING,
          "Invalid binary cache entry for node '%s' (%s); falling back to compilation",
          (node_name != NULL) ? node_name : "<unknown>", apx_strerror(bin_rc));
      }
    }

    if (!post_transfer_bin_hit)
    {
      result =
        parse_and_compile_definition(self, node_instance, definition_data, definition_size, replace_compressed, &stage);
      if (result != APX_NO_ERROR)
      {
        goto rejected;
      }
      if ((server != NULL) && (cache != NULL) && !apx_node_cache_is_read_only(cache) && has_verified_sha256)
      {
        char const *node_name = apx_node_instance_get_name(node_instance);
        if ((def_file != NULL) && client_advertised_sha256 && apx_node_cache_is_text_enabled(cache))
        {
          apx_error_t cache_rc =
            apx_node_cache_store_text(cache, node_name, verified_hash, definition_data, (uint32_t)definition_size);
          if (cache_rc != APX_NO_ERROR)
          {
            apx_server_log(server, APX_LOG_LEVEL_WARNING, "Failed to write text cache for node '%s': %s",
              (node_name != NULL) ? node_name : "<unknown>", apx_strerror(cache_rc));
          }
        }
        if (bin_enabled)
        {
          apx_error_t bin_store_rc =
            apx_node_cache_store_binary(cache, node_name, verified_hash, (uint32_t)definition_size, node_instance);
          if (bin_store_rc != APX_NO_ERROR)
          {
            apx_server_log(server, APX_LOG_LEVEL_WARNING, "Failed to write binary cache for node '%s': %s",
              (node_name != NULL) ? node_name : "<unknown>", apx_strerror(bin_store_rc));
          }
        }
      }
    }
    if (self->parent_connection != NULL)
    {
      result = apx_node_instance_attach_to_file_manager(
        node_instance, apx_connection_base_get_file_manager(self->parent_connection));
      if (result != APX_NO_ERROR)
      {
        stage = APX_DEFINITION_STAGE_COMPILATION;
        goto rejected;
      }
    }
    free(definition_data);
    if (self->parent_connection != NULL)
    {
      if ((def_file == NULL) ||
        (apx_file_manager_receiver_active_address(&self->parent_connection->file_manager.receiver) ==
          apx_file_get_address_without_flags(def_file)))
      {
        apx_file_manager_receiver_reset(&self->parent_connection->file_manager.receiver);
      }
    }
    if (server != NULL && node_instance->definition_memory_reservation != 0u)
    {
      apx_server_release_definition_memory(server, node_instance->definition_memory_reservation);
      node_instance->definition_memory_reservation = 0u;
    }
    apx_node_instance_set_definition_data_state(node_instance, APX_DATA_STATE_SYNCHRONIZED);
    if (result == APX_NO_ERROR)
    {
      if (server != NULL)
      {
        char const *name = apx_node_instance_get_name(node_instance);
        uint32_t const connection_id = apx_node_instance_get_connection_id(node_instance);
        char const *suffix =
          (apx_node_instance_get_cache_hit_type(node_instance) == APX_CACHE_HIT_BINARY) ? " (cache hit: binary)" : "";
        if (connection_id != APX_INVALID_CONNECTION_ID)
        {
          apx_server_log(server, APX_LOG_LEVEL_INFO, "[%u] Server created node %s%s", connection_id,
            (name != NULL) ? name : "<unknown>", suffix);
        }
        else
        {
          apx_server_log(
            server, APX_LOG_LEVEL_INFO, "Server created node %s%s", (name != NULL) ? name : "<unknown>", suffix);
        }
      }
    }
    return result;

rejected:
    free(definition_data);
    if (response_code == APX_NO_ERROR)
    {
      response_code = result;
    }
    if (def_file != NULL)
    {
      return apx_node_manager_reject_definition(self, def_file, stage, result, response_code);
    }
    return result;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_node_manager_complete_cached_node(apx_node_manager_t *self, apx_node_instance_t *node_instance)
{
  if (self == NULL || node_instance == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  apx_file_t *def_file = apx_node_instance_get_definition_file(node_instance);
  apx_server_t *server = apx_node_instance_get_server(node_instance);
  if (self->parent_connection != NULL)
  {
    apx_error_t result = apx_node_instance_attach_to_file_manager(
      node_instance, apx_connection_base_get_file_manager(self->parent_connection));
    if (result != APX_NO_ERROR)
    {
      if (def_file != NULL)
      {
        return apx_node_manager_reject_definition(self, def_file, APX_DEFINITION_STAGE_COMPILATION, result, result);
      }
      return result;
    }
  }
  if (server != NULL && node_instance->definition_memory_reservation != 0u)
  {
    apx_server_release_definition_memory(server, node_instance->definition_memory_reservation);
    node_instance->definition_memory_reservation = 0u;
  }
  apx_node_instance_set_definition_data_state(node_instance, APX_DATA_STATE_SYNCHRONIZED);
  if (server != NULL)
  {
    char const *name = apx_node_instance_get_name(node_instance);
    uint32_t const connection_id = apx_node_instance_get_connection_id(node_instance);
    char const *hit_label =
      (apx_node_instance_get_cache_hit_type(node_instance) == APX_CACHE_HIT_BINARY) ? "binary" : "text";
    if (connection_id != APX_INVALID_CONNECTION_ID)
    {
      apx_server_log(server, APX_LOG_LEVEL_INFO, "[%u] Server created node %s (cache hit: %s)", connection_id,
        (name != NULL) ? name : "<unknown>", hit_label);
    }
    else
    {
      apx_server_log(server, APX_LOG_LEVEL_INFO, "Server created node %s (cache hit: %s)",
        (name != NULL) ? name : "<unknown>", hit_label);
    }
  }
  return APX_NO_ERROR;
}

apx_error_t apx_node_manager_reject_definition(apx_node_manager_t *self, apx_file_t *file,
  apx_definition_failure_stage_t stage, apx_error_t error_code, apx_error_t response_code)
{
  assert(self != NULL && file != NULL);
  rmf_file_info_t const *file_info = apx_file_get_file_info(file);
  char name[RMF_MAX_FILE_NAME_SIZE + 1u];
  rmf_file_info_copy_base_name(file_info, name, sizeof(name));
  apx_file_close(file);
  apx_file_set_notification_handler(file, NULL);
  if (self->parent_connection != NULL)
  {
    uint32_t const file_addr = apx_file_get_address_without_flags(file);
    if (apx_file_manager_receiver_active_address(&self->parent_connection->file_manager.receiver) == file_addr)
    {
      apx_file_manager_receiver_reset(&self->parent_connection->file_manager.receiver);
    }
  }
  if (self->parent_connection != NULL && self->mode == APX_SERVER_MODE)
  {
    apx_server_connection_definition_rejected(
      (apx_server_connection_t *)self->parent_connection, file_info, stage, error_code, response_code);
  }
  if (self->parent_connection != NULL)
  {
    apx_error_t const send_error = apx_file_manager_send_error_code(
      apx_connection_base_get_file_manager(self->parent_connection), response_code, name[0] != '\0' ? name : NULL);
    if (send_error != APX_NO_ERROR && self->mode == APX_SERVER_MODE)
    {
      apx_server_t *server = ((apx_server_connection_t *)self->parent_connection)->parent;
      if (server != NULL)
      {
        apx_server_log(
          server, APX_LOG_LEVEL_ERROR, "Failed to send definition rejection: %s", apx_strerror(send_error));
      }
    }
  }
  if (name[0] != '\0')
  {
    apx_node_instance_t *node = apx_node_manager_find(self, name);
    if (node != NULL && apx_node_instance_get_definition_file(node) == file)
    {
      apx_server_t *server = apx_node_instance_get_server(node);
      if (server != NULL)
      {
        apx_server_take_global_lock(server);
      }
      adt_hash_remove(&self->instance_map, name);
      if (self->last_attached == node)
      {
        self->last_attached = NULL;
      }
      if (server != NULL)
      {
        apx_server_release_global_lock(server);
      }
      if (self->parent_connection != NULL)
      {
        apx_file_manager_shared_t *shared = &self->parent_connection->file_manager.shared;
        MUTEX_LOCK(shared->lock);
        adt_list_t const *lists[] = {
          apx_file_map_get_list(&shared->local_file_map), apx_file_map_get_list(&shared->remote_file_map)};
        for (size_t i = 0u; i < 2u; ++i)
        {
          adt_list_elem_t *iter = adt_list_iter_first(lists[i]);
          while (iter != NULL)
          {
            apx_file_t *attached_file = (apx_file_t *)iter->pItem;
            MUTEX_LOCK(attached_file->lock);
            bool const owned = attached_file->notification_handler.arg == node;
            MUTEX_UNLOCK(attached_file->lock);
            if (owned)
            {
              apx_file_close(attached_file);
              apx_file_set_notification_handler(attached_file, NULL);
            }
            iter = adt_list_iter_next(iter);
          }
        }
        MUTEX_UNLOCK(shared->lock);
      }
      apx_node_instance_delete(node);
    }
  }
  return error_code;
}

// Common API
struct apx_node_instance_tag *apx_node_manager_get_last_attached(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    return self->last_attached;
  }
  return NULL;
}

apx_size_t apx_node_manager_length(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    return adt_hash_length(&self->instance_map);
  }
  return 0u;
}

adt_ary_t *apx_node_manager_get_nodes(apx_node_manager_t *self)
{
  if (self != NULL)
  {
    adt_ary_t *array = adt_ary_new(NULL);
    if (array != NULL)
    {
      (void)adt_hash_values(&self->instance_map, array);
    }
    return array;
  }
  return NULL;
}

struct apx_node_instance_tag *apx_node_manager_find(apx_node_manager_t const *self, char const *name)
{
  if (self != NULL)
  {
    return adt_hash_value(&self->instance_map, name);
  }
  return NULL;
}

void apx_node_manager_set_connection(apx_node_manager_t *self, struct apx_connection_base_tag *connection)
{
  if (self != NULL)
  {
    self->parent_connection = connection;
  }
}

struct apx_connection_base_tag *apx_node_manager_get_connection(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    return self->parent_connection;
  }
  return NULL;
}

apx_error_t apx_node_manager_on_definition_data_written(
  apx_node_manager_t *self, struct apx_node_instance_tag *node_instance, uint32_t offset, apx_size_t size)
{
  if (self != NULL && node_instance != NULL)
  {
    apx_error_t retval = APX_NO_ERROR;
    apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
    if (node_data == NULL)
    {
      return APX_NULL_PTR_ERROR;
    }
    if ((offset == 0u) && (size == apx_node_data_definition_data_size(node_data)))
    {
      retval = apx_node_manager_build_node_from_data(self, node_instance);
      if (retval != APX_NO_ERROR && self->mode == APX_SERVER_MODE)
      {
        retval = APX_NO_ERROR;
      }
    }
    else
    {
      if (self->mode == APX_SERVER_MODE)
      {
        apx_file_t *def_file = apx_node_instance_get_definition_file(node_instance);
        if (def_file != NULL)
        {
          apx_node_manager_reject_definition(
            self, def_file, APX_DEFINITION_STAGE_TRANSFER, APX_FILE_NOT_COMPLETE_ERROR, APX_FILE_NOT_COMPLETE_ERROR);
          return APX_NO_ERROR;
        }
      }
      retval = APX_FILE_NOT_COMPLETE_ERROR;
    }
    return retval;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

void apx_node_manager_on_require_port_written(
  apx_node_manager_t *self, apx_port_instance_t *port_instance, uint8_t const *raw_data, apx_size_t data_size)
{
  if (self != NULL)
  {
    apx_connection_base_require_port_write_notification(self->parent_connection, port_instance, raw_data, data_size);
  }
}

int32_t apx_node_manager_values(apx_node_manager_t *self, adt_ary_t *array)
{
  if ((self != NULL) && (array != 0))
  {
    int32_t retval;
    MUTEX_LOCK(self->lock);
    retval = adt_hash_values(&self->instance_map, array);
    MUTEX_UNLOCK(self->lock);
    return retval;
  }
  return -1;
}

int32_t apx_node_manager_get_error_line(apx_node_manager_t *self)
{
  if (self != NULL)
  {
    if (self->last_error_line > 0)
    {
      return self->last_error_line;
    }
    if (self->parser == NULL)
    {
      return 0;
    }
    return apx_parser_get_error_line(self->parser);
  }
  return -1;
}

int32_t apx_node_manager_get_error_column(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    if ((self->parser == NULL) || (self->parser->last_error == APX_NO_ERROR))
    {
      return 0;
    }
    return apx_parser_get_error_column(self->parser);
  }
  return -1;
}

int32_t apx_node_manager_get_error_offset(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    if ((self->parser == NULL) || (self->parser->last_error == APX_NO_ERROR))
    {
      return -1;
    }
    return apx_parser_get_error_offset(self->parser);
  }
  return -1;
}

adt_str_t *apx_node_manager_format_parse_error(apx_node_manager_t const *self, char const *file_name)
{
  if ((self != NULL) && (self->parser != NULL))
  {
    return apx_parser_format_error(self->parser, file_name);
  }
  return NULL;
}

int32_t apx_node_manager_num_warnings(apx_node_manager_t const *self)
{
  if (self != NULL)
  {
    if (self->parser == NULL)
    {
      return 0;
    }
    return apx_parser_num_warnings(self->parser);
  }
  return -1;
}

apx_parser_warning_t const *apx_node_manager_get_warning(apx_node_manager_t const *self, int32_t index)
{
  if ((self != NULL) && (self->parser != NULL))
  {
    return apx_parser_get_warning(self->parser, index);
  }
  return NULL;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static apx_error_t create_node_instance(
  apx_node_manager_t *self, apx_node_t const *node, uint8_t const *definition_data, apx_size_t definition_size)
{
  assert(self != NULL);
  if ((node == NULL) || (definition_data == NULL) || (definition_size == 0u))
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  char const *node_name = apx_node_get_name(node);
  if ((self->mode == APX_CLIENT_MODE) && (node_name != NULL) && (apx_node_manager_find(self, node_name) != NULL))
  {
    return APX_NODE_ALREADY_EXISTS_ERROR;
  }
  apx_error_t result = APX_NO_ERROR;
  apx_node_instance_t *node_instance = apx_node_instance_new(self->mode, node_name);
  if (node_instance == NULL)
  {
    return APX_MEM_ERROR;
  }
  result = apx_node_instance_init_node_data(node_instance, definition_data, definition_size);
  if (result == APX_NO_ERROR && self->mode == APX_CLIENT_MODE)
  {
    MUTEX_LOCK(self->lock);
    bool const enabled = self->definition_compression_enabled;
    int const level = self->definition_compression_level;
    MUTEX_UNLOCK(self->lock);
    if (enabled)
    {
      if (definition_size > APX_MAX_FILE_SIZE)
      {
        result = APX_FILE_TOO_LARGE_ERROR;
      }
      else
      {
        size_t size = apx_compress_bound(definition_size);
        if (size == 0u)
        {
          result = APX_LENGTH_ERROR;
        }
        else
        {
          uint8_t *data = (uint8_t *)malloc(size);
          if (data == NULL)
          {
            result = APX_MEM_ERROR;
          }
          else
          {
            result = apx_compress_level(data, &size, definition_data, definition_size, level);
            if (result == APX_NO_ERROR && size > APX_MAX_FILE_SIZE)
            {
              result = APX_FILE_TOO_LARGE_ERROR;
            }
            if (result == APX_NO_ERROR)
            {
              node_instance->compressed_definition_data = data;
              node_instance->compressed_definition_size = (apx_size_t)size;
            }
            else
            {
              free(data);
            }
          }
        }
      }
    }
  }
  if (result == APX_NO_ERROR)
  {
    result = build_node_instance(self, node_instance, node);
  }
  if (result == APX_NO_ERROR)
  {
    if (self->mode == APX_SERVER_MODE)
    {
      apx_node_instance_set_definition_data_state(node_instance, APX_DATA_STATE_SYNCHRONIZED);
      if (self->parent_connection != NULL)
      {
        apx_node_instance_set_server(node_instance, ((apx_server_connection_t *)self->parent_connection)->parent);
      }
    }
    attach_node(self, node_instance);
  }
  else
  {
    apx_node_instance_delete(node_instance);
  }
  return result;
}

static apx_error_t build_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node)
{
  apx_node_instance_set_version(node_instance, apx_node_get_major_version(node), apx_node_get_minor_version(node));
  apx_size_t expected_provide_port_data_size = 0u;
  apx_size_t expected_require_port_data_size = 0u;
  apx_error_t result = create_ports_on_node_instance(
    self, node_instance, node, &expected_provide_port_data_size, &expected_require_port_data_size);
  if (result == APX_NO_ERROR)
  {
    result = create_init_data_on_node_instance(
      self, node_instance, node, expected_provide_port_data_size, expected_require_port_data_size);
  }
  if (result == APX_NO_ERROR)
  {
    result = apx_node_instance_finalize_node_data(node_instance);
  }
  if (result == APX_NO_ERROR)
  {
    result = apx_node_instance_create_byte_port_map(node_instance);
  }
  if ((result == APX_NO_ERROR) && (self->mode == APX_SERVER_MODE))
  {
    result = apx_node_instance_build_connector_table(node_instance);
  }
  return result;
}

static void attach_node(apx_node_manager_t *self, apx_node_instance_t *node_instance)
{
  assert(self != NULL);
  if (node_instance != NULL)
  {
    apx_server_t *server = apx_node_instance_get_server(node_instance);
    if (server != NULL)
    {
      apx_server_take_global_lock(server);
    }
    MUTEX_LOCK(self->lock);
    adt_hash_set(&self->instance_map, apx_node_instance_get_name(node_instance), (void *)node_instance);
    apx_node_instance_set_parent(node_instance, self);
    self->last_attached = node_instance;
    MUTEX_UNLOCK(self->lock);
    if (server != NULL)
    {
      apx_server_release_global_lock(server);
    }
    if (self->parent_connection != NULL)
    {
      apx_connection_base_node_created_notification(self->parent_connection, node_instance);
    }
  }
}

static apx_error_t create_ports_on_node_instance(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  apx_node_t const *node, apx_size_t *expected_provide_port_data_size, apx_size_t *expected_require_port_data_size)
{
  assert((self != NULL) && (node_instance != NULL) && (node != NULL) && (expected_provide_port_data_size != NULL) &&
    (expected_require_port_data_size != NULL));
  apx_error_t result = APX_NO_ERROR;
  apx_size_t const num_provide_ports = (apx_size_t)apx_node_num_provide_ports(node);
  apx_size_t const num_require_ports = (apx_size_t)apx_node_num_require_ports(node);
  apx_size_t data_offset = 0u;
  result = apx_node_instance_alloc_port_instance_memory(node_instance, num_provide_ports, num_require_ports);
  if (result == APX_NO_ERROR)
  {
    apx_size_t port_id;
    for (port_id = 0u; port_id < num_provide_ports; port_id++)
    {
      apx_port_t *port = apx_node_get_provide_port(node, port_id);
      apx_program_t *pack_program;
      apx_size_t data_size = 0u;
      assert(port != NULL);
      if (apx_port_is_queued(port))
      {
        self->last_error_line = port->line_number;
        result = APX_NOT_IMPLEMENTED_ERROR;
        break;
      }
      pack_program = apx_compiler_compile_port(self->compiler, port, APX_PACK_PROGRAM, &result);
      if (result != APX_NO_ERROR)
      {
        self->last_error_line = port->line_number;
        break;
      }
      result = apx_node_instance_create_provide_port(
        node_instance, port_id, port->name, pack_program, data_offset, &data_size);
      if (result != APX_NO_ERROR)
      {
        self->last_error_line = port->line_number;
        break;
      }
      data_offset += data_size;
    }
    *expected_provide_port_data_size = data_offset;
    data_offset = 0u;
    if (result == APX_NO_ERROR)
    {
      for (port_id = 0u; port_id < num_require_ports; port_id++)
      {
        apx_port_t *port = apx_node_get_require_port(node, port_id);
        apx_program_t *pack_program = NULL;
        apx_program_t *unpack_program = NULL;
        apx_size_t data_size = 0u;
        assert(port != NULL);
        if (apx_port_is_queued(port))
        {
          self->last_error_line = port->line_number;
          result = APX_NOT_IMPLEMENTED_ERROR;
          break;
        }
        pack_program = apx_compiler_compile_port(self->compiler, port, APX_PACK_PROGRAM, &result);
        if (result != APX_NO_ERROR)
        {
          self->last_error_line = port->line_number;
          break;
        }
        unpack_program = apx_compiler_compile_port(self->compiler, port, APX_UNPACK_PROGRAM, &result);
        if (result != APX_NO_ERROR)
        {
          self->last_error_line = port->line_number;
          APX_PROGRAM_DELETE(pack_program);
          break;
        }
        result = apx_node_instance_create_require_port(
          node_instance, port_id, port->name, pack_program, unpack_program, data_offset, &data_size);
        if (result != APX_NO_ERROR)
        {
          self->last_error_line = port->line_number;
          break;
        }
        data_offset += data_size;
      }
      *expected_require_port_data_size = data_offset;
    }
  }
  if (result == APX_NO_ERROR)
  {
    result = create_data_element_list_on_node_instance(self, node_instance, node);
  }
  if (result == APX_NO_ERROR)
  {
    result = create_computation_list_on_node_instance(self, node_instance, node);
  }
  if ((result == APX_NO_ERROR) && (self->mode == APX_SERVER_MODE))
  {
    result = create_port_signatures_on_node_instance(node_instance);
  }
  return result;
}

static apx_error_t create_init_data_on_node_instance(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  apx_node_t const *node, apx_size_t expected_provide_port_data_size, size_t expected_require_port_data_size)
{
  apx_size_t provide_port_data_size = 0u;
  apx_size_t require_port_data_size = 0u;
  uint8_t *provide_port_data = NULL;
  uint8_t *require_port_data = NULL;
  apx_error_t result = apx_node_instance_alloc_init_data_memory(
    node_instance, &provide_port_data, &provide_port_data_size, &require_port_data, &require_port_data_size);
  if (result != APX_NO_ERROR)
  {
    return result;
  }
  if ((provide_port_data_size != expected_provide_port_data_size) ||
    (require_port_data_size != expected_require_port_data_size))
  {
    return APX_LENGTH_ERROR;
  }
  apx_size_t const num_provide_ports = (apx_size_t)apx_node_num_provide_ports(node);
  apx_size_t const num_require_ports = (apx_size_t)apx_node_num_require_ports(node);
  if ((num_provide_ports > 0u) && (provide_port_data == NULL))
  {
    return APX_MEM_ERROR;
  }
  if ((num_require_ports > 0u) && (require_port_data == NULL))
  {
    return APX_MEM_ERROR;
  }
  size_t data_offset = 0u;
  apx_vm_t vm;
  apx_error_t retval = APX_NO_ERROR;
  retval = apx_vm_create(&vm);
  if (retval == APX_NO_ERROR)
  {
    apx_size_t port_id;
    for (port_id = 0u; port_id < num_provide_ports; port_id++)
    {
      apx_port_t *parsed_port = apx_node_get_provide_port(node, port_id);
      apx_port_instance_t *port_instance = apx_node_instance_get_provide_port(node_instance, port_id);
      if ((parsed_port == NULL) || (port_instance == NULL))
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
      uint32_t data_size = apx_port_instance_data_size(port_instance);
      assert(data_size > 0u);
      dtl_dv_t *proper_init_value = apx_port_get_proper_init_value(parsed_port);
      if (proper_init_value != NULL)
      {
        retval =
          create_port_init_data(&vm, port_instance, proper_init_value, provide_port_data + data_offset, data_size);
        if (retval != APX_NO_ERROR)
        {
          if (self != NULL)
          {
            self->last_error_line = parsed_port->line_number;
          }
          break;
        }
      }
      data_offset += data_size;
    }
    data_offset = 0u;
    if (retval == APX_NO_ERROR)
    {
      for (port_id = 0u; port_id < num_require_ports; port_id++)
      {
        apx_port_t *parsed_port = apx_node_get_require_port(node, port_id);
        apx_port_instance_t *port_instance = apx_node_instance_get_require_port(node_instance, port_id);
        if ((parsed_port == NULL) || (port_instance == NULL))
        {
          retval = APX_NULL_PTR_ERROR;
          break;
        }
        uint32_t data_size = apx_port_instance_data_size(port_instance);
        assert(data_size > 0u);
        dtl_dv_t *proper_init_value = apx_port_get_proper_init_value(parsed_port);
        if (proper_init_value != NULL)
        {
          retval =
            create_port_init_data(&vm, port_instance, proper_init_value, require_port_data + data_offset, data_size);
          if (retval != APX_NO_ERROR)
          {
            if (self != NULL)
            {
              self->last_error_line = parsed_port->line_number;
            }
            break;
          }
        }
        data_offset += data_size;
      }
    }
    apx_vm_destroy(&vm);
  }
  return retval;
}

static apx_error_t create_port_init_data(
  apx_vm_t *vm, apx_port_instance_t *port_instance, dtl_dv_t *value, uint8_t *data, size_t data_size)
{
  assert((port_instance != NULL) && (value != NULL) && (data != NULL));
  apx_program_t const *pack_program = apx_port_instance_pack_program(port_instance);
  apx_error_t result = apx_vm_select_program(vm, pack_program);
  if (result != APX_NO_ERROR)
  {
    return result;
  }
  result = apx_vm_set_write_buffer(vm, data, (uint32_t)data_size);
  if (result != APX_NO_ERROR)
  {
    return result;
  }
  return apx_vm_pack_value(vm, value);
}

static apx_error_t create_data_element_list_on_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node)
{
  apx_size_t const num_provide_ports = (apx_size_t)apx_node_num_provide_ports(node);
  apx_size_t const num_require_ports = (apx_size_t)apx_node_num_require_ports(node);
  adt_ary_t data_element_list;
  adt_hash_t data_element_map;
  apx_size_t port_id;
  apx_error_t retval = APX_NO_ERROR;

  adt_ary_create(&data_element_list, apx_data_element_vdelete);
  adt_hash_create(&data_element_map, NULL);
  for (port_id = 0u; port_id < num_provide_ports; port_id++)
  {
    apx_port_t *parsed_port = apx_node_get_provide_port(node, port_id);
    apx_port_instance_t *port_instance = apx_node_instance_get_provide_port(node_instance, port_id);
    if ((parsed_port == NULL) || (port_instance == NULL))
    {
      retval = APX_NULL_PTR_ERROR;
      break;
    }
    retval = update_data_element_list_on_port(&data_element_list, &data_element_map, port_instance, parsed_port);
    if (retval != APX_NO_ERROR)
    {
      if (self != NULL)
      {
        self->last_error_line = parsed_port->line_number;
      }
      break;
    }
  }
  if (retval == APX_NO_ERROR)
  {
    for (port_id = 0u; port_id < num_require_ports; port_id++)
    {
      apx_port_t *parsed_port = apx_node_get_require_port(node, port_id);
      apx_port_instance_t *port_instance = apx_node_instance_get_require_port(node_instance, port_id);
      if ((parsed_port == NULL) || (port_instance == NULL))
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
      retval = update_data_element_list_on_port(&data_element_list, &data_element_map, port_instance, parsed_port);
      if (retval != APX_NO_ERROR)
      {
        if (self != NULL)
        {
          self->last_error_line = parsed_port->line_number;
        }
        break;
      }
    }
  }
  if (retval == APX_NO_ERROR)
  {
    if (adt_ary_length(&data_element_list) > 0)
    {
      retval = apx_node_instance_create_data_element_list(node_instance, &data_element_list);
    }
  }
  adt_ary_destroy(&data_element_list);
  adt_hash_destroy(&data_element_map);
  return retval;
}

static apx_error_t update_data_element_list_on_port(
  adt_ary_t *list, adt_hash_t *map, apx_port_instance_t *port_instance, apx_port_t const *parsed_port)
{
  assert((port_instance != NULL) && (parsed_port != NULL));
  apx_size_t current_length = (apx_size_t)adt_ary_length(list);
  apx_data_element_t *data_element = apx_port_get_effective_data_element(parsed_port);
  if (data_element == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  adt_str_t *signature = apx_data_element_to_string(data_element, false);
  if (signature == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  apx_data_element_t *existing_item = (apx_data_element_t *)adt_hash_value(map, adt_str_cstr(signature));
  if (existing_item == NULL)
  {
    apx_data_element_t *clone = apx_data_element_clone(data_element);
    if (clone == NULL)
    {
      adt_str_delete(signature);
      return APX_MEM_ERROR;
    }
    data_element = clone;
    apx_data_element_set_id(data_element, (apx_element_id_t)current_length);
    adt_hash_set(map, adt_str_cstr(signature), data_element);
    adt_ary_push(list, data_element);
  }
  else
  {
    data_element = existing_item;
  }
  adt_str_delete(signature);
  apx_port_instance_set_effective_element(port_instance, data_element);
  return APX_NO_ERROR;
}

static apx_error_t create_computation_list_on_node_instance(
  apx_node_manager_t *self, apx_node_instance_t *node_instance, apx_node_t const *node)
{
  apx_size_t const num_provide_ports = (apx_size_t)apx_node_num_provide_ports(node);
  apx_size_t const num_require_ports = (apx_size_t)apx_node_num_require_ports(node);
  adt_ary_t computation_lists;
  adt_hash_t computation_map;
  apx_size_t port_id;
  apx_error_t retval = APX_NO_ERROR;

  adt_ary_create(&computation_lists, apx_data_element_vdelete);
  adt_hash_create(&computation_map, NULL);
  for (port_id = 0u; port_id < num_provide_ports; port_id++)
  {
    apx_port_t *parsed_port = apx_node_get_provide_port(node, port_id);
    apx_port_instance_t *port_instance = apx_node_instance_get_provide_port(node_instance, port_id);
    if ((parsed_port == NULL) || (port_instance == NULL))
    {
      retval = APX_NULL_PTR_ERROR;
      break;
    }
    retval = update_computation_list_on_port(&computation_lists, &computation_map, port_instance, parsed_port);
    if (retval != APX_NO_ERROR)
    {
      if (self != NULL)
      {
        self->last_error_line = parsed_port->line_number;
      }
      break;
    }
  }
  if (retval == APX_NO_ERROR)
  {
    for (port_id = 0u; port_id < num_require_ports; port_id++)
    {
      apx_port_t *parsed_port = apx_node_get_require_port(node, port_id);
      apx_port_instance_t *port_instance = apx_node_instance_get_require_port(node_instance, port_id);
      if ((parsed_port == NULL) || (port_instance == NULL))
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
      retval = update_computation_list_on_port(&computation_lists, &computation_map, port_instance, parsed_port);
      if (retval != APX_NO_ERROR)
      {
        if (self != NULL)
        {
          self->last_error_line = parsed_port->line_number;
        }
        break;
      }
    }
  }
  if (retval == APX_NO_ERROR)
  {
    if (adt_ary_length(&computation_lists) > 0)
    {
      retval = apx_node_instance_create_computation_lists(node_instance, &computation_lists);
    }
  }
  adt_ary_destroy(&computation_lists);
  adt_hash_destroy(&computation_map);
  return retval;
}

static apx_error_t update_computation_list_on_port(
  adt_ary_t *list, adt_hash_t *map, apx_port_instance_t *port_instance, apx_port_t const *parsed_port)
{
  assert((port_instance != NULL) && (parsed_port != NULL));
  apx_size_t current_length = (apx_size_t)adt_ary_length(list);
  apx_type_attributes_t *attributes = apx_port_get_referenced_type_attributes(parsed_port);
  int32_t const num_computations = apx_type_attributes_num_computations(attributes);
  if ((attributes != NULL) && (num_computations > 0))
  {
    adt_str_t signature;
    apx_error_t retval = APX_NO_ERROR;
    bool first = true;
    int32_t i;
    adt_str_create(&signature);
    for (i = 0; i < num_computations; i++)
    {
      apx_computation_t const *computation = apx_type_attributes_get_computation(attributes, i);
      assert(computation != NULL);
      if (first)
      {
        first = false;
      }
      else
      {
        adt_str_push(&signature, ',');
      }
      adt_str_t *computation_str = apx_computation_to_string(computation);
      if (computation_str != NULL)
      {
        adt_str_append(&signature, computation_str);
        adt_str_delete(computation_str);
      }
      else
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
    }
    if (retval == APX_NO_ERROR)
    {
      apx_computation_list_t *computation_list = NULL;
      apx_computation_list_t *existing_item = (apx_computation_list_t *)adt_hash_value(map, adt_str_cstr(&signature));
      if (existing_item == NULL)
      {
        computation_list = apx_computation_list_new();
        if (computation_list != NULL)
        {
          for (i = 0; i < num_computations; i++)
          {
            apx_computation_t const *computation = apx_type_attributes_get_computation(attributes, i);
            assert(computation != NULL);
            retval = apx_computation_list_append_clone_of_computation(computation_list, computation);
            if (retval != APX_NO_ERROR)
            {
              break;
            }
          }
          if (retval == APX_NO_ERROR)
          {
            apx_computation_list_set_id(computation_list, current_length);
            adt_hash_set(map, adt_str_cstr(&signature), computation_list);
            adt_ary_push(list, computation_list);
          }
        }
        else
        {
          retval = APX_MEM_ERROR;
        }
      }
      else
      {
        computation_list = existing_item;
      }
      if (retval == APX_NO_ERROR)
      {
        apx_port_instance_set_computation_list(port_instance, computation_list);
      }
    }
    adt_str_destroy(&signature);
    return retval;
  }
  return APX_NO_ERROR;
}

static apx_error_t parse_and_compile_definition(apx_node_manager_t *self, apx_node_instance_t *node_instance,
  uint8_t const *definition_data, size_t definition_size, bool replace_node_data,
  apx_definition_failure_stage_t *out_stage)
{
  apx_definition_failure_stage_t stage = APX_DEFINITION_STAGE_ALLOCATION;
  apx_error_t result = ensure_dynamic_pipeline(self);
  if (result != APX_NO_ERROR)
  {
    if (out_stage != NULL)
    {
      *out_stage = stage;
    }
    return result;
  }
  stage = APX_DEFINITION_STAGE_PARSING;
  apx_istream_reset(self->stream);
  result = apx_parser_parse_bstr(self->parser, definition_data, definition_data + definition_size);
  if (result != APX_NO_ERROR)
  {
    self->last_error_line = apx_parser_get_error_line(self->parser);
  }
  apx_istream_reset(self->stream);
  adt_bytearray_destroy(&self->stream->buf);
  adt_bytearray_create(&self->stream->buf);
  apx_node_t *node = NULL;
  if (result == APX_NO_ERROR)
  {
    node = apx_parser_take_last_node(self->parser);
    assert(node != NULL);
    char const *expected_name = apx_node_instance_get_name(node_instance);
    char const *declared_name = apx_node_get_name(node);
    if ((expected_name == NULL) || (declared_name == NULL) || (strcmp(expected_name, declared_name) != 0))
    {
      stage = APX_DEFINITION_STAGE_PARSING;
      result = APX_INVALID_NAME_ERROR;
    }
    if ((result == APX_NO_ERROR) && replace_node_data)
    {
      stage = APX_DEFINITION_STAGE_ALLOCATION;
      apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
      result = apx_node_data_replace_definition_data(node_data, definition_data, (apx_size_t)definition_size);
    }
    if (result == APX_NO_ERROR)
    {
      stage = APX_DEFINITION_STAGE_COMPILATION;
      result = build_node_instance(self, node_instance, node);
    }
    apx_node_delete(node);
  }
  if (out_stage != NULL)
  {
    *out_stage = stage;
  }
  return result;
}

static apx_error_t finalize_restored_node_instance(apx_node_instance_t *node_instance)
{
  apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(node_instance);
  for (apx_size_t i = 0u; i < num_provide_ports; ++i)
  {
    apx_port_instance_t *port = apx_node_instance_get_provide_port(node_instance, i);
    if ((port != NULL) && (apx_port_instance_queue_length(port) > 0u))
    {
      return APX_NOT_IMPLEMENTED_ERROR;
    }
  }
  apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(node_instance);
  for (apx_size_t i = 0u; i < num_require_ports; ++i)
  {
    apx_port_instance_t *port = apx_node_instance_get_require_port(node_instance, i);
    if ((port != NULL) && (apx_port_instance_queue_length(port) > 0u))
    {
      return APX_NOT_IMPLEMENTED_ERROR;
    }
  }
  apx_error_t rc = apx_node_instance_finalize_node_data(node_instance);
  if (rc == APX_NO_ERROR)
  {
    rc = apx_node_instance_create_byte_port_map(node_instance);
  }
  if ((rc == APX_NO_ERROR) && (node_instance->mode == APX_SERVER_MODE))
  {
    rc = apx_node_instance_build_connector_table(node_instance);
  }
  return rc;
}

static apx_error_t init_node_instance_from_file_info(
  apx_node_manager_t *self, rmf_file_info_t const *file_info, bool *file_open_request)
{
  assert(self != NULL);
  assert(file_info != NULL);
  assert(file_open_request != NULL);
  apx_error_t result = APX_NO_ERROR;
  if (rmf_file_info_digest_type(file_info) == RMF_DIGEST_TYPE_SHA1)
  {
    return APX_UNSUPPORTED_ERROR;
  }
  uint32_t const encoded_size = rmf_file_info_size(file_info);
  uint32_t const logical_size =
    rmf_file_info_is_compressed(file_info) ? rmf_file_info_uncompressed_size(file_info) : encoded_size;
  if (encoded_size == 0u || logical_size == 0u)
  {
    return APX_LENGTH_ERROR;
  }
  if (encoded_size > APX_MAX_FILE_SIZE || logical_size > APX_MAX_FILE_SIZE)
  {
    return APX_FILE_TOO_LARGE_ERROR;
  }
  apx_server_t *server = (self->parent_connection != NULL && self->mode == APX_SERVER_MODE) ?
    ((apx_server_connection_t *)self->parent_connection)->parent :
    NULL;
  uint64_t const reservation =
    4u * (uint64_t)encoded_size + 3u * (uint64_t)logical_size + APX_DEFINITION_CODEC_MEMORY_ALLOWANCE + 1u;
  size_t name_size;
  char *base_name = rmf_file_info_base_name(file_info);
  if (base_name == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  name_size = strlen(base_name);
  if (name_size == 0u)
  {
    result = APX_NAME_MISSING_ERROR;
  }
  else if (name_size > RMF_MAX_FILE_NAME_SIZE)
  {
    result = APX_NAME_TOO_LONG_ERROR;
  }
  else
  {
    bool signature_preverified = false;
    if (server != NULL)
    {
      if (rmf_file_info_is_signed(file_info))
      {
        rmf_signature_type_t const sig_type = rmf_file_info_signature_type(file_info);
        uint8_t const *sig_data = rmf_file_info_signature_data(file_info);
        size_t const sig_len = (sig_type == RMF_SIGNATURE_TYPE_ECDSA_P256) ? RMF_SIGNATURE_SIZE_ECDSA_P256 : 0u;
        if (rmf_file_info_digest_type(file_info) != RMF_DIGEST_TYPE_SHA256)
        {
          free(base_name);
          return APX_SIGNATURE_VERIFICATION_ERROR;
        }
        apx_error_t const verify_rc = apx_server_verify_node_digest_signature(
          server, sig_type, sig_data, sig_len, rmf_file_info_digest_data(file_info));
        if (verify_rc != APX_NO_ERROR)
        {
          free(base_name);
          return verify_rc;
        }
        signature_preverified = true;
      }
      else if (apx_server_get_require_signed_nodes(server))
      {
        free(base_name);
        return APX_SIGNATURE_MISSING_ERROR;
      }
      result = apx_server_reserve_definition_memory(server, reservation);
      if (result != APX_NO_ERROR)
      {
        free(base_name);
        return result;
      }
    }

    // Attempt Level 2 binary cache hit, then Level 1 text cache hit for unsigned or pre-verified signed SHA-256
    // definitions
    if ((server != NULL) && (!rmf_file_info_is_signed(file_info) || signature_preverified) &&
      (rmf_file_info_digest_type(file_info) == RMF_DIGEST_TYPE_SHA256))
    {
      apx_node_cache_t *cache = apx_server_get_node_cache(server);
      uint8_t const *digest = rmf_file_info_digest_data(file_info);

      // Tier 1: Level 2 binary cache (.apxc)
      if (apx_node_cache_is_binary_enabled(cache))
      {
        apx_node_instance_t *bin_node = apx_node_instance_new(self->mode, base_name);
        if (bin_node != NULL)
        {
          bin_node->server = server;
          bin_node->definition_memory_reservation = 0u;
          uint8_t *embedded_text = NULL;
          apx_error_t bin_rc =
            apx_node_cache_lookup_binary(cache, base_name, digest, logical_size, false, bin_node, &embedded_text);
          if (bin_rc == APX_NO_ERROR)
          {
            apx_error_t build_rc = APX_NO_ERROR;
            if (embedded_text != NULL)
            {
              build_rc = apx_node_instance_init_node_data(bin_node, embedded_text, (apx_size_t)logical_size);
              free(embedded_text);
              embedded_text = NULL;
            }
            else
            {
              uint8_t *companion_text = NULL;
              if (apx_node_cache_lookup_text(cache, base_name, digest, logical_size, &companion_text) == APX_NO_ERROR &&
                companion_text != NULL)
              {
                build_rc = apx_node_instance_init_node_data(bin_node, companion_text, (apx_size_t)logical_size);
                free(companion_text);
              }
              else
              {
                build_rc = apx_node_instance_init_empty_node_data(bin_node);
              }
            }
            if (build_rc == APX_NO_ERROR)
            {
              apx_node_data_t *node_data = apx_node_instance_get_node_data(bin_node);
              if (node_data == NULL)
              {
                build_rc = APX_NULL_PTR_ERROR;
              }
              else
              {
                apx_node_data_set_checksum_data(node_data, RMF_DIGEST_TYPE_SHA256, digest);
              }
            }
            if (build_rc == APX_NO_ERROR)
            {
              build_rc = finalize_restored_node_instance(bin_node);
            }
            if (build_rc == APX_NO_ERROR)
            {
              apx_node_instance_set_cache_hit_type(bin_node, APX_CACHE_HIT_BINARY);
              bin_node->definition_memory_reservation = reservation;
              *file_open_request = false;
              attach_node(self, bin_node);
              free(base_name);
              return APX_NO_ERROR;
            }
            apx_node_cache_invalidate_binary(cache, base_name, digest);
            apx_server_log(server, APX_LOG_LEVEL_WARNING, "Invalid binary cache entry for node '%s' (%s); falling back",
              base_name, apx_strerror(build_rc));
          }
          else if (bin_rc != APX_FILE_NOT_FOUND_ERROR)
          {
            apx_server_log(server, APX_LOG_LEVEL_WARNING, "Invalid binary cache entry for node '%s' (%s); falling back",
              base_name, apx_strerror(bin_rc));
          }
          free(embedded_text);
          apx_node_instance_delete(bin_node);
        }
      }

      // Tier 2: Level 1 text cache (.apx)
      if (apx_node_cache_is_text_enabled(cache))
      {
        uint8_t *cached_text = NULL;
        apx_error_t cache_rc = apx_node_cache_lookup_text(cache, base_name, digest, logical_size, &cached_text);
        if (cache_rc == APX_NO_ERROR && cached_text != NULL)
        {
          apx_node_instance_t *cached_node = apx_node_instance_new(self->mode, base_name);
          if (cached_node != NULL)
          {
            cached_node->server = server;
            cached_node->definition_memory_reservation = 0u;
            apx_error_t build_rc = apx_node_instance_init_node_data(cached_node, cached_text, (apx_size_t)logical_size);
            if (build_rc == APX_NO_ERROR)
            {
              apx_node_data_t *node_data = apx_node_instance_get_node_data(cached_node);
              if (node_data == NULL)
              {
                build_rc = APX_NULL_PTR_ERROR;
              }
              else
              {
                apx_node_data_set_checksum_data(node_data, RMF_DIGEST_TYPE_SHA256, digest);
              }
            }
            if (build_rc == APX_NO_ERROR)
            {
              apx_definition_failure_stage_t stage = APX_DEFINITION_STAGE_PARSING;
              build_rc =
                parse_and_compile_definition(self, cached_node, cached_text, (size_t)logical_size, false, &stage);
            }
            free(cached_text);
            cached_text = NULL;
            if (build_rc == APX_NO_ERROR)
            {
              if (apx_node_cache_is_binary_enabled(cache) && !apx_node_cache_is_read_only(cache))
              {
                apx_error_t bin_store_rc =
                  apx_node_cache_store_binary(cache, base_name, digest, logical_size, cached_node);
                if (bin_store_rc != APX_NO_ERROR)
                {
                  apx_server_log(server, APX_LOG_LEVEL_WARNING, "Failed to write binary cache for node '%s': %s",
                    base_name, apx_strerror(bin_store_rc));
                }
              }
              apx_node_instance_set_cache_hit_type(cached_node, APX_CACHE_HIT_TEXT);
              cached_node->definition_memory_reservation = reservation;
              *file_open_request = false;
              attach_node(self, cached_node);
              free(base_name);
              return APX_NO_ERROR;
            }
            // Cached content failed parse/compile: evict and fall back cleanly to wire transfer
            apx_node_cache_invalidate_text(cache, base_name, digest);
            apx_server_log(server, APX_LOG_LEVEL_WARNING,
              "Invalid text cache entry for node '%s' (%s); falling back to transfer", base_name,
              apx_strerror(build_rc));
            apx_node_instance_delete(cached_node);
          }
          else
          {
            free(cached_text);
          }
        }
        else if (cache_rc == APX_CHECKSUM_ERROR || cache_rc == APX_LENGTH_ERROR)
        {
          apx_server_log(server, APX_LOG_LEVEL_WARNING,
            "Invalid text cache entry for node '%s' (%s); falling back to transfer", base_name, apx_strerror(cache_rc));
        }
      }
    }

    apx_node_instance_t *node_instance = apx_node_instance_new(self->mode, base_name);
    if (node_instance == NULL)
    {
      if (server != NULL)
      {
        apx_server_release_definition_memory(server, reservation);
      }
      free(base_name);
      return APX_MEM_ERROR;
    }
    node_instance->server = server;
    node_instance->signature_preverified = signature_preverified;
    node_instance->definition_memory_reservation = (server != NULL) ? reservation : 0u;
    if (result == APX_NO_ERROR)
    {
      apx_size_t definition_size = (apx_size_t)rmf_file_info_size(file_info);
      result = apx_node_instance_init_node_data(node_instance, NULL, definition_size);
    }
    if (result == APX_NO_ERROR)
    {
      apx_node_data_t *node_data = apx_node_instance_get_node_data(node_instance);
      if (node_data == NULL)
      {
        result = APX_NULL_PTR_ERROR;
      }
      else
      {
        apx_node_data_set_checksum_data(
          node_data, rmf_file_info_digest_type(file_info), rmf_file_info_digest_data(file_info));
      }
    }
    if (result == APX_NO_ERROR)
    {
      *file_open_request = true;
    }
    if (result == APX_NO_ERROR)
    {
      attach_node(self, node_instance);
    }
    else
    {
      apx_node_instance_delete(node_instance);
    }
  }
  free(base_name);
  return result;
}

static apx_error_t create_port_signatures_on_node_instance(apx_node_instance_t *node_instance)
{
  apx_size_t const num_provide_ports = apx_node_instance_get_num_provide_ports(node_instance);
  apx_size_t const num_require_ports = apx_node_instance_get_num_require_ports(node_instance);
  apx_size_t port_id;
  apx_error_t retval = APX_NO_ERROR;

  for (port_id = 0u; port_id < num_provide_ports; port_id++)
  {
    apx_port_instance_t *port_instance = apx_node_instance_get_provide_port(node_instance, port_id);
    if (port_instance == NULL)
    {
      retval = APX_NULL_PTR_ERROR;
      break;
    }
    retval = apx_port_instance_create_port_signature(port_instance);
    if (retval != APX_NO_ERROR)
    {
      break;
    }
  }
  if (retval == APX_NO_ERROR)
  {
    for (port_id = 0u; port_id < num_require_ports; port_id++)
    {
      apx_port_instance_t *port_instance = apx_node_instance_get_require_port(node_instance, port_id);
      if (port_instance == NULL)
      {
        retval = APX_NULL_PTR_ERROR;
        break;
      }
      retval = apx_port_instance_create_port_signature(port_instance);
      if (retval != APX_NO_ERROR)
      {
        break;
      }
    }
  }
  return retval;
}

static apx_error_t ensure_dynamic_pipeline(apx_node_manager_t *self)
{
  assert(self != NULL);
  if ((self->parser != NULL) && (self->compiler != NULL) && (self->stream != NULL))
  {
    return APX_NO_ERROR;
  }
  apx_istream_t *stream = (apx_istream_t *)malloc(sizeof(apx_istream_t));
  if (stream == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_istream_create(stream);
  apx_parser_t *parser = apx_parser_new(stream);
  if (parser == NULL)
  {
    apx_istream_destroy(stream);
    free(stream);
    return APX_MEM_ERROR;
  }
  apx_compiler_t *compiler = apx_compiler_new();
  if (compiler == NULL)
  {
    apx_parser_delete(parser);
    apx_istream_destroy(stream);
    free(stream);
    return APX_MEM_ERROR;
  }
  self->stream = stream;
  self->parser = parser;
  self->compiler = compiler;
  return APX_NO_ERROR;
}