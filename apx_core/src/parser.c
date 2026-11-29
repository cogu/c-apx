/*****************************************************************************
 * \file      parser.c
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     APX parser
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/parser.h"
#include "adt_str.h"
#include "apx/cfg.h"
#include "apx/parser_base.h"
#include "apx/util.h"
#include "bstr.h"
#include <assert.h>
#include <malloc.h>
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
static void state_init(apx_parse_state_t *self);
static void state_clear(apx_parse_state_t *self);
static apx_error_t state_make_node(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end);
static apx_error_t state_make_data_type(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end);
static apx_error_t state_make_provide_port(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end);
static apx_error_t state_make_require_port(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end);
static apx_error_t state_parse_data_signature(apx_parse_state_t *self, apx_signature_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t state_parse_type_attributes(apx_parse_state_t *self, apx_attribute_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t state_parse_port_attributes(apx_parse_state_t *self, apx_attribute_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);

static void parser_clear_error(apx_parser_t *self);
static void parser_set_error(apx_parser_t *self, apx_error_t error_code, int32_t error_line);
static void parser_set_error_at(apx_parser_t *self, apx_error_t error_code, int32_t error_line,
  uint8_t const *raw_begin, uint8_t const *raw_end, uint8_t const *error_pos);
static apx_error_t parser_add_warning(apx_parser_t *self, int32_t line_number, const char *message);
static bool is_version_before_1_3(int32_t major_version, int32_t minor_version);
static apx_error_t parser_check_data_element_warnings(apx_parser_t *self, apx_data_element_t const *element);
static void parser_init_handler(apx_parser_t *self, apx_istream_handler_t *handler);
static void parser_reset(apx_parser_t *self);
static apx_error_t parser_on_open(void *arg);
static apx_error_t parser_on_close(void *arg);
static apx_error_t parser_on_new_line(void *arg, const char *line_begin, const char *line_end);
static const char *parser_find_comment_start(const char *begin, const char *end);
static apx_error_t parser_accept_version_line(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t parser_accept_node_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t parser_accept_type_or_port_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t parser_accept_type_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);
static apx_error_t parser_accept_port_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
void apx_parser_create(apx_parser_t *self, apx_istream_t *stream)
{
  if ((self != NULL) && (stream != NULL))
  {
    apx_istream_handler_t handler;
    self->error_line_text = NULL;
    adt_ary_create(&self->warnings, apx_parser_warning_vdelete);
    state_init(&self->state);
    parser_clear_error(self);
    parser_init_handler(self, &handler);
    apx_istream_set_handler(stream, &handler);
    self->stream = stream;
    apx_attribute_parser_create(&self->attribute_parser);
    apx_signature_parser_create(&self->signature_parser);
  }
}

void apx_parser_destroy(apx_parser_t *self)
{
  if (self != NULL)
  {
    free(self->error_line_text);
    self->error_line_text = NULL;
    state_clear(&self->state);
    adt_ary_destroy(&self->warnings);
    apx_attribute_parser_destroy(&self->attribute_parser);
    apx_signature_parser_destroy(&self->signature_parser);
  }
}

apx_parser_t *apx_parser_new(apx_istream_t *stream)
{
  apx_parser_t *self = (apx_parser_t *)malloc(sizeof(apx_parser_t));
  if (self != NULL)
  {
    apx_parser_create(self, stream);
  }
  return self;
}

void apx_parser_delete(apx_parser_t *self)
{
  if (self != NULL)
  {
    apx_parser_destroy(self);
    free(self);
  }
}

apx_node_t *apx_parser_take_last_node(apx_parser_t *self)
{
  if (self != NULL)
  {
    apx_node_t *retval = self->state.node;
    self->state.node = NULL;
    return retval;
  }
  return (apx_node_t *)NULL;
}

apx_error_t apx_parser_get_last_error(apx_parser_t *self)
{
  if (self != NULL)
  {
    return self->last_error;
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

int32_t apx_parser_get_error_line(apx_parser_t *self)
{
  if (self != NULL)
  {
    return self->last_error_line;
  }
  return -1;
}

int32_t apx_parser_get_error_column(apx_parser_t const *self)
{
  if (self != NULL)
  {
    return self->error_column;
  }
  return -1;
}

int32_t apx_parser_get_error_offset(apx_parser_t const *self)
{
  if (self != NULL)
  {
    return self->error_offset;
  }
  return -1;
}

char const *apx_parser_get_error_line_text(apx_parser_t const *self)
{
  if (self != NULL)
  {
    return self->error_line_text;
  }
  return NULL;
}

adt_str_t *apx_parser_format_error(apx_parser_t const *self, char const *file_name)
{
  if ((self == NULL) || (self->last_error == APX_NO_ERROR))
  {
    return NULL;
  }
  char const *source = ((file_name != NULL) && (file_name[0] != '\0')) ? file_name : "<input>";
  char const *desc = apx_strerror(self->last_error);
  adt_str_t *out = adt_str_new();
  if (out == NULL)
  {
    return NULL;
  }
  char header[512];
  if ((self->last_error_line > 0) && (self->error_column > 0))
  {
    snprintf(header, sizeof(header), "%s:%d:%d: error: %s\n", source, (int)self->last_error_line,
      (int)self->error_column, desc);
  }
  else if (self->last_error_line > 0)
  {
    snprintf(header, sizeof(header), "%s:%d: error: %s\n", source, (int)self->last_error_line, desc);
  }
  else
  {
    snprintf(header, sizeof(header), "%s: error: %s\n", source, desc);
  }
  if (adt_str_append_cstr(out, header) != ADT_NO_ERROR)
  {
    adt_str_delete(out);
    return NULL;
  }
  if ((self->error_line_text != NULL) && (self->error_column > 0) && (self->error_offset >= 0))
  {
    size_t const max_snippet_bytes = 256u;
    size_t const line_len = strlen(self->error_line_text);
    size_t const err_off = ((size_t)self->error_offset <= line_len) ? (size_t)self->error_offset : line_len;
    size_t slice_start = 0u;
    size_t slice_end = line_len;
    bool prefix_ellipsis = false;
    bool suffix_ellipsis = false;
    if (line_len > max_snippet_bytes)
    {
      if (err_off <= 200u)
      {
        slice_end = max_snippet_bytes;
        suffix_ellipsis = true;
      }
      else
      {
        slice_start = err_off - 120u;
        while ((slice_start < err_off) && ((((uint8_t)self->error_line_text[slice_start]) & 0xC0u) == 0x80u))
        {
          slice_start++;
        }
        prefix_ellipsis = (slice_start > 0u);
        slice_end = slice_start + max_snippet_bytes;
        if (slice_end < line_len)
        {
          suffix_ellipsis = true;
        }
        else
        {
          slice_end = line_len;
        }
      }
      while ((slice_end > slice_start) && (slice_end < line_len) &&
        ((((uint8_t)self->error_line_text[slice_end]) & 0xC0u) == 0x80u))
      {
        slice_end--;
      }
    }
    if (adt_str_append_cstr(out, "    ") != ADT_NO_ERROR)
    {
      adt_str_delete(out);
      return NULL;
    }
    if (prefix_ellipsis && (adt_str_append_cstr(out, "...") != ADT_NO_ERROR))
    {
      adt_str_delete(out);
      return NULL;
    }
    if ((slice_end > slice_start) &&
      (adt_str_append_bstr(out, (uint8_t const *)self->error_line_text + slice_start,
         (uint8_t const *)self->error_line_text + slice_end) != ADT_NO_ERROR))
    {
      adt_str_delete(out);
      return NULL;
    }
    if (suffix_ellipsis && (adt_str_append_cstr(out, "...") != ADT_NO_ERROR))
    {
      adt_str_delete(out);
      return NULL;
    }
    if (adt_str_append_cstr(out, "\n    ") != ADT_NO_ERROR)
    {
      adt_str_delete(out);
      return NULL;
    }
    if (prefix_ellipsis && (adt_str_append_cstr(out, "   ") != ADT_NO_ERROR))
    {
      adt_str_delete(out);
      return NULL;
    }
    for (size_t i = slice_start; i < err_off; ++i)
    {
      uint8_t const ch = (uint8_t)self->error_line_text[i];
      if ((ch & 0xC0u) == 0x80u)
      {
        continue;
      }
      if (adt_str_push(out, (ch == '\t') ? '\t' : ' ') != ADT_NO_ERROR)
      {
        adt_str_delete(out);
        return NULL;
      }
    }
    if (adt_str_append_cstr(out, "^\n") != ADT_NO_ERROR)
    {
      adt_str_delete(out);
      return NULL;
    }
  }
  return out;
}

apx_parser_warning_t *apx_parser_warning_new(int32_t line_number, const char *message)
{
  apx_parser_warning_t *self = (apx_parser_warning_t *)malloc(sizeof(apx_parser_warning_t));
  if (self != NULL)
  {
    self->line_number = line_number;
    self->message = NULL;
    if (message != NULL)
    {
      self->message = STRDUP(message);
      if (self->message == NULL)
      {
        free(self);
        return NULL;
      }
    }
  }
  return self;
}

void apx_parser_warning_delete(apx_parser_warning_t *self)
{
  if (self != NULL)
  {
    if (self->message != NULL)
    {
      free(self->message);
    }
    free(self);
  }
}

void apx_parser_warning_vdelete(void *arg) { apx_parser_warning_delete((apx_parser_warning_t *)arg); }

int32_t apx_parser_warning_get_line(apx_parser_warning_t const *self)
{
  if (self != NULL)
  {
    return self->line_number;
  }
  return -1;
}

const char *apx_parser_warning_get_message(apx_parser_warning_t const *self)
{
  if (self != NULL)
  {
    return self->message;
  }
  return NULL;
}

int32_t apx_parser_num_warnings(apx_parser_t const *self)
{
  if (self != NULL)
  {
    return adt_ary_length(&self->warnings);
  }
  return -1;
}

apx_parser_warning_t const *apx_parser_get_warning(apx_parser_t const *self, int32_t index)
{
  if ((self != NULL) && (index >= 0) && (index < adt_ary_length(&self->warnings)))
  {
    return (apx_parser_warning_t const *)adt_ary_value(&self->warnings, index);
  }
  return NULL;
}

adt_ary_t const *apx_parser_get_warnings(apx_parser_t const *self)
{
  if (self != NULL)
  {
    return &self->warnings;
  }
  return NULL;
}

apx_error_t apx_parser_parse_cstr(apx_parser_t *self, const char *apx_text)
{
  if ((self != NULL) && (apx_text != NULL))
  {
    size_t text_size = strlen(apx_text);
    return apx_parser_parse_bstr(self, (uint8_t const *)apx_text, (uint8_t const *)apx_text + text_size);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

apx_error_t apx_parser_parse_bstr(apx_parser_t *self, uint8_t const *begin, uint8_t const *end)
{
  if ((self != NULL) && (begin != NULL) && (end != NULL) && (begin <= end))
  {
    size_t text_size = end - begin;
    parser_reset(self);
    apx_istream_reset(self->stream);
    apx_istream_open(self->stream);
    if (text_size > 0u)
    {
      apx_istream_write(self->stream, begin, (uint32_t)text_size);
    }
    apx_istream_close(self->stream);
    return apx_parser_get_last_error(self);
  }
  return APX_INVALID_ARGUMENT_ERROR;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void state_init(apx_parse_state_t *self)
{
  self->accept_next = APX_DEFINITION_SECTION_VERSION;
  self->lineno = 0;
  self->major_version = 0;
  self->minor_version = 0;
  self->node = NULL;
  self->data_element = NULL;
  self->data_type = NULL;
  self->port = NULL;
}

static void state_clear(apx_parse_state_t *self)
{
  self->accept_next = APX_DEFINITION_SECTION_VERSION;
  self->lineno = 0;
  self->major_version = 0;
  self->minor_version = 0;
  if (self->node != NULL)
  {
    apx_node_delete(self->node);
    self->node = NULL;
  }
  self->data_element = NULL;
  self->data_type = NULL;
  self->port = NULL;
}

static apx_error_t state_make_node(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end)
{
  char node_name[APX_MAX_NAME_LEN + 1];
  size_t name_size = (size_t)(name_end - name_begin);
  if (!apx_parser_base_is_valid_name(name_begin, name_end))
  {
    return APX_INVALID_NAME_ERROR;
  }
  if (name_size > APX_MAX_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  memcpy(&node_name[0], name_begin, name_size);
  node_name[name_size] = '\0';
  self->node = apx_node_new(node_name);
  if (self->node == NULL)
  {
    return APX_MEM_ERROR;
  }
  apx_node_set_version(self->node, self->major_version, self->minor_version);
  return APX_NO_ERROR;
}

static apx_error_t state_make_data_type(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end)
{
  char node_name[APX_MAX_NAME_LEN + 1];
  size_t name_size = (size_t)(name_end - name_begin);
  if (!apx_parser_base_is_valid_scoped_name(name_begin, name_end))
  {
    return APX_INVALID_NAME_ERROR;
  }
  if (name_size > APX_MAX_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  memcpy(&node_name[0], name_begin, name_size);
  node_name[name_size] = '\0';
  self->data_type = apx_data_type_new(node_name, (int32_t)self->lineno);
  if (self->data_type == NULL)
  {
    return APX_MEM_ERROR;
  }
  return APX_NO_ERROR;
}

static apx_error_t state_make_provide_port(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end)
{
  char node_name[APX_MAX_NAME_LEN + 1];
  size_t name_size = (size_t)(name_end - name_begin);
  if (!apx_parser_base_is_valid_scoped_name(name_begin, name_end))
  {
    return APX_INVALID_NAME_ERROR;
  }
  if (name_size > APX_MAX_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  memcpy(&node_name[0], name_begin, name_size);
  node_name[name_size] = '\0';
  self->port = apx_port_new(APX_PROVIDE_PORT, node_name, (int32_t)self->lineno);
  if (self->port == NULL)
  {
    return APX_MEM_ERROR;
  }
  return APX_NO_ERROR;
}

static apx_error_t state_make_require_port(apx_parse_state_t *self, uint8_t const *name_begin, uint8_t const *name_end)
{
  char node_name[APX_MAX_NAME_LEN + 1];
  size_t name_size = (size_t)(name_end - name_begin);
  if (!apx_parser_base_is_valid_scoped_name(name_begin, name_end))
  {
    return APX_INVALID_NAME_ERROR;
  }
  if (name_size > APX_MAX_NAME_LEN)
  {
    return APX_NAME_TOO_LONG_ERROR;
  }
  memcpy(&node_name[0], name_begin, name_size);
  node_name[name_size] = '\0';
  self->port = apx_port_new(APX_REQUIRE_PORT, node_name, (int32_t)self->lineno);
  if (self->port == NULL)
  {
    return APX_MEM_ERROR;
  }
  return APX_NO_ERROR;
}

static apx_error_t state_parse_data_signature(apx_parse_state_t *self, apx_signature_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  if ((size_t)(end - begin) > APX_MAX_PSG_LEN)
  {
    if (error_pos != NULL)
    {
      *error_pos = begin;
    }
    return APX_LENGTH_ERROR;
  }
  uint8_t const *result = apx_signature_parser_parse_data_signature(parser, begin, end);
  if (result > begin)
  {
    if (result == end)
    {
      self->data_element = apx_signature_parser_take_data_element(parser);
      assert(self->data_element != NULL);
    }
    else
    {
      if (error_pos != NULL)
      {
        *error_pos = result;
      }
      return APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR;
    }
    return APX_NO_ERROR;
  }
  return apx_signature_parser_get_last_error(parser, error_pos);
}

static apx_error_t state_parse_type_attributes(apx_parse_state_t *self, apx_attribute_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  assert(self->data_type != NULL);
  uint8_t const *result =
    apx_attribute_parser_parse_type_attributes(parser, begin, end, apx_data_type_get_attributes(self->data_type));
  if (result > begin)
  {
    return APX_NO_ERROR;
  }
  return apx_attribute_parser_get_last_error(parser, error_pos);
}

static apx_error_t state_parse_port_attributes(apx_parse_state_t *self, apx_attribute_parser_t *parser,
  uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  assert(self->port != NULL);
  uint8_t const *result =
    apx_attribute_parser_parse_port_attributes(parser, begin, end, apx_port_get_attributes(self->port));
  if (result > begin)
  {
    return APX_NO_ERROR;
  }
  return apx_attribute_parser_get_last_error(parser, error_pos);
}

static void parser_reset(apx_parser_t *self)
{
  parser_clear_error(self);
  state_clear(&self->state);
}

static void parser_clear_error(apx_parser_t *self)
{
  self->last_error = APX_NO_ERROR;
  self->last_error_line = 0;
  self->error_column = 0;
  self->error_offset = -1;
  free(self->error_line_text);
  self->error_line_text = NULL;
  adt_ary_clear(&self->warnings);
}

static void parser_set_error(apx_parser_t *self, apx_error_t error_code, int32_t error_line)
{
  parser_set_error_at(self, error_code, error_line, NULL, NULL, NULL);
}

static void parser_set_error_at(apx_parser_t *self, apx_error_t error_code, int32_t error_line,
  uint8_t const *raw_begin, uint8_t const *raw_end, uint8_t const *error_pos)
{
  self->last_error = error_code;
  self->last_error_line = error_line;
  free(self->error_line_text);
  self->error_line_text = NULL;
  if ((raw_begin != NULL) && (raw_end != NULL) && (raw_begin <= raw_end))
  {
    if ((error_pos == NULL) || (error_pos < raw_begin))
    {
      error_pos = raw_begin;
    }
    else if (error_pos > raw_end)
    {
      error_pos = raw_end;
    }
    self->error_offset = (int32_t)(error_pos - raw_begin);
    int32_t column = 1;
    for (uint8_t const *p = raw_begin; p < error_pos; ++p)
    {
      if ((*p & 0xC0u) != 0x80u)
      {
        column++;
      }
    }
    self->error_column = column;
    size_t const line_len = (size_t)(raw_end - raw_begin);
    char *copy = (char *)malloc(line_len + 1u);
    if (copy != NULL)
    {
      for (size_t i = 0u; i < line_len; ++i)
      {
        if (raw_begin[i] == 0x00u)
        {
          copy[i] = '?';
        }
        else
        {
          copy[i] = (char)raw_begin[i];
        }
      }
      copy[line_len] = '\0';
      self->error_line_text = copy;
    }
  }
  else
  {
    self->error_column = 0;
    self->error_offset = -1;
  }
}

static apx_error_t parser_add_warning(apx_parser_t *self, int32_t line_number, const char *message)
{
  apx_parser_warning_t *warning = apx_parser_warning_new(line_number, message);
  if (warning == NULL)
  {
    return APX_MEM_ERROR;
  }
  if (adt_ary_push(&self->warnings, warning) != ADT_NO_ERROR)
  {
    apx_parser_warning_delete(warning);
    return APX_MEM_ERROR;
  }
  return APX_NO_ERROR;
}

static bool is_version_before_1_3(int32_t major_version, int32_t minor_version)
{
  return (major_version < 1) || ((major_version == 1) && (minor_version < 3));
}

static apx_error_t parser_check_data_element_warnings(apx_parser_t *self, apx_data_element_t const *element)
{
  if ((self == NULL) || (element == NULL))
  {
    return APX_NO_ERROR;
  }
  if (!is_version_before_1_3(self->state.major_version, self->state.minor_version))
  {
    return APX_NO_ERROR;
  }
  apx_type_code_t type_code = apx_data_element_get_type_code(element);
  if (type_code == APX_TYPE_CODE_REF_NAME)
  {
    const char *type_name = apx_data_element_get_type_ref_name(element);
    adt_str_t *msg = adt_str_new_cstr("Named type reference T[\"");
    if (msg == NULL)
    {
      return APX_MEM_ERROR;
    }
    char suffix[128];
    snprintf(suffix, sizeof(suffix), "\"] is not allowed in APX/%d.%d (requires APX/1.3 or later)",
      (int)self->state.major_version, (int)self->state.minor_version);
    if (((type_name != NULL) && (adt_str_append_cstr(msg, type_name) != ADT_NO_ERROR)) ||
      (adt_str_append_cstr(msg, suffix) != ADT_NO_ERROR))
    {
      adt_str_delete(msg);
      return APX_MEM_ERROR;
    }
    apx_error_t rc = parser_add_warning(self, (int32_t)self->state.lineno, adt_str_cstr(msg));
    adt_str_delete(msg);
    return rc;
  }
  if (type_code == APX_TYPE_CODE_RECORD)
  {
    int32_t num_children = apx_data_element_get_num_child_elements(element);
    for (int32_t i = 0; i < num_children; i++)
    {
      apx_error_t rc = parser_check_data_element_warnings(self, apx_data_element_get_child_at(element, i));
      if (rc != APX_NO_ERROR)
      {
        return rc;
      }
    }
  }
  return APX_NO_ERROR;
}

static void parser_init_handler(apx_parser_t *self, apx_istream_handler_t *handler)
{
  if (handler != NULL)
  {
    handler->arg = (void *)self;
    handler->open = parser_on_open;
    handler->close = parser_on_close;
    handler->new_line = parser_on_new_line;
  }
}

static apx_error_t parser_on_open(void *arg)
{
  apx_parser_t *self = (apx_parser_t *)arg;
  if (self == NULL)
  {
    return APX_NULL_PTR_ERROR;
  }
  parser_reset(self);
  return APX_NO_ERROR;
}

static apx_error_t parser_on_close(void *arg)
{
  apx_parser_t *self = (apx_parser_t *)arg;
  if (self != NULL)
  {
    apx_node_t *node = self->state.node;
    if (node != NULL)
    {
      apx_error_t result = apx_node_finalize(node);
      if (result != APX_NO_ERROR)
      {
        parser_set_error(self, result, apx_node_get_last_error_line(node));
      }
      return result;
    }
    else
    {
      return self->last_error;
    }
  }
  return APX_NULL_PTR_ERROR;
}

static apx_error_t parser_on_new_line(void *arg, const char *line_begin, const char *line_end)
{
  apx_parser_t *self = (apx_parser_t *)arg;
  if (self != NULL)
  {
    uint8_t const *raw_begin = (uint8_t const *)line_begin;
    uint8_t const *raw_end = (uint8_t const *)line_end;
    self->state.lineno++;
    uint8_t const *bad_utf8 = apx_parser_base_find_invalid_utf8(raw_begin, raw_end);
    if (bad_utf8 != NULL)
    {
      parser_set_error_at(self, APX_PARSE_ERROR, (int32_t)self->state.lineno, raw_begin, raw_end, bad_utf8);
      return APX_PARSE_ERROR;
    }
    const char *comment_start = parser_find_comment_start(line_begin, line_end);
    const uint8_t *stripped_begin = NULL;
    const uint8_t *stripped_end = NULL;
    bstr_strip(raw_begin, (const uint8_t *)comment_start, &stripped_begin, &stripped_end);
    line_begin = (const char *)stripped_begin;
    line_end = (const char *)stripped_end;
    size_t line_length = (size_t)(line_end - line_begin);
    apx_error_t retval = APX_NO_ERROR;
    if (line_length > 0u)
    {
      uint8_t const *error_pos = stripped_begin;
      switch (self->state.accept_next)
      {
      case APX_DEFINITION_SECTION_VERSION:
        retval = parser_accept_version_line(self, stripped_begin, stripped_end, &error_pos);
        break;
      case APX_DEFINITION_SECTION_NODE:
        retval = parser_accept_node_declaration(self, stripped_begin, stripped_end, &error_pos);
        break;
      case APX_DEFINITION_SECTION_TYPE:
        // As type declaration section is optional we also accept ports declarations
        retval = parser_accept_type_or_port_declaration(self, stripped_begin, stripped_end, &error_pos);
        break;
      case APX_DEFINITION_SECTION_PORT:
        retval = parser_accept_port_declaration(self, stripped_begin, stripped_end, &error_pos);
        break;
      default:
        retval = APX_PARSE_ERROR;
      }
      if (retval != APX_NO_ERROR)
      {
        parser_set_error_at(self, retval, (int32_t)self->state.lineno, raw_begin, raw_end, error_pos);
      }
    }
    else
    {
      // Skip empty or comment lines
    }
    return retval;
  }
  return APX_NULL_PTR_ERROR;
}

static const char *parser_find_comment_start(const char *begin, const char *end)
{
  const char *p = begin;
  while (p < end)
  {
    if (*p == '"')
    {
         // Safeguard: skip string literals so '#' inside quotes is not treated as a comment delimiter
      const uint8_t *quote_end = bstr_match_pair((const uint8_t *)p, (const uint8_t *)end, '"', '"', '\\');
      if ((quote_end != NULL) && (quote_end > (const uint8_t *)p) && (quote_end < (const uint8_t *)end) &&
        (*quote_end == '"'))
      {
        p = (const char *)quote_end + 1;
        continue;
      }
      else
      {
        break;
      }
    }
    else if (*p == '#')
    {
      return p;
    }
    p++;
  }
  return end;
}

static apx_error_t parser_accept_version_line(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  uint8_t const *result = NULL;
  char const *prefix = "APX/";
  if (error_pos != NULL)
  {
    *error_pos = begin;
  }
  result = bstr_match_cstr(begin, end, prefix);
  if ((result > begin) && (result <= end))
  {
    uint8_t const *next = result;
    if (error_pos != NULL)
    {
      *error_pos = next;
    }
    result = apx_parser_base_parse_i32(next, end, &self->state.major_version);
    if ((result > next) && (result < end))
    {
      uint8_t c;
      next = result;
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
      c = *next++;
      if ((c == '.') && (next < end))
      {
        if (error_pos != NULL)
        {
          *error_pos = next;
        }
        result = apx_parser_base_parse_i32(next, end, &self->state.minor_version);
        if (result > next)
        {
          if (result == end)
          {
            self->state.accept_next = APX_DEFINITION_SECTION_NODE;
            return APX_NO_ERROR;
          }
          else
          {
            if (error_pos != NULL)
            {
              *error_pos = result;
            }
            return APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR;
          }
        }
      }
      else if (c == '.')
      {
        if (error_pos != NULL)
        {
          *error_pos = next;
        }
      }
    }
    else if (result == end)
    {
      if (error_pos != NULL)
      {
        *error_pos = end;
      }
    }
  }
  return APX_PARSE_ERROR;
}

static apx_error_t parser_accept_node_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  if (error_pos != NULL)
  {
    *error_pos = begin;
  }
  if (begin < end)
  {
    uint8_t const *next = begin;
    uint8_t c = *next++;
    if ((c == 'N') && (next < end))
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
      uint8_t const *result = apx_parser_base_parse_string_literal(next, end);
      if (result > next)
      {
        apx_error_t rc = state_make_node(&self->state, next + 1, result);
        if (rc != APX_NO_ERROR)
        {
          if (error_pos != NULL)
          {
            uint8_t const *bad_char = apx_parser_base_find_invalid_name_char(next + 1, result);
            *error_pos = (bad_char != NULL) ? bad_char : (next + 1);
          }
          return rc;
        }
        next = result + 1;
        if (next == end)
        {
          self->state.accept_next = APX_DEFINITION_SECTION_TYPE;
          return APX_NO_ERROR;
        }
        else
        {
          if (error_pos != NULL)
          {
            *error_pos = next;
          }
          return APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR;
        }
      }
    }
    else if (c == 'N')
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
    }
  }
  return APX_PARSE_ERROR;
}

static apx_error_t parser_accept_type_or_port_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  if (error_pos != NULL)
  {
    *error_pos = begin;
  }
  if (begin < end)
  {
    uint8_t const *next = begin;
    uint8_t c = *next++;
    if (next < end)
    {
      if (c == 'T')
      {
        return parser_accept_type_declaration(self, begin, end, error_pos);
      }
      else
      {
        apx_error_t retval = parser_accept_port_declaration(self, begin, end, error_pos);
        if (retval == APX_NO_ERROR)
        {
          self->state.accept_next = APX_DEFINITION_SECTION_PORT;
        }
        return retval;
      }
    }
    else if ((c == 'T') || (c == 'P') || (c == 'R'))
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
    }
  }
  return APX_PARSE_ERROR;
}

static apx_error_t parser_accept_type_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  if (error_pos != NULL)
  {
    *error_pos = begin;
  }
  if (begin < end)
  {
    uint8_t const *next = begin;
    uint8_t c = *next++;
    assert(self->state.node != NULL);
    if ((c == 'T') && (next < end))
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
      uint8_t const *result = apx_parser_base_parse_string_literal(next, end);
      if (result > next)
      {
        apx_error_t rc = state_make_data_type(&self->state, next + 1, result);
        if (rc != APX_NO_ERROR)
        {
          if (error_pos != NULL)
          {
            uint8_t const *bad_char = apx_parser_base_find_invalid_scoped_name_char(next + 1, result);
            *error_pos = (bad_char != NULL) ? bad_char : (next + 1);
          }
          return rc;
        }
        assert(self->state.data_type != NULL);
        next = result + 1;
        if (error_pos != NULL)
        {
          *error_pos = next;
        }
        result = bstr_find_byte(next, end, ':');
        if (result < end)
        {
          // Type attributes exists (OK)
          uint8_t const *mark = result;
          rc = state_parse_data_signature(&self->state, &self->signature_parser, next, mark, error_pos);
          if (rc != APX_NO_ERROR)
          {
            apx_data_type_delete(self->state.data_type);
            return rc;
          }
          apx_data_signature_set_element(&self->state.data_type->data_signature, self->state.data_element);
          self->state.data_element = NULL;
          next = mark + 1;
          if (next < end)
          {
            if (error_pos != NULL)
            {
              *error_pos = next;
            }
            rc = apx_data_type_init_attributes(self->state.data_type);
            if (rc != APX_NO_ERROR)
            {
              apx_data_type_delete(self->state.data_type);
              return rc;
            }
            rc = state_parse_type_attributes(&self->state, &self->attribute_parser, next, end, error_pos);
            if (rc != APX_NO_ERROR)
            {
              apx_data_type_delete(self->state.data_type);
              return rc;
            }
          }
          else
          {
            // No characters found after the ':' character
            if (error_pos != NULL)
            {
              *error_pos = mark;
            }
            apx_data_type_delete(self->state.data_type);
            return APX_PARSE_ERROR;
          }
        }
        else
        {
          // No attributes exists (also OK)
          rc = state_parse_data_signature(&self->state, &self->signature_parser, next, end, error_pos);
          if (rc != APX_NO_ERROR)
          {
            apx_data_type_delete(self->state.data_type);
            return rc;
          }
          apx_data_signature_set_element(&self->state.data_type->data_signature, self->state.data_element);
          self->state.data_element = NULL;
        }
        rc = parser_check_data_element_warnings(
          self, apx_data_signature_get_data_element(&self->state.data_type->data_signature));
        if (rc != APX_NO_ERROR)
        {
          apx_data_type_delete(self->state.data_type);
          self->state.data_type = NULL;
          return rc;
        }
        apx_node_append_data_type(self->state.node, self->state.data_type);
        self->state.data_type = NULL;
        return APX_NO_ERROR;
      }
    }
    else if (c == 'T')
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
    }
  }
  return APX_PARSE_ERROR;
}


static apx_error_t parser_accept_port_declaration(
  apx_parser_t *self, uint8_t const *begin, uint8_t const *end, uint8_t const **error_pos)
{
  if (error_pos != NULL)
  {
    *error_pos = begin;
  }
  if (begin < end)
  {
    uint8_t const *next = begin;
    uint8_t c = *next++;
    if (next < end)
    {
      uint8_t const *result;
      apx_port_type_t port_type;
      if (c == 'R')
      {
        port_type = APX_REQUIRE_PORT;
      }
      else if (c == 'P')
      {
        port_type = APX_PROVIDE_PORT;
      }
      else
      {
        return APX_PARSE_ERROR;
      }

      if (error_pos != NULL)
      {
        *error_pos = next;
      }
      result = apx_parser_base_parse_string_literal(next, end);
      if (result > next)
      {
        apx_error_t rc = (port_type == APX_PROVIDE_PORT) ? state_make_provide_port(&self->state, next + 1, result) :
                                                           state_make_require_port(&self->state, next + 1, result);
        if (rc != APX_NO_ERROR)
        {
          if (error_pos != NULL)
          {
            uint8_t const *bad_char = apx_parser_base_find_invalid_scoped_name_char(next + 1, result);
            *error_pos = (bad_char != NULL) ? bad_char : (next + 1);
          }
          return rc;
        }
        next = result + 1;
        if (error_pos != NULL)
        {
          *error_pos = next;
        }
        assert(self->state.port != NULL);
        result = bstr_find_byte(next, end, ':');
        if (result < end)
        {
          // Port attributes exists (OK)
          uint8_t const *mark = result;
          rc = state_parse_data_signature(&self->state, &self->signature_parser, next, mark, error_pos);
          if (rc != APX_NO_ERROR)
          {
            apx_port_delete(self->state.port);
            return rc;
          }
          apx_data_signature_set_element(&self->state.port->data_signature, self->state.data_element);
          self->state.data_element = NULL;
          next = mark + 1;
          if (next < end)
          {
            if (error_pos != NULL)
            {
              *error_pos = next;
            }
            rc = apx_port_init_attributes(self->state.port);
            if (rc != APX_NO_ERROR)
            {
              apx_port_delete(self->state.port);
              return rc;
            }
            rc = state_parse_port_attributes(&self->state, &self->attribute_parser, next, end, error_pos);
            if (rc != APX_NO_ERROR)
            {
              apx_port_delete(self->state.port);
              return rc;
            }
          }
          else
          {
            // No characters found after the ':' character
            if (error_pos != NULL)
            {
              *error_pos = mark;
            }
            apx_port_delete(self->state.port);
            return APX_PARSE_ERROR;
          }
        }
        else
        {
          // No attributes exists (also OK)
          rc = state_parse_data_signature(&self->state, &self->signature_parser, next, end, error_pos);
          if (rc != APX_NO_ERROR)
          {
            apx_port_delete(self->state.port);
            return rc;
          }
          apx_data_signature_set_element(&self->state.port->data_signature, self->state.data_element);
          self->state.data_element = NULL;
        }
        rc = parser_check_data_element_warnings(
          self, apx_data_signature_get_data_element(&self->state.port->data_signature));
        if (rc != APX_NO_ERROR)
        {
          apx_port_delete(self->state.port);
          self->state.port = NULL;
          return rc;
        }
        apx_node_append_port(self->state.node, self->state.port);
        self->state.port = NULL;
        return APX_NO_ERROR;
      }
    }
    else if ((c == 'R') || (c == 'P'))
    {
      if (error_pos != NULL)
      {
        *error_pos = next;
      }
    }
  }
  return APX_PARSE_ERROR;
}
