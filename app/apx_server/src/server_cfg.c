/*****************************************************************************
 * \file      server_cfg.c
 * \author    Conny Gustafsson
 * \date      2026-08-28
 * \brief     APX Server configuration loader implementation
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "server_cfg.h"
#include "apx/server.h"
#include "dtl_av.h"
#include "dtl_json.h"
#include "dtl_sv.h"
#include "extensions_cfg.h"
#include "fileutil.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////
static const char *const m_apx_server_keys[] = {"security", "security.require-signed-nodes",
  "security.require_signed_nodes", "security.trusted-keys", "security.trusted_keys", "require-signed-nodes",
  "require_signed_nodes", "trusted-keys", "trusted_keys", "cache", "cache.level", "cache.path",
  "cache.max-versions-per-node", "cache.max_versions_per_node", "cache.max-size-mb", "cache.max_size_mb",
  "multiple-provider-policy", "multiple_provider_policy", "max-concurrent-connections", "max_concurrent_connections",
  "handshake-timeout-ms", "handshake_timeout_ms", NULL};

static const char *const m_security_keys[] = {
  "require-signed-nodes", "require_signed_nodes", "trusted-keys", "trusted_keys", NULL};

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static apx_error_t load_json_file(const char *filepath, dtl_dv_t **out_dv);
static apx_error_t load_config_from_file(const char *filepath, dtl_hv_t **config);
static apx_error_t add_trusted_key_from_cstr(apx_server_t *server, const char *key_str);
static apx_error_t configure_security(apx_server_t *server, dtl_hv_t *sec_hv);
static apx_error_t configure_cache(apx_server_t *server, dtl_hv_t *cache_hv);
static bool is_key_in_list(const char *key, const char *const *list);
static const apx_server_extension_entry_t *find_registered_extension_entry(const char *section_name);
static void emit_warning(apx_config_warning_cb cb, void *arg, const char *format, ...);
static void check_hash_keys(dtl_hv_t *hv, const char *section_name, const char *prefix, const char *const *allowed_keys,
  apx_config_warning_cb cb, void *arg);
static void check_apx_server_config(dtl_hv_t *server_hv, apx_config_warning_cb cb, void *arg);
static void default_warning_cb(void *arg, const char *warning);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

apx_error_t apx_server_load_config(const char *path, dtl_hv_t **config)
{
  if (path == NULL || config == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }

  *config = NULL;

  if (cutil_is_dir(path))
  {
      // 1. Try server.json, fallback to apx_server.json
    adt_str_t *filepath = cutil_path_join(path, "server.json");
    if (filepath == NULL)
    {
      return APX_MEM_ERROR;
    }
    FILE *fh = fopen(adt_str_cstr(filepath), "r");
    if (fh == NULL)
    {
      adt_str_delete(filepath);
      filepath = cutil_path_join(path, "apx_server.json");
      if (filepath == NULL)
      {
        return APX_MEM_ERROR;
      }
      fh = fopen(adt_str_cstr(filepath), "r");
      if (fh == NULL)
      {
        adt_str_delete(filepath);
        return APX_FILE_NOT_FOUND_ERROR;
      }
    }
    fclose(fh);
    apx_error_t result = load_config_from_file(adt_str_cstr(filepath), config);
    adt_str_delete(filepath);
    return result;
  }
  else
  {
    return load_config_from_file(path, config);
  }
}

apx_error_t apx_server_configure(struct apx_server_tag *server, dtl_hv_t const *config)
{
  if (server == NULL)
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (config == NULL)
  {
    return APX_NO_ERROR;
  }

  apx_server_t *srv = (apx_server_t *)server;

  dtl_dv_t *server_dv = dtl_hv_get_cstr((dtl_hv_t *)config, "apx-server");
  if (server_dv != NULL && dtl_dv_type(server_dv) == DTL_DV_HASH)
  {
    dtl_hv_t *server_hv = (dtl_hv_t *)server_dv;
    dtl_dv_t *sec_dv = dtl_hv_get_cstr(server_hv, "security");
    if (sec_dv != NULL && dtl_dv_type(sec_dv) == DTL_DV_HASH)
    {
      apx_error_t rc = configure_security(srv, (dtl_hv_t *)sec_dv);
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
    }
    dtl_dv_t *req_dv = dtl_hv_get_cstr(server_hv, "require-signed-nodes");
    if (req_dv == NULL)
    {
      req_dv = dtl_hv_get_cstr(server_hv, "require_signed_nodes");
    }
    if (req_dv != NULL && dtl_dv_type(req_dv) == DTL_DV_SCALAR)
    {
      bool ok = false;
      bool val = dtl_sv_to_bool((dtl_sv_t *)req_dv, &ok);
      if (ok)
      {
        apx_server_set_require_signed_nodes(srv, val);
      }
    }
    dtl_dv_t *policy_dv = dtl_hv_get_cstr(server_hv, "multiple-provider-policy");
    if (policy_dv == NULL)
    {
      policy_dv = dtl_hv_get_cstr(server_hv, "multiple_provider_policy");
    }
    if (policy_dv != NULL)
    {
      apx_multiple_provider_policy_t policy = APX_MULTIPLE_PROVIDER_POLICY_FIRST;
      if (dtl_dv_type(policy_dv) == DTL_DV_SCALAR && dtl_sv_type((dtl_sv_t *)policy_dv) == DTL_SV_STR)
      {
        bool ok = false;
        const char *val = dtl_sv_to_cstr((dtl_sv_t *)policy_dv, &ok);
        if (ok && val != NULL && strcmp(val, "last") == 0)
        {
          policy = APX_MULTIPLE_PROVIDER_POLICY_LAST;
        }
      }
      apx_server_set_multiple_provider_policy(srv, policy);
    }
    dtl_dv_t *max_conn_dv = dtl_hv_get_cstr(server_hv, "max-concurrent-connections");
    if (max_conn_dv == NULL)
    {
      max_conn_dv = dtl_hv_get_cstr(server_hv, "max_concurrent_connections");
    }
    if (max_conn_dv != NULL && dtl_dv_type(max_conn_dv) == DTL_DV_SCALAR)
    {
      dtl_sv_t *sv = (dtl_sv_t *)max_conn_dv;
      dtl_sv_type_id sv_type = dtl_sv_type(sv);
      if (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64)
      {
        bool ok = false;
        int64_t val = dtl_sv_to_i64(sv, &ok);
        if (ok && val > 0 && val <= (int64_t)APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT)
        {
          apx_server_set_max_concurrent_connections(srv, (uint32_t)val);
        }
      }
    }
    dtl_dv_t *handshake_dv = dtl_hv_get_cstr(server_hv, "handshake-timeout-ms");
    if (handshake_dv == NULL)
    {
      handshake_dv = dtl_hv_get_cstr(server_hv, "handshake_timeout_ms");
    }
    if (handshake_dv != NULL && dtl_dv_type(handshake_dv) == DTL_DV_SCALAR)
    {
      dtl_sv_t *sv = (dtl_sv_t *)handshake_dv;
      dtl_sv_type_id sv_type = dtl_sv_type(sv);
      if (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64)
      {
        bool ok = false;
        int64_t val = dtl_sv_to_i64(sv, &ok);
        if (ok && val >= 0 && val <= (int64_t)UINT32_MAX)
        {
          apx_server_set_handshake_timeout_ms(srv, (uint32_t)val);
        }
      }
    }
    dtl_dv_t *cache_dv = dtl_hv_get_cstr(server_hv, "cache");
    if (cache_dv != NULL && dtl_dv_type(cache_dv) == DTL_DV_HASH)
    {
      apx_error_t rc = configure_cache(srv, (dtl_hv_t *)cache_dv);
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
    }
  }

  dtl_dv_t *top_sec_dv = dtl_hv_get_cstr((dtl_hv_t *)config, "security");
  if (top_sec_dv != NULL && dtl_dv_type(top_sec_dv) == DTL_DV_HASH)
  {
    apx_error_t rc = configure_security(srv, (dtl_hv_t *)top_sec_dv);
    if (rc != APX_NO_ERROR)
    {
      return rc;
    }
  }

  return APX_NO_ERROR;
}

void apx_server_check_config_unknown_keys_cb(dtl_hv_t const *config, apx_config_warning_cb cb, void *arg)
{
  if (config == NULL || cb == NULL)
  {
    return;
  }

  dtl_hv_t *top_hv = (dtl_hv_t *)config;
  dtl_hv_iter_init(top_hv);
  const char *top_key = NULL;
  dtl_dv_t *top_val = NULL;

  while ((top_val = dtl_hv_iter_next_cstr(top_hv, &top_key)) != NULL)
  {
    if (top_key == NULL)
    {
      continue;
    }
    if (strcmp(top_key, "apx-server") == 0)
    {
      if (dtl_dv_type(top_val) == DTL_DV_HASH)
      {
        check_hash_keys((dtl_hv_t *)top_val, top_key, "", m_apx_server_keys, cb, arg);
        check_apx_server_config((dtl_hv_t *)top_val, cb, arg);
      }
    }
    else if (strcmp(top_key, "security") == 0)
    {
      if (dtl_dv_type(top_val) == DTL_DV_HASH)
      {
        check_hash_keys((dtl_hv_t *)top_val, top_key, "", m_security_keys, cb, arg);
      }
    }
    else
    {
      const apx_server_extension_entry_t *entry = find_registered_extension_entry(top_key);
      if (entry != NULL)
      {
        if (dtl_dv_type(top_val) == DTL_DV_HASH)
        {
          const char *const *allowed_keys = (entry->config_keys_fn != NULL) ? entry->config_keys_fn() : NULL;
          check_hash_keys((dtl_hv_t *)top_val, top_key, "", allowed_keys, cb, arg);
          if (entry->check_config_fn != NULL)
          {
            entry->check_config_fn((dtl_hv_t *)top_val, cb, arg);
          }
        }
      }
      else
      {
        if (dtl_dv_type(top_val) == DTL_DV_HASH)
        {
          emit_warning(cb, arg, "Warning: Unknown configuration section '%s'", top_key);
        }
        else
        {
          emit_warning(cb, arg, "Warning: Unknown configuration key '%s'", top_key);
        }
      }
    }
  }
}

void apx_server_check_config_unknown_keys(dtl_hv_t const *config)
{
  apx_server_check_config_unknown_keys_cb(config, default_warning_cb, NULL);
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static apx_error_t load_json_file(const char *filepath, dtl_dv_t **out_dv)
{
  *out_dv = NULL;
  FILE *fh = fopen(filepath, "r");
  if (fh == NULL)
  {
    return APX_FILE_NOT_FOUND_ERROR;
  }
  dtl_dv_t *json_data = dtl_json_load(fh);
  fclose(fh);
  if (json_data == NULL)
  {
    return APX_PARSE_ERROR;
  }
  *out_dv = json_data;
  return APX_NO_ERROR;
}

static apx_error_t load_config_from_file(const char *filepath, dtl_hv_t **config)
{
  *config = NULL;
  dtl_dv_t *json_data = NULL;
  apx_error_t result = load_json_file(filepath, &json_data);
  if (result != APX_NO_ERROR)
  {
    return result;
  }
  if (dtl_dv_type(json_data) != DTL_DV_HASH)
  {
    dtl_dec_ref(json_data);
    return APX_VALUE_TYPE_ERROR;
  }
  *config = (dtl_hv_t *)json_data;
  return APX_NO_ERROR;
}

static apx_error_t add_trusted_key_from_cstr(apx_server_t *server, const char *key_str)
{
  if (key_str == NULL || *key_str == '\0')
  {
    return APX_INVALID_ARGUMENT_ERROR;
  }
  if (strncmp(key_str, "-----BEGIN", 10) == 0 || strchr(key_str, '\n') != NULL)
  {
    return apx_server_add_trusted_public_key(server, (const uint8_t *)key_str, strlen(key_str) + 1);
  }
  apx_error_t rc = apx_server_add_trusted_public_key_file(server, key_str);
  if (rc != APX_NO_ERROR && rc != APX_FILE_NOT_FOUND_ERROR)
  {
    return rc;
  }
  if (rc == APX_FILE_NOT_FOUND_ERROR)
  {
    return apx_server_add_trusted_public_key(server, (const uint8_t *)key_str, strlen(key_str) + 1);
  }
  return APX_NO_ERROR;
}

static apx_error_t configure_security(apx_server_t *server, dtl_hv_t *sec_hv)
{
  if (sec_hv == NULL)
  {
    return APX_NO_ERROR;
  }
  dtl_dv_t *req_dv = dtl_hv_get_cstr(sec_hv, "require-signed-nodes");
  if (req_dv == NULL)
  {
    req_dv = dtl_hv_get_cstr(sec_hv, "require_signed_nodes");
  }
  if (req_dv != NULL && dtl_dv_type(req_dv) == DTL_DV_SCALAR)
  {
    bool ok = false;
    bool val = dtl_sv_to_bool((dtl_sv_t *)req_dv, &ok);
    if (ok)
    {
      apx_server_set_require_signed_nodes(server, val);
    }
  }

  dtl_dv_t *keys_dv = dtl_hv_get_cstr(sec_hv, "trusted-keys");
  if (keys_dv == NULL)
  {
    keys_dv = dtl_hv_get_cstr(sec_hv, "trusted_keys");
  }
  if (keys_dv != NULL)
  {
    if (dtl_dv_type(keys_dv) == DTL_DV_ARRAY)
    {
      dtl_av_t *av = (dtl_av_t *)keys_dv;
      int32_t len = dtl_av_length(av);
      for (int32_t i = 0; i < len; ++i)
      {
        dtl_dv_t *item = dtl_av_value(av, i);
        if (item != NULL && dtl_dv_type(item) == DTL_DV_SCALAR)
        {
          bool ok = false;
          const char *cstr = dtl_sv_to_cstr((dtl_sv_t *)item, &ok);
          if (ok && cstr != NULL)
          {
            apx_error_t rc = add_trusted_key_from_cstr(server, cstr);
            if (rc != APX_NO_ERROR)
            {
              return rc;
            }
          }
        }
      }
    }
    else if (dtl_dv_type(keys_dv) == DTL_DV_SCALAR)
    {
      bool ok = false;
      const char *cstr = dtl_sv_to_cstr((dtl_sv_t *)keys_dv, &ok);
      if (ok && cstr != NULL)
      {
        apx_error_t rc = add_trusted_key_from_cstr(server, cstr);
        if (rc != APX_NO_ERROR)
        {
          return rc;
        }
      }
    }
  }
  return APX_NO_ERROR;
}

static bool is_key_in_list(const char *key, const char *const *list)
{
  if (key == NULL || list == NULL)
  {
    return false;
  }
  for (const char *const *entry = list; *entry != NULL; ++entry)
  {
    if (strcmp(key, *entry) == 0)
    {
      return true;
    }
  }
  return false;
}

static const apx_server_extension_entry_t *find_registered_extension_entry(const char *section_name)
{
  const apx_server_extension_entry_t *registry = apx_server_get_registered_extensions();
  if (registry == NULL)
  {
    return NULL;
  }
  for (const apx_server_extension_entry_t *entry = registry; entry->name != NULL; ++entry)
  {
    char expected[128];
    snprintf(expected, sizeof(expected), "%s-extension", entry->name);
    if (strcmp(section_name, expected) == 0)
    {
      return entry;
    }
  }
  return NULL;
}

static void emit_warning(apx_config_warning_cb cb, void *arg, const char *format, ...)
{
  char buf[512];
  va_list args;
  va_start(args, format);
  vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  if (cb != NULL)
  {
    cb(arg, buf);
  }
}

static void check_hash_keys(dtl_hv_t *hv, const char *section_name, const char *prefix, const char *const *allowed_keys,
  apx_config_warning_cb cb, void *arg)
{
  dtl_hv_iter_init(hv);
  const char *key = NULL;
  dtl_dv_t *val = NULL;
  while ((val = dtl_hv_iter_next_cstr(hv, &key)) != NULL)
  {
    if (key == NULL)
    {
      continue;
    }
    char rel_path[256];
    if (prefix != NULL && prefix[0] != '\0')
    {
      snprintf(rel_path, sizeof(rel_path), "%s.%s", prefix, key);
    }
    else
    {
      snprintf(rel_path, sizeof(rel_path), "%s", key);
    }

    if (dtl_dv_type(val) == DTL_DV_HASH)
    {
      if (allowed_keys != NULL && is_key_in_list(rel_path, allowed_keys))
      {
        check_hash_keys((dtl_hv_t *)val, section_name, rel_path, allowed_keys, cb, arg);
      }
      else
      {
        emit_warning(cb, arg, "Warning: Unknown configuration key '%s.%s'", section_name, rel_path);
      }
    }
    else
    {
      if (allowed_keys != NULL)
      {
        if (!is_key_in_list(rel_path, allowed_keys))
        {
          emit_warning(cb, arg, "Warning: Unknown configuration key '%s.%s'", section_name, rel_path);
        }
      }
      else
      {
        if (strcmp(rel_path, "enabled") != 0)
        {
          emit_warning(cb, arg, "Warning: Unknown configuration key '%s.%s'", section_name, rel_path);
        }
      }
    }
  }
}

static void check_apx_server_config(dtl_hv_t *server_hv, apx_config_warning_cb cb, void *arg)
{
  dtl_dv_t *policy_dv = dtl_hv_get_cstr(server_hv, "multiple-provider-policy");
  if (policy_dv == NULL)
  {
    policy_dv = dtl_hv_get_cstr(server_hv, "multiple_provider_policy");
  }
  if (policy_dv != NULL)
  {
    if (dtl_dv_type(policy_dv) == DTL_DV_SCALAR)
    {
      dtl_sv_t *sv = (dtl_sv_t *)policy_dv;
      bool ok = false;
      const char *val = dtl_sv_to_cstr(sv, &ok);
      if (dtl_sv_type(sv) != DTL_SV_STR || !ok || val == NULL ||
        (strcmp(val, "first") != 0 && strcmp(val, "last") != 0))
      {
        emit_warning(cb, arg,
          "Warning: Invalid value '%s' for 'apx-server.multiple-provider-policy' (expected 'first' or 'last'); "
          "defaulting to 'first'",
          (val != NULL) ? val : "");
      }
    }
    else
    {
      emit_warning(cb, arg,
        "Warning: Invalid value '<non-scalar>' for 'apx-server.multiple-provider-policy' (expected 'first' or 'last'); "
        "defaulting to 'first'");
    }
  }
  dtl_dv_t *max_conn_dv = dtl_hv_get_cstr(server_hv, "max-concurrent-connections");
  if (max_conn_dv == NULL)
  {
    max_conn_dv = dtl_hv_get_cstr(server_hv, "max_concurrent_connections");
  }
  if (max_conn_dv != NULL)
  {
    if (dtl_dv_type(max_conn_dv) == DTL_DV_SCALAR)
    {
      dtl_sv_t *sv = (dtl_sv_t *)max_conn_dv;
      dtl_sv_type_id sv_type = dtl_sv_type(sv);
      bool is_int = (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64);
      bool ok = false;
      int64_t val = dtl_sv_to_i64(sv, &ok);
      if (!is_int || !ok || val <= 0 || val > (int64_t)APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT)
      {
        const char *val_str = dtl_sv_to_cstr(sv, &ok);
        emit_warning(cb, arg,
          "Warning: Invalid value '%s' for 'apx-server.max-concurrent-connections' (expected integer between 1 and "
          "%u); "
          "defaulting to %u",
          (val_str != NULL) ? val_str : "", (unsigned int)APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT,
          (unsigned int)APX_SERVER_DEFAULT_MAX_CONCURRENT_CONNECTIONS);
      }
    }
    else
    {
      emit_warning(cb, arg,
        "Warning: Invalid value '<non-scalar>' for 'apx-server.max-concurrent-connections' (expected integer between 1 "
        "and %u); "
        "defaulting to %u",
        (unsigned int)APX_SERVER_MAX_CONCURRENT_CONNECTIONS_LIMIT,
        (unsigned int)APX_SERVER_DEFAULT_MAX_CONCURRENT_CONNECTIONS);
    }
  }

  dtl_dv_t *handshake_dv = dtl_hv_get_cstr(server_hv, "handshake-timeout-ms");
  if (handshake_dv == NULL)
  {
    handshake_dv = dtl_hv_get_cstr(server_hv, "handshake_timeout_ms");
  }
  if (handshake_dv != NULL)
  {
    if (dtl_dv_type(handshake_dv) == DTL_DV_SCALAR)
    {
      dtl_sv_t *sv = (dtl_sv_t *)handshake_dv;
      dtl_sv_type_id sv_type = dtl_sv_type(sv);
      bool is_int = (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64);
      bool ok = false;
      int64_t val = dtl_sv_to_i64(sv, &ok);
      if (!is_int || !ok || val < 0 || val > (int64_t)UINT32_MAX)
      {
        const char *val_str = dtl_sv_to_cstr(sv, &ok);
        emit_warning(cb, arg,
          "Warning: Invalid value '%s' for 'apx-server.handshake-timeout-ms' (expected non-negative integer); "
          "defaulting to %u",
          (val_str != NULL) ? val_str : "", (unsigned int)APX_SERVER_DEFAULT_HANDSHAKE_TIMEOUT_MS);
      }
    }
    else
    {
      emit_warning(cb, arg,
        "Warning: Invalid value '<non-scalar>' for 'apx-server.handshake-timeout-ms' (expected non-negative integer); "
        "defaulting to %u",
        (unsigned int)APX_SERVER_DEFAULT_HANDSHAKE_TIMEOUT_MS);
    }
  }

  dtl_dv_t *cache_dv = dtl_hv_get_cstr(server_hv, "cache");
  if (cache_dv != NULL)
  {
    if (dtl_dv_type(cache_dv) != DTL_DV_HASH)
    {
      emit_warning(cb, arg, "Warning: Invalid value for 'apx-server.cache' (expected JSON object); disabling cache");
    }
    else
    {
      dtl_hv_t *cache_hv = (dtl_hv_t *)cache_dv;
      int64_t parsed_level = 0;
      dtl_dv_t *level_dv = dtl_hv_get_cstr(cache_hv, "level");
      if (level_dv != NULL)
      {
        if (dtl_dv_type(level_dv) == DTL_DV_SCALAR)
        {
          dtl_sv_t *sv = (dtl_sv_t *)level_dv;
          dtl_sv_type_id sv_type = dtl_sv_type(sv);
          bool is_int =
            (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64);
          bool ok = false;
          int64_t val = dtl_sv_to_i64(sv, &ok);
          if (!is_int || !ok || val < 0 || val > (int64_t)APX_CACHE_LEVEL_BINARY)
          {
            const char *val_str = dtl_sv_to_cstr(sv, &ok);
            emit_warning(cb, arg,
              "Warning: Invalid value '%s' for 'apx-server.cache.level' (expected integer between 0 and 2); "
              "defaulting to 0",
              (val_str != NULL) ? val_str : "");
          }
          else
          {
            parsed_level = val;
          }
        }
        else
        {
          emit_warning(cb, arg,
            "Warning: Invalid value '<non-scalar>' for 'apx-server.cache.level' (expected integer between 0 and 2); "
            "defaulting to 0");
        }
      }

      const char *parsed_path = NULL;
      dtl_dv_t *path_dv = dtl_hv_get_cstr(cache_hv, "path");
      if (path_dv != NULL)
      {
        if (dtl_dv_type(path_dv) == DTL_DV_SCALAR && dtl_sv_type((dtl_sv_t *)path_dv) == DTL_SV_STR)
        {
          bool ok = false;
          parsed_path = dtl_sv_to_cstr((dtl_sv_t *)path_dv, &ok);
          if (!ok)
          {
            parsed_path = NULL;
          }
        }
        else
        {
          emit_warning(cb, arg, "Warning: Invalid value for 'apx-server.cache.path' (expected string)");
        }
      }
      if (parsed_level > 0 && (parsed_path == NULL || parsed_path[0] == '\0'))
      {
        emit_warning(cb, arg, "Warning: 'apx-server.cache.path' must be set when cache level is %d; disabling cache",
          (int)parsed_level);
      }

      dtl_dv_t *max_ver_dv = dtl_hv_get_cstr(cache_hv, "max-versions-per-node");
      if (max_ver_dv == NULL)
      {
        max_ver_dv = dtl_hv_get_cstr(cache_hv, "max_versions_per_node");
      }
      if (max_ver_dv != NULL)
      {
        bool valid = false;
        const char *val_str = "<non-scalar>";
        if (dtl_dv_type(max_ver_dv) == DTL_DV_SCALAR)
        {
          dtl_sv_t *sv = (dtl_sv_t *)max_ver_dv;
          dtl_sv_type_id sv_type = dtl_sv_type(sv);
          bool is_int =
            (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64);
          bool ok = false;
          int64_t val = dtl_sv_to_i64(sv, &ok);
          if (is_int && ok && val >= 0 && val <= (int64_t)UINT32_MAX)
          {
            valid = true;
          }
          else
          {
            const char *s = dtl_sv_to_cstr(sv, &ok);
            val_str = (s != NULL) ? s : "";
          }
        }
        if (!valid)
        {
          emit_warning(cb, arg,
            "Warning: Invalid value '%s' for 'apx-server.cache.max-versions-per-node' (expected non-negative integer); "
            "defaulting to %u",
            val_str, (unsigned int)APX_CACHE_DEFAULT_MAX_VERSIONS_PER_NODE);
        }
      }

      dtl_dv_t *max_size_dv = dtl_hv_get_cstr(cache_hv, "max-size-mb");
      if (max_size_dv == NULL)
      {
        max_size_dv = dtl_hv_get_cstr(cache_hv, "max_size_mb");
      }
      if (max_size_dv != NULL)
      {
        bool valid = false;
        const char *val_str = "<non-scalar>";
        if (dtl_dv_type(max_size_dv) == DTL_DV_SCALAR)
        {
          dtl_sv_t *sv = (dtl_sv_t *)max_size_dv;
          dtl_sv_type_id sv_type = dtl_sv_type(sv);
          bool is_int =
            (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64);
          bool ok = false;
          int64_t val = dtl_sv_to_i64(sv, &ok);
          if (is_int && ok && val >= 0 && val <= (int64_t)UINT32_MAX)
          {
            valid = true;
          }
          else
          {
            const char *s = dtl_sv_to_cstr(sv, &ok);
            val_str = (s != NULL) ? s : "";
          }
        }
        if (!valid)
        {
          emit_warning(cb, arg,
            "Warning: Invalid value '%s' for 'apx-server.cache.max-size-mb' (expected non-negative integer); "
            "defaulting to %u",
            val_str, (unsigned int)APX_CACHE_DEFAULT_MAX_SIZE_MB);
        }
      }
    }
  }
}

static apx_error_t configure_cache(apx_server_t *server, dtl_hv_t *cache_hv)
{
  apx_node_cache_config_t cfg;
  apx_node_cache_config_init(&cfg);
  const char *cache_path = NULL;

  dtl_dv_t *level_dv = dtl_hv_get_cstr(cache_hv, "level");
  if (level_dv != NULL && dtl_dv_type(level_dv) == DTL_DV_SCALAR)
  {
    dtl_sv_t *sv = (dtl_sv_t *)level_dv;
    dtl_sv_type_id sv_type = dtl_sv_type(sv);
    if (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64)
    {
      bool ok = false;
      int64_t val = dtl_sv_to_i64(sv, &ok);
      if (ok && val >= 0 && val <= (int64_t)APX_CACHE_LEVEL_BINARY)
      {
        cfg.level = (apx_cache_level_t)val;
      }
    }
  }

  dtl_dv_t *path_dv = dtl_hv_get_cstr(cache_hv, "path");
  if (path_dv != NULL && dtl_dv_type(path_dv) == DTL_DV_SCALAR && dtl_sv_type((dtl_sv_t *)path_dv) == DTL_SV_STR)
  {
    bool ok = false;
    const char *val = dtl_sv_to_cstr((dtl_sv_t *)path_dv, &ok);
    if (ok && val != NULL)
    {
      cache_path = val;
    }
  }

  dtl_dv_t *max_ver_dv = dtl_hv_get_cstr(cache_hv, "max-versions-per-node");
  if (max_ver_dv == NULL)
  {
    max_ver_dv = dtl_hv_get_cstr(cache_hv, "max_versions_per_node");
  }
  if (max_ver_dv != NULL && dtl_dv_type(max_ver_dv) == DTL_DV_SCALAR)
  {
    dtl_sv_t *sv = (dtl_sv_t *)max_ver_dv;
    dtl_sv_type_id sv_type = dtl_sv_type(sv);
    if (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64)
    {
      bool ok = false;
      int64_t val = dtl_sv_to_i64(sv, &ok);
      if (ok && val >= 0 && val <= (int64_t)UINT32_MAX)
      {
        cfg.max_versions_per_node = (uint32_t)val;
      }
    }
  }

  dtl_dv_t *max_size_dv = dtl_hv_get_cstr(cache_hv, "max-size-mb");
  if (max_size_dv == NULL)
  {
    max_size_dv = dtl_hv_get_cstr(cache_hv, "max_size_mb");
  }
  if (max_size_dv != NULL && dtl_dv_type(max_size_dv) == DTL_DV_SCALAR)
  {
    dtl_sv_t *sv = (dtl_sv_t *)max_size_dv;
    dtl_sv_type_id sv_type = dtl_sv_type(sv);
    if (sv_type == DTL_SV_I32 || sv_type == DTL_SV_U32 || sv_type == DTL_SV_I64 || sv_type == DTL_SV_U64)
    {
      bool ok = false;
      int64_t val = dtl_sv_to_i64(sv, &ok);
      if (ok && val >= 0 && val <= (int64_t)UINT32_MAX)
      {
        cfg.max_size_mb = (uint32_t)val;
      }
    }
  }

  char warn_buf[512];
  warn_buf[0] = '\0';
  apx_error_t rc = apx_server_configure_cache(server, &cfg, cache_path, warn_buf, sizeof(warn_buf));
  if (warn_buf[0] != '\0' && cache_path != NULL && cache_path[0] != '\0')
  {
    fprintf(stderr, "Warning: %s\n", warn_buf);
    fflush(stderr);
  }
  return rc;
}

static void default_warning_cb(void *arg, const char *warning)
{
  (void)arg;
  fprintf(stderr, "%s\n", warning);
  fflush(stderr);
}
