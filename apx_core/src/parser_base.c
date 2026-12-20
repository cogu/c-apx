/*****************************************************************************
 * \file      parser_base.c
 * \author    Conny Gustafsson
 * \date      2020-12-04
 * \brief     A set of shared functions that can be used by any APX parser
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "apx/parser_base.h"
#include "adt_str.h"
#include "adt_utf8.h"
#include "bstr.h"
#include <stddef.h>

//////////////////////////////////////////////////////////////////////////////
// PRIVATE CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static bool is_name_char(uint8_t c);
static bool is_name_separator(uint8_t c);

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

uint8_t const *apx_parser_base_parse_double(uint8_t const *begin, uint8_t const *end, double *v)
{
  return bstr_parse_double(begin, end, v);
}

uint8_t const *apx_parser_base_parse_i32(uint8_t const *begin, uint8_t const *end, int32_t *v)
{
  long tmp = 0;
  uint8_t const *result = bstr_parse_long(begin, end, &tmp);
  if ((result > begin) && (result <= end))
  {
    *v = (int32_t)tmp;
  }
  return result;
}

uint8_t const *apx_parser_base_parse_u32(uint8_t const *begin, uint8_t const *end, uint32_t *v)
{
  unsigned long tmp = 0;
  uint8_t const *result = bstr_parse_unsigned_long(begin, end, 10, &tmp);
  if ((result > begin) && (result <= end))
  {
    *v = (uint32_t)tmp;
  }
  return result;
}

uint8_t const *apx_parser_base_parse_i64(uint8_t const *begin, uint8_t const *end, int64_t *v)
{
  long long tmp = 0;
  uint8_t const *result = bstr_parse_long_long(begin, end, &tmp);
  if ((result > begin) && (result <= end))
  {
    *v = (int64_t)tmp;
  }
  return result;
}

uint8_t const *apx_parser_base_parse_u64(uint8_t const *begin, uint8_t const *end, uint64_t *v)
{
  unsigned long long tmp = 0;
  uint8_t const *result = bstr_parse_unsigned_long_long(begin, end, 10, &tmp);
  if ((result > begin) && (result <= end))
  {
    *v = (uint64_t)tmp;
  }
  return result;
}

uint8_t const *apx_parser_base_parse_string_literal(uint8_t const *begin, uint8_t const *end)
{
  return bstr_match_pair(begin, end, '"', '"', '\\');
}

uint8_t const *apx_parser_base_parse_utf8_string_literal(uint8_t const *begin, uint8_t const *end, adt_str_t *out)
{
  if ((begin == NULL) || (end == NULL) || (out == NULL) || (begin >= end))
  {
    return NULL;
  }
  bstr_context_t ctx;
  adt_str_t decoded;
  bstr_context_create(&ctx);
  adt_str_create(&decoded);
  uint8_t const *result = bstr_parse_json_string_literal(&ctx, begin, end, &decoded);
  if (result == NULL)
  {
    adt_str_destroy(&decoded);
    return NULL;
  }
  // APX IDL v1.3 forbids unescaped DEL (0x7F) inside StringLiteral
  for (uint8_t const *p = begin + 1; p < (result - 1); p++)
  {
    if (*p == 0x7Fu)
    {
      adt_str_destroy(&decoded);
      return NULL;
    }
  }
  if (adt_str_set(out, &decoded) != ADT_NO_ERROR)
  {
    adt_str_destroy(&decoded);
    return NULL;
  }
  adt_str_destroy(&decoded);
  return result;
}

uint8_t const *apx_parser_base_find_invalid_name_char(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return begin;
  }
  for (uint8_t const *p = begin; p < end; p++)
  {
    if (!is_name_char(*p))
    {
      return p;
    }
  }
  return NULL;
}

bool apx_parser_base_is_valid_name(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return false;
  }
  return apx_parser_base_find_invalid_name_char(begin, end) == NULL;
}

uint8_t const *apx_parser_base_find_invalid_scoped_name_char(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return begin;
  }
  bool expect_segment_char = true;
  for (uint8_t const *p = begin; p < end; p++)
  {
    uint8_t const c = *p;
    if (is_name_char(c))
    {
      expect_segment_char = false;
    }
    else if (is_name_separator(c))
    {
      if (expect_segment_char)
      {
        return p; // Leading or consecutive separator
      }
      expect_segment_char = true;
    }
    else
    {
      return p;
    }
  }
  return expect_segment_char ? (end - 1) : NULL; // Reject trailing separator
}

bool apx_parser_base_is_valid_scoped_name(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin >= end))
  {
    return false;
  }
  return apx_parser_base_find_invalid_scoped_name_char(begin, end) == NULL;
}

uint8_t const *apx_parser_base_find_invalid_utf8(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin > end))
  {
    return begin;
  }
  uint8_t const *const nul = bstr_find_byte(begin, end, 0x00u);
  uint8_t const *const scan_end = (nul != NULL) ? nul : end;
  uint8_t const *const bad_utf8 = adt_utf8_find_invalid(begin, scan_end);
  if (bad_utf8 != NULL)
  {
    return bad_utf8;
  }
  return (scan_end < end) ? scan_end : NULL;
}

bool apx_parser_base_is_valid_utf8(uint8_t const *begin, uint8_t const *end)
{
  if ((begin == NULL) || (end == NULL) || (begin > end))
  {
    return false;
  }
  return apx_parser_base_find_invalid_utf8(begin, end) == NULL;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static bool is_name_char(uint8_t c)
{
  return ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) || (c == '_') ||
    (c == '-');
}

static bool is_name_separator(uint8_t c) { return (c == '/') || (c == '.'); }
