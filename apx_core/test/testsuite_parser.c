/*****************************************************************************
 * \file      testsuite_parser.c
 * \author    Conny Gustafsson
 * \date      2017-02-20
 * \brief     Unit tests for APX parser
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "adt_str.h"
#include "apx/cfg.h"
#include "apx/computation.h"
#include "apx/error.h"
#include "apx/parser.h"
#include "apx/type_attribute.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MEM_LEAK_CHECK
# include "CMemLeak.h"
#endif


//////////////////////////////////////////////////////////////////////////////
// CONSTANTS AND DATA TYPES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTION PROTOTYPES
//////////////////////////////////////////////////////////////////////////////
static void test_parse_empty_node(CuTest *tc);
static void test_parse_node_version(CuTest *tc);
static void test_parse_uint8_type_declaration(CuTest *tc);
static void test_parse_uint8_type_declaration_with_attributes(CuTest *tc);
static void test_parse_record_type_declaration(CuTest *tc);
static void test_parse_record_type_declaration_containing_syntax_error(CuTest *tc);
static void test_parse_uint8_require_port_no_init(CuTest *tc);
static void test_parse_uint8_require_port_with_init(CuTest *tc);
static void test_parse_uint8_array_require_port_no_init(CuTest *tc);
static void test_parse_uint8_array_require_port_with_init(CuTest *tc);
static void test_parse_uint8_require_port_with_range_and_no_init(CuTest *tc);
static void test_parse_uint8_type_reference_require_port_no_init(CuTest *tc);
static void test_parse_uint8_type_reference_require_port_with_value_table(CuTest *tc);
static void test_parse_uint8_type_references_inside_record_reference_require_port(CuTest *tc);
static void test_parse_queued_uint8_provide_port(CuTest *tc);
static void test_parse_queued_uint8_provide_port(CuTest *tc);
static void test_parse_char_provide_port(CuTest *tc);
static void test_parse_char_array_provide_port(CuTest *tc);
static void test_parse_char_array_provide_port_with_empty_initializer(CuTest *tc);
static void test_parse_char8_provide_port(CuTest *tc);
static void test_parse_record_inside_record_type_reference_require_port(CuTest *tc);
static void test_parse_array_of_records(CuTest *tc);
static void test_parse_array_of_records_type_reference_require_port(CuTest *tc);
static void test_apx_parser_provide_port_with_invalid_attribute_string(CuTest *tc);
static void test_apx_parser_provide_port_with_invalid_data_signature(CuTest *tc);
static void test_parse_with_trailing_empty_lines(CuTest *tc);
static void test_parse_with_blank_lines_and_comments(CuTest *tc);
static void test_parse_error_line_number_with_blank_lines(CuTest *tc);
static void test_parse_comment_with_hash_in_quotes(CuTest *tc);
static void test_parse_port_signature_too_long(CuTest *tc);
static void test_parse_type_signature_too_long(CuTest *tc);
static void test_parse_v12_named_type_ref_emits_warning(CuTest *tc);
static void test_parse_v12_indexed_type_ref_no_warnings(CuTest *tc);
static void test_parse_v12_warnings_retained_on_subsequent_error(CuTest *tc);
static void test_parse_scoped_names_and_strict_identifiers(CuTest *tc);
static void test_parse_utf8_string_literals_and_escapes(CuTest *tc);
static void test_parse_invalid_utf8_and_chunked_streaming(CuTest *tc);
static void test_error_column_invalid_type_specifier(CuTest *tc);
static void test_error_column_unmatched_delimiters_in_records(CuTest *tc);
static void test_error_column_exceeding_max_psg_len(CuTest *tc);
static void test_error_column_malformed_attributes_and_stray_chars(CuTest *tc);
static void test_error_column_utf8_and_diagnostic_format(CuTest *tc);
static void test_error_diagnostics_unmatched_delimiters_in_records(CuTest *tc);
static void test_error_diagnostics_invalid_type_specifier_and_indentation(CuTest *tc);
static void test_error_diagnostics_signature_too_long(CuTest *tc);
static void test_error_diagnostics_malformed_attributes_and_stray_chars(CuTest *tc);
static void test_error_diagnostics_utf8_column_and_finalize_error(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

CuSuite *testsuite_apx_parser(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_parse_empty_node);
  SUITE_ADD_TEST(suite, test_parse_node_version);
  SUITE_ADD_TEST(suite, test_parse_uint8_type_declaration);
  SUITE_ADD_TEST(suite, test_parse_uint8_type_declaration_with_attributes);
  SUITE_ADD_TEST(suite, test_parse_record_type_declaration);
  SUITE_ADD_TEST(suite, test_parse_record_type_declaration_containing_syntax_error);
  SUITE_ADD_TEST(suite, test_parse_uint8_require_port_no_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_require_port_with_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_array_require_port_no_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_array_require_port_with_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_require_port_with_range_and_no_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_type_reference_require_port_no_init);
  SUITE_ADD_TEST(suite, test_parse_uint8_type_reference_require_port_with_value_table);
  SUITE_ADD_TEST(suite, test_parse_uint8_type_references_inside_record_reference_require_port);
  SUITE_ADD_TEST(suite, test_parse_queued_uint8_provide_port);
  SUITE_ADD_TEST(suite, test_parse_char_provide_port);
  SUITE_ADD_TEST(suite, test_parse_char_array_provide_port);
  SUITE_ADD_TEST(suite, test_parse_char_array_provide_port_with_empty_initializer);
  SUITE_ADD_TEST(suite, test_parse_char8_provide_port);
  SUITE_ADD_TEST(suite, test_parse_record_inside_record_type_reference_require_port);
  SUITE_ADD_TEST(suite, test_parse_array_of_records);
  SUITE_ADD_TEST(suite, test_parse_array_of_records_type_reference_require_port);
  SUITE_ADD_TEST(suite, test_apx_parser_provide_port_with_invalid_attribute_string);
  SUITE_ADD_TEST(suite, test_apx_parser_provide_port_with_invalid_data_signature);
  SUITE_ADD_TEST(suite, test_parse_with_trailing_empty_lines);
  SUITE_ADD_TEST(suite, test_parse_with_blank_lines_and_comments);
  SUITE_ADD_TEST(suite, test_parse_error_line_number_with_blank_lines);
  SUITE_ADD_TEST(suite, test_parse_comment_with_hash_in_quotes);
  SUITE_ADD_TEST(suite, test_parse_port_signature_too_long);
  SUITE_ADD_TEST(suite, test_parse_type_signature_too_long);
  SUITE_ADD_TEST(suite, test_parse_v12_named_type_ref_emits_warning);
  SUITE_ADD_TEST(suite, test_parse_v12_indexed_type_ref_no_warnings);
  SUITE_ADD_TEST(suite, test_parse_v12_warnings_retained_on_subsequent_error);
  SUITE_ADD_TEST(suite, test_parse_scoped_names_and_strict_identifiers);
  SUITE_ADD_TEST(suite, test_parse_utf8_string_literals_and_escapes);
  SUITE_ADD_TEST(suite, test_parse_invalid_utf8_and_chunked_streaming);
  SUITE_ADD_TEST(suite, test_error_column_invalid_type_specifier);
  SUITE_ADD_TEST(suite, test_error_column_unmatched_delimiters_in_records);
  SUITE_ADD_TEST(suite, test_error_column_exceeding_max_psg_len);
  SUITE_ADD_TEST(suite, test_error_column_malformed_attributes_and_stray_chars);
  SUITE_ADD_TEST(suite, test_error_column_utf8_and_diagnostic_format);
  SUITE_ADD_TEST(suite, test_error_diagnostics_unmatched_delimiters_in_records);
  SUITE_ADD_TEST(suite, test_error_diagnostics_invalid_type_specifier_and_indentation);
  SUITE_ADD_TEST(suite, test_error_diagnostics_signature_too_long);
  SUITE_ADD_TEST(suite, test_error_diagnostics_malformed_attributes_and_stray_chars);
  SUITE_ADD_TEST(suite, test_error_diagnostics_utf8_column_and_finalize_error);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
static void test_parse_empty_node(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"EmptyNode\"\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "EmptyNode", apx_node_get_name(node));
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_node_version(CuTest *tc)
{
  const char *apx_text_1_2 = "APX/1.2\n"
                             "N\"Node12\"\n";
  const char *apx_text_1_3 = "APX/1.3\n"
                             "N\"Node13\"\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text_1_2));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, 1, apx_node_get_major_version(node));
  CuAssertIntEquals(tc, 2, apx_node_get_minor_version(node));
  apx_node_delete(node);

  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text_1_3));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, 1, apx_node_get_major_version(node));
  CuAssertIntEquals(tc, 3, apx_node_get_minor_version(node));
  apx_node_delete(node);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_type_declaration(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"Percentage_T\"C";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  data_type = apx_node_get_last_data_type(node);
  CuAssertPtrNotNull(tc, data_type);
  CuAssertStrEquals(tc, "Percentage_T", apx_data_type_get_name(data_type));
  CuAssertFalse(tc, apx_data_type_has_attributes(data_type));
  data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_type_declaration_with_attributes(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"OnOff_T\"C(0,3):VT(\"OnOff_Off\", \"OnOff_On\", \"OnOff_Error\", \"OnOff_NotAvailable\")";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_element_t *data_element = NULL;
  apx_type_attributes_t *attributes = NULL;
  apx_value_table_t *value_table = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;
  adt_str_t *str;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  data_type = apx_node_get_last_data_type(node);
  CuAssertPtrNotNull(tc, data_type);
  CuAssertStrEquals(tc, "OnOff_T", apx_data_type_get_name(data_type));
  CuAssertTrue(tc, apx_data_type_has_attributes(data_type));
  data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);
  attributes = apx_data_type_get_attributes(data_type);
  CuAssertPtrNotNull(tc, attributes);
  value_table = (apx_value_table_t *)apx_type_attributes_get_computation(attributes, 0);
  CuAssertPtrNotNull(tc, value_table);
  CuAssertIntEquals(tc, 4, apx_value_table_length(value_table));
  str = apx_value_table_get_value(value_table, 0);
  CuAssertStrEquals(tc, "OnOff_Off", adt_str_cstr(str));
  str = apx_value_table_get_value(value_table, 1);
  CuAssertStrEquals(tc, "OnOff_On", adt_str_cstr(str));
  str = apx_value_table_get_value(value_table, 2);
  CuAssertStrEquals(tc, "OnOff_Error", adt_str_cstr(str));
  str = apx_value_table_get_value(value_table, 3);
  CuAssertStrEquals(tc, "OnOff_NotAvailable", adt_str_cstr(str));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_record_type_declaration(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"Notification_T\"{\"ID\"C(0,127)\"Stat\"C(0,3)\"Type\"C(0,7)}\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_element_t *record_data_element = NULL;
  apx_data_element_t *child_data_element = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  data_type = apx_node_get_last_data_type(node);
  CuAssertPtrNotNull(tc, data_type);
  CuAssertStrEquals(tc, "Notification_T", apx_data_type_get_name(data_type));
  CuAssertFalse(tc, apx_data_type_has_attributes(data_type));
  record_data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, record_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(record_data_element));
  CuAssertUIntEquals(tc, 3, apx_data_element_get_num_child_elements(record_data_element));

  child_data_element = apx_data_element_get_child_at(record_data_element, 0);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "ID", apx_data_element_get_name(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 127u, upper_limit);

  child_data_element = apx_data_element_get_child_at(record_data_element, 1);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Stat", apx_data_element_get_name(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);

  child_data_element = apx_data_element_get_child_at(record_data_element, 2);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Type", apx_data_element_get_name(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 7u, upper_limit);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_record_type_declaration_containing_syntax_error(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"Notification_T\"{{\"ID\"C(0,127)\"Stat\"C(0,3)\"Type\"C(0,7)}\n";
  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_require_port_no_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"FuelLevel\"C";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "FuelLevel", apx_port_get_name(port));
  CuAssertFalse(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(data_element));


  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_require_port_with_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"FuelLevel\"C:=255";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_port_attributes_t *attributes = NULL;
  dtl_sv_t *init_value = NULL;
  bool ok = false;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "FuelLevel", apx_port_get_name(port));
  CuAssertTrue(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(data_element));
  attributes = apx_port_get_attributes(port);
  CuAssertPtrNotNull(tc, attributes);
  init_value = (dtl_sv_t *)apx_port_attributes_get_init_value(attributes);
  CuAssertPtrNotNull(tc, init_value);
  CuAssertIntEquals(tc, 255, dtl_sv_to_i32(init_value, &ok));
  CuAssertTrue(tc, ok);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_array_require_port_no_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"FuelLevel\"C[8]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "FuelLevel", apx_port_get_name(port));
  CuAssertFalse(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertFalse(tc, apx_data_element_is_dynamic_array(data_element));
  CuAssertUIntEquals(tc, 8, apx_data_element_get_array_length(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_array_require_port_with_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"U8Port\"C[2]:={255, 255}";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "U8Port", apx_port_get_name(port));
  CuAssertTrue(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertFalse(tc, apx_data_element_is_dynamic_array(data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_array_length(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_require_port_with_range_and_no_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"U8Value\"C(0,3):=3";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "U8Value", apx_port_get_name(port));
  CuAssertTrue(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_has_limits(data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_type_reference_require_port_no_init(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"Percentage_T\"C\n"
                         "R\"FuelLevel\"T[0]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *ref_data_element = NULL;
  apx_data_type_t *data_type = NULL;


  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "FuelLevel", apx_port_get_name(port));
  CuAssertFalse(tc, apx_port_has_attributes(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(data_element));
  data_type = apx_data_element_get_type_ref_ptr(data_element);
  CuAssertPtrNotNull(tc, data_type);
  ref_data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, ref_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(ref_data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(ref_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(ref_data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_type_reference_require_port_with_value_table(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"Type_T\"C(0,3):VT(\"Off\",\"On\",\"Error\",\"NotAvailable\")\n"
                         "R\"UInt8Port\"T[0]:=3\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *ref_data_element = NULL;
  apx_data_type_t *data_type = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "UInt8Port", apx_port_get_name(port));
  ref_data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, ref_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(ref_data_element));
  data_type = apx_data_element_get_type_ref_ptr(ref_data_element);
  CuAssertPtrNotNull(tc, data_type);
  data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_is_array(data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_uint8_type_references_inside_record_reference_require_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"FirstType_T\"C(0,3)\n"
                         "T\"SecondType_T\"C(0,7)\n"
                         "T\"RecordType_T\"{\"First\"T[0]\"Second\"T[1]}\n"
                         "R\"RecordPort\"T[2]:={3,7}\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *record_data_element = NULL;
  apx_data_element_t *child_data_element = NULL;
  apx_data_element_t *ref_child_data_element = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_type_t *child_data_type = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "RecordPort", apx_port_get_name(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(data_element));
  data_type = apx_data_element_get_type_ref_ptr(data_element);
  CuAssertPtrNotNull(tc, data_type);
  record_data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, record_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(record_data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_num_child_elements(record_data_element));

  ref_child_data_element = apx_data_element_get_child_at(record_data_element, 0);
  CuAssertPtrNotNull(tc, ref_child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(ref_child_data_element));
  child_data_type = apx_data_element_get_type_ref_ptr(ref_child_data_element);
  CuAssertStrEquals(tc, "FirstType_T", apx_data_type_get_name(child_data_type));
  child_data_element = apx_data_type_get_data_element(child_data_type);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);

  ref_child_data_element = apx_data_element_get_child_at(record_data_element, 1);
  CuAssertPtrNotNull(tc, ref_child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(ref_child_data_element));
  child_data_type = apx_data_element_get_type_ref_ptr(ref_child_data_element);
  CuAssertStrEquals(tc, "SecondType_T", apx_data_type_get_name(child_data_type));
  child_data_element = apx_data_type_get_data_element(child_data_type);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 7u, upper_limit);


  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_queued_uint8_provide_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"U8Signal\"C:Q[10]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_port_attributes_t *attributes;


  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_is_array(data_element));
  attributes = apx_port_get_attributes(port);
  CuAssertPtrNotNull(tc, attributes);
  CuAssertTrue(tc, apx_port_attributes_is_queued(attributes));
  CuAssertUIntEquals(tc, 10u, apx_port_attributes_get_queue_length(attributes));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_char_provide_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"CharSignal\"a\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_CHAR, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_is_array(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_char_array_provide_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"CharSignal\"a[10]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_CHAR, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertFalse(tc, apx_data_element_is_dynamic_array(data_element));
  CuAssertUIntEquals(tc, 10, apx_data_element_get_array_length(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_char_array_provide_port_with_empty_initializer(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"CharSignal\"a[10]:=\"\"\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_port_attributes_t *attributes = NULL;
  dtl_sv_t *init_value;
  adt_str_t *str;
  bool ok = false;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_CHAR, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertFalse(tc, apx_data_element_is_dynamic_array(data_element));
  CuAssertUIntEquals(tc, 10, apx_data_element_get_array_length(data_element));
  attributes = apx_port_get_attributes(port);
  CuAssertPtrNotNull(tc, attributes);
  init_value = (dtl_sv_t *)apx_port_attributes_get_init_value(attributes);
  CuAssertPtrNotNull(tc, init_value);
  CuAssertIntEquals(tc, DTL_SV_STR, dtl_sv_type(init_value));
  str = dtl_sv_to_str(init_value, &ok);
  CuAssertTrue(tc, ok);
  CuAssertPtrNotNull(tc, str);
  CuAssertIntEquals(tc, 0, adt_str_length(str));
  adt_str_delete(str);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_char8_provide_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"CharSignal\"A\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_CHAR8, apx_data_element_get_type_code(data_element));
  CuAssertFalse(tc, apx_data_element_is_array(data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_record_inside_record_type_reference_require_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"FirstType_T\"{\"Inner1\"C(0,3)\"Inner2\"S}\n"
                         "T\"SecondType_T\"{\"Inner3\"S\"Inner4\"L}\n"
                         "T\"RecordOfRecordType_T\"{\"First\"T[0]\"Second\"T[1]}\n"
                         "R\"RecordPort\"T[2]:={ {3, 0xFFFF}, {0xFFFF, 0xFFFFFFFF} }\n";

  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *record_data_element = NULL;
  apx_data_element_t *child_data_element = NULL;
  apx_data_element_t *ref_child_data_element = NULL;
  apx_data_element_t *grand_child_data_element = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_type_t *child_data_type = NULL;
  uint32_t lower_limit = 0u;
  uint32_t upper_limit = 0u;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "RecordPort", apx_port_get_name(port));
  data_element = apx_port_get_data_element(port);
  CuAssertPtrNotNull(tc, data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(data_element));
  data_type = apx_data_element_get_type_ref_ptr(data_element);
  CuAssertPtrNotNull(tc, data_type);
  record_data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, record_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(record_data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_num_child_elements(record_data_element));

  ref_child_data_element = apx_data_element_get_child_at(record_data_element, 0);
  CuAssertPtrNotNull(tc, ref_child_data_element);
  CuAssertStrEquals(tc, "First", apx_data_element_get_name(ref_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(ref_child_data_element));
  child_data_type = apx_data_element_get_type_ref_ptr(ref_child_data_element);
  CuAssertStrEquals(tc, "FirstType_T", apx_data_type_get_name(child_data_type));
  child_data_element = apx_data_type_get_data_element(child_data_type);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_num_child_elements(child_data_element));
  grand_child_data_element = apx_data_element_get_child_at(child_data_element, 0);
  CuAssertPtrNotNull(tc, grand_child_data_element);
  CuAssertStrEquals(tc, "Inner1", apx_data_element_get_name(grand_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(grand_child_data_element));
  CuAssertTrue(tc, apx_data_element_get_limits_uint32(grand_child_data_element, &lower_limit, &upper_limit));
  CuAssertUIntEquals(tc, 0u, lower_limit);
  CuAssertUIntEquals(tc, 3u, upper_limit);
  grand_child_data_element = apx_data_element_get_child_at(child_data_element, 1);
  CuAssertPtrNotNull(tc, grand_child_data_element);
  CuAssertStrEquals(tc, "Inner2", apx_data_element_get_name(grand_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT16, apx_data_element_get_type_code(grand_child_data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(grand_child_data_element));

  ref_child_data_element = apx_data_element_get_child_at(record_data_element, 1);
  CuAssertPtrNotNull(tc, ref_child_data_element);
  CuAssertStrEquals(tc, "Second", apx_data_element_get_name(ref_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(ref_child_data_element));
  child_data_type = apx_data_element_get_type_ref_ptr(ref_child_data_element);
  CuAssertStrEquals(tc, "SecondType_T", apx_data_type_get_name(child_data_type));
  child_data_element = apx_data_type_get_data_element(child_data_type);
  CuAssertPtrNotNull(tc, child_data_element);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(child_data_element));
  CuAssertFalse(tc, apx_data_element_is_array(child_data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_num_child_elements(child_data_element));
  grand_child_data_element = apx_data_element_get_child_at(child_data_element, 0);
  CuAssertPtrNotNull(tc, grand_child_data_element);
  CuAssertStrEquals(tc, "Inner3", apx_data_element_get_name(grand_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT16, apx_data_element_get_type_code(grand_child_data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(grand_child_data_element));
  grand_child_data_element = apx_data_element_get_child_at(child_data_element, 1);
  CuAssertPtrNotNull(tc, grand_child_data_element);
  CuAssertStrEquals(tc, "Inner4", apx_data_element_get_name(grand_child_data_element));
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT32, apx_data_element_get_type_code(grand_child_data_element));
  CuAssertFalse(tc, apx_data_element_has_limits(grand_child_data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_array_of_records(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"RecordPort\"{\"Id\"S\"Value\"C}[2]:={ {0xFFFF,0}, {0xFFFF,0} }\n";

  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *child_data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_RECORD, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_array_length(data_element));

  child_data_element = apx_data_element_get_child_at(data_element, 0);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT16, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Id", apx_data_element_get_name(child_data_element));

  child_data_element = apx_data_element_get_child_at(data_element, 1);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Value", apx_data_element_get_name(child_data_element));


  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_array_of_records_type_reference_require_port(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "T\"RecordType_T\"{\"Id\"S\"Value\"C}\n"
                         "R\"RecordPort\"T[0][2]:={ {0xFFFF, 0}, {0xFFFF, 0} }\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_data_type_t *data_type = NULL;
  apx_data_element_t *data_element = NULL;
  apx_data_element_t *record_data_element = NULL;
  apx_data_element_t *child_data_element = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  data_element = apx_port_get_data_element(port);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_REF_PTR, apx_data_element_get_type_code(data_element));
  CuAssertTrue(tc, apx_data_element_is_array(data_element));
  CuAssertUIntEquals(tc, 2, apx_data_element_get_array_length(data_element));
  data_type = apx_data_element_get_type_ref_ptr(data_element);
  CuAssertPtrNotNull(tc, data_type);
  CuAssertStrEquals(tc, "RecordType_T", apx_data_type_get_name(data_type));
  record_data_element = apx_data_type_get_data_element(data_type);
  CuAssertPtrNotNull(tc, record_data_element);
  CuAssertUIntEquals(tc, 2, apx_data_element_get_num_child_elements(record_data_element));

  child_data_element = apx_data_element_get_child_at(record_data_element, 0);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT16, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Id", apx_data_element_get_name(child_data_element));

  child_data_element = apx_data_element_get_child_at(record_data_element, 1);
  CuAssertUIntEquals(tc, APX_TYPE_CODE_UINT8, apx_data_element_get_type_code(child_data_element));
  CuAssertStrEquals(tc, "Value", apx_data_element_get_name(child_data_element));

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_parser_provide_port_with_invalid_attribute_string(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  const char *apx_text = "APX/1.2\n"
                         "N\"test\"\n"
                         "P\"VehicleSpeed\"S:abcd\n";

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_parser_provide_port_with_invalid_data_signature(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  const char *apx_text = "APX/1.2\n"
                         "N\"test\"\n"
                         "P\"Signal1\"{\"User\"L:=0\n" // missing terminating '}' character
                         "R\"Signal2\"S:=0";

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_with_trailing_empty_lines(CuTest *tc)
{
  const char *apx_text = "APX/1.3\nN\"TestNode\"\nR\"Port\"C\n\n\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "TestNode", apx_node_get_name(node));
  CuAssertIntEquals(tc, 1, apx_node_num_require_ports(node));
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_with_blank_lines_and_comments(CuTest *tc)
{
  const char *apx_text = "\n"
                         "# License header\n"
                         "# Author: Test\n"
                         "\n"
                         "APX/1.3\n"
                         "\n"
                         "N\"TestNode\"\n"
                         "\n"
                         "# Type definition section\n"
                         "T\"VehicleSpeed_T\"S\n"
                         "\n"
                         "# Port definition section\n"
                         "R\"VehicleSpeed\"T[\"VehicleSpeed_T\"]:=0\n"
                         "P\"EngineSpeed\"S:=0 # Trailing comment on port\n"
                         "   \n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;
  apx_data_type_t *data_type;
  apx_port_t *require_port;
  apx_port_t *provide_port;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "TestNode", apx_node_get_name(node));
  CuAssertIntEquals(tc, 1, apx_node_num_data_types(node));
  CuAssertIntEquals(tc, 1, apx_node_num_require_ports(node));
  CuAssertIntEquals(tc, 1, apx_node_num_provide_ports(node));

  data_type = apx_node_get_last_data_type(node);
  CuAssertPtrNotNull(tc, data_type);
  CuAssertIntEquals(tc, 10, apx_data_type_get_line_number(data_type));

  require_port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, require_port);
  CuAssertIntEquals(tc, 13, require_port->line_number);

  provide_port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, provide_port);
  CuAssertIntEquals(tc, 14, provide_port->line_number);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_error_line_number_with_blank_lines(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "\n"
                         "# comment\n"
                         "\n"
                         "N\"TestNode\"\n"
                         "\n"
                         "INVALID_SYNTAX\n";
  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_line(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_comment_with_hash_in_quotes(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"NodeWithHashInString\"\n"
                         "T\"Unit_T\"S:RS(0, 100, 0, 1, 1, \"#deg\") # Trailing comment after hash in RS unit\n"
                         "P\"Message\"A[16]:=\"Value#1\" # Trailing comment after hash in string\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;
  apx_port_t *port;
  apx_port_attributes_t *attributes;
  dtl_sv_t *init_value;
  bool ok = false;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "NodeWithHashInString", apx_node_get_name(node));
  CuAssertIntEquals(tc, 1, apx_node_num_provide_ports(node));

  port = apx_node_get_last_provide_port(node);
  CuAssertPtrNotNull(tc, port);
  CuAssertStrEquals(tc, "Message", apx_port_get_name(port));
  CuAssertIntEquals(tc, 4, port->line_number);
  attributes = apx_port_get_attributes(port);
  CuAssertPtrNotNull(tc, attributes);
  init_value = (dtl_sv_t *)apx_port_attributes_get_init_value(attributes);
  CuAssertPtrNotNull(tc, init_value);
  CuAssertStrEquals(tc, "Value#1", dtl_sv_to_cstr(init_value, &ok));
  CuAssertTrue(tc, ok);

  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_port_signature_too_long(CuTest *tc)
{
  adt_str_t *str = adt_str_new();
  adt_str_append_cstr(str, "APX/1.3\nN\"TestNode\"\nP\"TestPort\"{");
  int i = 0;
  while (adt_str_length(str) < (APX_MAX_PSG_LEN + 50))
  {
    char field[32];
    snprintf(field, sizeof(field), "\"f%d\"C", i++);
    adt_str_append_cstr(str, field);
  }
  adt_str_append_cstr(str, "}\n");

  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_LENGTH_ERROR, apx_parser_parse_cstr(&parser, adt_str_cstr(str)));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
  adt_str_delete(str);
}

static void test_parse_type_signature_too_long(CuTest *tc)
{
  adt_str_t *str = adt_str_new();
  adt_str_append_cstr(str, "APX/1.3\nN\"TestNode\"\nT\"TestType\"{");
  int i = 0;
  while (adt_str_length(str) < (APX_MAX_PSG_LEN + 50))
  {
    char field[32];
    snprintf(field, sizeof(field), "\"f%d\"C", i++);
    adt_str_append_cstr(str, field);
  }
  adt_str_append_cstr(str, "}\n");

  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_LENGTH_ERROR, apx_parser_parse_cstr(&parser, adt_str_cstr(str)));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
  adt_str_delete(str);
}

static void test_parse_v12_named_type_ref_emits_warning(CuTest *tc)
{
  const char *apx_text_1_2 = "APX/1.2\n"
                             "N\"TestNode\"\n"
                             "T\"Speed_T\"S\n"
                             "T\"Alias_T\"T[\"Speed_T\"]\n"
                             "P\"Speed\"T[\"Speed_T\"]\n"
                             "R\"Status\"{\"a\"C\"b\"T[\"Speed_T\"]}\n";
  const char *apx_text_1_3 = "APX/1.3\n"
                             "N\"TestNode\"\n"
                             "T\"Speed_T\"S\n"
                             "P\"Speed\"T[\"Speed_T\"]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text_1_2));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, 3, apx_parser_num_warnings(&parser));

  apx_parser_warning_t const *w0 = apx_parser_get_warning(&parser, 0);
  apx_parser_warning_t const *w1 = apx_parser_get_warning(&parser, 1);
  apx_parser_warning_t const *w2 = apx_parser_get_warning(&parser, 2);
  CuAssertPtrNotNull(tc, w0);
  CuAssertPtrNotNull(tc, w1);
  CuAssertPtrNotNull(tc, w2);
  CuAssertIntEquals(tc, 4, apx_parser_warning_get_line(w0));
  CuAssertIntEquals(tc, 5, apx_parser_warning_get_line(w1));
  CuAssertIntEquals(tc, 6, apx_parser_warning_get_line(w2));
  CuAssertPtrNotNull(tc, strstr(apx_parser_warning_get_message(w0), "T[\"Speed_T\"]"));
  CuAssertPtrNotNull(tc, strstr(apx_parser_warning_get_message(w1), "APX/1.2"));
  CuAssertPtrNotNull(tc, strstr(apx_parser_warning_get_message(w2), "T[\"Speed_T\"]"));
  CuAssertTrue(tc, apx_parser_get_warning(&parser, 3) == NULL);
  CuAssertTrue(tc, apx_parser_get_warning(&parser, -1) == NULL);
  apx_node_delete(node);

  // Reusing the parser for APX/1.3 should clear prior warnings and emit none
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text_1_3));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, 0, apx_parser_num_warnings(&parser));
  apx_node_delete(node);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_v12_indexed_type_ref_no_warnings(CuTest *tc)
{
  const char *apx_text = "APX/1.2\n"
                         "N\"TestNode\"\n"
                         "T\"Speed_T\"S\n"
                         "P\"Speed\"T[0]:=0\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertIntEquals(tc, 0, apx_parser_num_warnings(&parser));
  apx_node_delete(node);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_v12_warnings_retained_on_subsequent_error(CuTest *tc)
{
  const char *apx_text = "APX/1.2\n"
                         "N\"TestNode\"\n"
                         "T\"Speed_T\"S\n"
                         "P\"Speed\"T[\"Speed_T\"]\n"
                         "P\"BadSyntax\"$$$\n";
  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 5, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 1, apx_parser_num_warnings(&parser));
  apx_parser_warning_t const *w0 = apx_parser_get_warning(&parser, 0);
  CuAssertPtrNotNull(tc, w0);
  CuAssertIntEquals(tc, 4, apx_parser_warning_get_line(w0));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_scoped_names_and_strict_identifiers(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Valid strict Node Name + ScopedName for types, type references, and ports
  const char *valid_apx = "APX/1.3\n"
                          "N\"Audio_Node-1\"\n"
                          "T\"audio/Volume_T\"S\n"
                          "T\"audio.Balance_T\"c\n"
                          "P\"audio/volume\"T[\"audio/Volume_T\"]:=0xFFFF\n"
                          "R\"audio.balance\"T[\"audio.Balance_T\"]:=0\n"
                          "P\"vehicle/hvac.temp\"{\"Room_1\"S\"Zone-2\"C}:={20,1}\n";
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, valid_apx));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  CuAssertStrEquals(tc, "Audio_Node-1", apx_node_get_name(node));
  CuAssertIntEquals(tc, 2, apx_node_num_provide_ports(node));
  CuAssertIntEquals(tc, 1, apx_node_num_require_ports(node));
  CuAssertStrEquals(tc, "audio/volume", apx_port_get_name(apx_node_get_provide_port(node, 0)));
  CuAssertStrEquals(tc, "vehicle/hvac.temp", apx_port_get_name(apx_node_get_provide_port(node, 1)));
  CuAssertStrEquals(tc, "audio.balance", apx_port_get_name(apx_node_get_require_port(node, 0)));
  apx_node_delete(node);

  // Invalid names rejected with APX_INVALID_NAME_ERROR
  const char *invalid_cases[] = {
    "APX/1.3\nN\"\"\n",                                          // empty node name
    "APX/1.3\nN\"MyNode.\"\n",                                   // dot in node name
    "APX/1.3\nN\"ns/MyNode\"\n",                                 // slash in node name
    "APX/1.3\nN\"Malm\xC3\xB6\"\n",                              // UTF-8 in node name
    "APX/1.3\nN\"My Node\"\n",                                   // space in node name
    "APX/1.3\nN\"Ok\"\nT\"\"C\n",                                // empty type name
    "APX/1.3\nN\"Ok\"\nT\"/leading\"C\n",                        // leading slash
    "APX/1.3\nN\"Ok\"\nT\"trailing/\"C\n",                       // trailing slash
    "APX/1.3\nN\"Ok\"\nT\"a//b\"C\n",                            // double slash
    "APX/1.3\nN\"Ok\"\nT\"a..b\"C\n",                            // double dot
    "APX/1.3\nN\"Ok\"\nT\"a/.b\"C\n",                            // consecutive mixed separators
    "APX/1.3\nN\"Ok\"\nT\"Type\xC3\xB6\"C\n",                    // UTF-8 in type name
    "APX/1.3\nN\"Ok\"\nP\"\"C\n",                                // empty port name
    "APX/1.3\nN\"Ok\"\nP\".leading\"C\n",                        // leading dot
    "APX/1.3\nN\"Ok\"\nP\"trailing.\"C\n",                       // trailing dot
    "APX/1.3\nN\"Ok\"\nP\"Port\xC3\xA5\"C\n",                    // UTF-8 in port name
    "APX/1.3\nN\"Ok\"\nR\"a/b\"T[\"Bad\xC3\xB6\"]\n",            // UTF-8 in type ref
    "APX/1.3\nN\"Ok\"\nP\"Rec\"{\"field/sub\"C}\n",              // slash in record field
    "APX/1.3\nN\"Ok\"\nP\"Rec\"{\"f\xC3\xB6\"C}\n",              // UTF-8 in record field
    "APX/1.3\nN\"Ok\"\nT\"E_T\"C(0,1):VT(\"Off\",\"\xC3\x96\")\n" // UTF-8 in VT label
  };
  for (size_t i = 0u; i < (sizeof(invalid_cases) / sizeof(invalid_cases[0])); i++)
  {
    CuAssertIntEquals(tc, APX_INVALID_NAME_ERROR, apx_parser_parse_cstr(&parser, invalid_cases[i]));
  }

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_utf8_string_literals_and_escapes(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "# Kommentar med \xC3\xA5\xC3\xA4\xC3\xB6 och \xF0\x9F\x98\x80\n"
                         "N\"Utf8Node\"\n"
                         "T\"Temp_T\"S:RS(0, 100, 0, 1, 1, \"\xC2\xB0"
                         "C\")\n"
                         "P\"City\"A[16]:=\"Malm\xC3\xB6\"\n"
                         "P\"Escaped\"A[64]:=\"Line 1\\n\\\"Quoted\\\"\\\\tab\\t\\u00E5\\uD83D\\uDE00\"\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  bool ok = false;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);

  // Check UTF-8 RS unit
  apx_data_type_t *dt = apx_node_get_data_type(node, 0);
  CuAssertPtrNotNull(tc, dt);
  apx_type_attributes_t *type_attr = apx_data_type_get_attributes(dt);
  CuAssertPtrNotNull(tc, type_attr);
  apx_rational_scaling_t *rs = (apx_rational_scaling_t *)apx_type_attributes_get_computation(type_attr, 0);
  CuAssertPtrNotNull(tc, rs);
  CuAssertStrEquals(tc,
    "\xC2\xB0"
    "C",
    rs->unit);

  // Check UTF-8 string initializer
  apx_port_t *p0 = apx_node_get_provide_port(node, 0);
  CuAssertPtrNotNull(tc, p0);
  dtl_sv_t *sv0 = (dtl_sv_t *)apx_port_attributes_get_init_value(apx_port_get_attributes(p0));
  CuAssertPtrNotNull(tc, sv0);
  CuAssertStrEquals(tc, "Malm\xC3\xB6", dtl_sv_to_cstr(sv0, &ok));
  CuAssertTrue(tc, ok);

  // Check JSON escape decoding including \n, \", \\, \t, \u00E5, surrogate pair \uD83D\uDE00
  apx_port_t *p1 = apx_node_get_provide_port(node, 1);
  CuAssertPtrNotNull(tc, p1);
  dtl_sv_t *sv1 = (dtl_sv_t *)apx_port_attributes_get_init_value(apx_port_get_attributes(p1));
  CuAssertPtrNotNull(tc, sv1);
  CuAssertStrEquals(tc, "Line 1\n\"Quoted\"\\tab\t\xC3\xA5\xF0\x9F\x98\x80", dtl_sv_to_cstr(sv1, &ok));
  CuAssertTrue(tc, ok);

  apx_node_delete(node);

  // Reject unescaped control chars, DEL (0x7F), invalid escape, and unpaired surrogate in StringLiteral
  const char *bad_strings[] = {"APX/1.3\nN\"Ok\"\nP\"S\"A[16]:=\"raw\ttab\"\n",
    "APX/1.3\nN\"Ok\"\nP\"S\"A[16]:=\"raw\177del\"\n", "APX/1.3\nN\"Ok\"\nP\"S\"A[16]:=\"bad\\q\"\n",
    "APX/1.3\nN\"Ok\"\nP\"S\"A[16]:=\"\\uD800\"\n"};
  for (size_t i = 0u; i < (sizeof(bad_strings) / sizeof(bad_strings[0])); i++)
  {
    CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, bad_strings[i]));
    CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  }

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_parse_invalid_utf8_and_chunked_streaming(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // UTF-8 BOM at start of file is rejected
  const char *with_bom = "\xEF\xBB\xBF"
                         "APX/1.3\nN\"Ok\"\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, with_bom));
  CuAssertIntEquals(tc, 1, apx_parser_get_error_line(&parser));

  // Non-ASCII at start of line is rejected
  const char *non_ascii_start = "APX/1.3\nN\"Ok\"\n\xC3\xA4"
                                "P\"S\"C\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, non_ascii_start));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  // Malformed UTF-8 in comment, overlong, surrogate, lone continuation, truncated UTF-8
  const char *malformed_cases[] = {"APX/1.3\nN\"Ok\"\n# bad comment \xE4\x61\n",
    "APX/1.3\nN\"Ok\"\nP\"S\"A[8]:=\"\xC0\x80\"\n", "APX/1.3\nN\"Ok\"\nP\"S\"A[8]:=\"\xED\xA0\x80\"\n",
    "APX/1.3\nN\"Ok\"\nP\"S\"A[8]:=\"\x80\"\n", "APX/1.3\nN\"Ok\"\nP\"S\"A[8]:=\"\xE3\x82"};
  for (size_t i = 0u; i < (sizeof(malformed_cases) / sizeof(malformed_cases[0])); i++)
  {
    CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, malformed_cases[i]));
    CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  }

  // Embedded NUL byte inside binary stream is rejected
  const uint8_t with_nul[] = "APX/1.3\nN\"Ok\"\nP\"S\"A[8]:=\"a\0b\"\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_bstr(&parser, with_nul, with_nul + sizeof(with_nul) - 1u));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  // Chunk-split valid UTF-8 (1 byte per write) reassembles and parses cleanly
  const char *chunked_valid = "APX/1.3\n"
                              "N\"ChunkNode\"\n"
                              "P\"Greeting\"A[32]:=\"Hej Malm\xC3\xB6 \xF0\x9F\x98\x80\"\n";
  size_t const chunked_len = strlen(chunked_valid);
  apx_istream_reset(&stream);
  apx_istream_open(&stream);
  for (size_t i = 0u; i < chunked_len; i++)
  {
    apx_istream_write(&stream, (const uint8_t *)(chunked_valid + i), 1u);
  }
  apx_istream_close(&stream);
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_parser_get_last_error(&parser));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_port_t *port = apx_node_get_provide_port(node, 0);
  CuAssertPtrNotNull(tc, port);
  bool ok = false;
  dtl_sv_t *sv = (dtl_sv_t *)apx_port_attributes_get_init_value(apx_port_get_attributes(port));
  CuAssertStrEquals(tc, "Hej Malm\xC3\xB6 \xF0\x9F\x98\x80", dtl_sv_to_cstr(sv, &ok));
  CuAssertTrue(tc, ok);
  apx_node_delete(node);

  // Chunk-split malformed UTF-8 fails on offending line and ignores subsequent chunks
  const char *chunked_bad = "APX/1.3\nN\"BadChunk\"\nP\"S\"A[16]:=\"\xC3\x28\"\nP\"After\"C:=1\n";
  size_t const chunked_bad_len = strlen(chunked_bad);
  apx_istream_reset(&stream);
  apx_istream_open(&stream);
  for (size_t i = 0u; i < chunked_bad_len; i++)
  {
    apx_istream_write(&stream, (const uint8_t *)(chunked_bad + i), 1u);
  }
  apx_istream_close(&stream);
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_get_last_error(&parser));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_column_invalid_type_specifier(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "P\"Sig\"Z\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 6, apx_parser_get_error_offset(&parser));
  CuAssertStrEquals(tc, "P\"Sig\"Z", apx_parser_get_error_line_text(&parser));
  adt_str_t *diag = apx_parser_format_error(&parser, "node.apx");
  CuAssertPtrNotNull(tc, diag);
  CuAssertStrEquals(tc,
    "node.apx:3:7: error: Parse error\n"
    "    P\"Sig\"Z\n"
    "          ^\n",
    adt_str_cstr(diag));
  adt_str_delete(diag);

  // Leading whitespace is preserved in column/offset calculations
  const char *indented = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "  P\"Sig\"Z\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, indented));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 9, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_offset(&parser));
  CuAssertStrEquals(tc, "  P\"Sig\"Z", apx_parser_get_error_line_text(&parser));
  diag = apx_parser_format_error(&parser, "indented.apx");
  CuAssertPtrNotNull(tc, diag);
  CuAssertStrEquals(tc,
    "indented.apx:3:9: error: Parse error\n"
    "      P\"Sig\"Z\n"
    "            ^\n",
    adt_str_cstr(diag));
  adt_str_delete(diag);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_column_unmatched_delimiters_in_records(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Missing outer closing brace in nested record
  const char *unclosed_brace = "APX/1.3\n"
                               "N\"TestNode\"\n"
                               "P\"Rec\"{\"Outer\"{\"A\"C\"B\"S}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_brace));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 25, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 24, apx_parser_get_error_offset(&parser));

  // Unmatched array bracket inside record field
  const char *unclosed_bracket = "APX/1.3\n"
                                 "N\"TestNode\"\n"
                                 "P\"Rec\"{\"A\"C[10\"B\"S}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_bracket));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 15, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 14, apx_parser_get_error_offset(&parser));

  // Unmatched limit parenthesis inside record field
  const char *unclosed_paren = "APX/1.3\n"
                               "N\"TestNode\"\n"
                               "P\"Rec\"{\"A\"C(0,7\"B\"S}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_paren));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 16, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 15, apx_parser_get_error_offset(&parser));

  // Unclosed opening brace at end of line
  const char *dangling_brace = "APX/1.3\n"
                               "N\"TestNode\"\n"
                               "P\"Rec\"{\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, dangling_brace));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_offset(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_column_exceeding_max_psg_len(CuTest *tc)
{
  adt_str_t *doc = adt_str_new_cstr("APX/1.3\nN\"LongNode\"\nP\"Big\"{");
  int i = 0;
  while (adt_str_length(doc) < (APX_MAX_PSG_LEN + 64))
  {
    char field[32];
    snprintf(field, sizeof(field), "\"f%d\"C", i++);
    adt_str_append_cstr(doc, field);
  }
  adt_str_append_cstr(doc, "}\n");

  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  CuAssertIntEquals(tc, APX_LENGTH_ERROR, apx_parser_parse_cstr(&parser, adt_str_cstr(doc)));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 6, apx_parser_get_error_offset(&parser));

  adt_str_t *diag = apx_parser_format_error(&parser, "long.apx");
  CuAssertPtrNotNull(tc, diag);
  CuAssertPtrNotNull(tc, strstr(adt_str_cstr(diag), "long.apx:3:7: error: Length error\n"));
  CuAssertPtrNotNull(tc, strstr(adt_str_cstr(diag), "...\n          ^\n"));
  adt_str_delete(diag);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
  adt_str_delete(doc);
}

static void test_error_column_malformed_attributes_and_stray_chars(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Stray characters after version
  CuAssertIntEquals(tc, APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3extra\n"));
  CuAssertIntEquals(tc, 1, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));

  // Stray characters after node name
  CuAssertIntEquals(
    tc, APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"junk\n"));
  CuAssertIntEquals(tc, 2, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));

  // Stray characters after data signature
  CuAssertIntEquals(
    tc, APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nP\"Sig\"Cextra\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));

  // Invalid second port attribute after comma
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nP\"Sig\"C:=1,BAD\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 12, apx_parser_get_error_column(&parser));

  // Unclosed initializer list
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nP\"Sig\"C:={1, 2\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 15, apx_parser_get_error_column(&parser));

  // Trailing comma in port attributes
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nP\"Sig\"C:=1,\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 11, apx_parser_get_error_column(&parser));

  // Missing attribute after colon
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nP\"Sig\"C:\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));

  // Malformed second type attribute
  CuAssertIntEquals(
    tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nT\"MyT\"C:VT(0,\"Ok\"),BAD\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 20, apx_parser_get_error_column(&parser));

  // Malformed rational scaling argument
  CuAssertIntEquals(
    tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Test\"\nT\"MyT\"C:RS(0,10,0,1,bad,\"u\")\n"));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 21, apx_parser_get_error_column(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_column_utf8_and_diagnostic_format(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Valid parse produces no error and NULL diagnostic
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, "APX/1.3\nN\"Ok\"\n"));
  CuAssertIntEquals(tc, 0, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, -1, apx_parser_get_error_offset(&parser));
  CuAssertPtrEquals(tc, NULL, (void *)apx_parser_get_error_line_text(&parser));
  CuAssertPtrEquals(tc, NULL, (void *)apx_parser_format_error(&parser, "ok.apx"));
  apx_node_delete(apx_parser_take_last_node(&parser));

  // UTF-8 string before invalid attribute: 2-byte 'ö' counts as 1 column but 2 byte offsets
  const char *utf8_err = "APX/1.3\n"
                         "N\"Test\"\n"
                         "P\"Msg\"A[16]:=\"Hej Malm\xC3\xB6\",BAD\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, utf8_err));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 26, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 26, apx_parser_get_error_offset(&parser));

  adt_str_t *diag = apx_parser_format_error(&parser, NULL);
  CuAssertPtrNotNull(tc, diag);
  CuAssertStrEquals(tc,
    "<input>:3:26: error: Parse error\n"
    "    P\"Msg\"A[16]:=\"Hej Malm\xC3\xB6\",BAD\n"
    "                             ^\n",
    adt_str_cstr(diag));
  adt_str_delete(diag);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_diagnostics_unmatched_delimiters_in_records(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Unmatched closing brace in nested record:
  // Col:     1234567890123456789012345678901
  // Line 3:  P"Rec"{"A"C"Inner"{"B"S"C"L}
  const char *unclosed_brace = "APX/1.3\n"
                               "N\"TestNode\"\n"
                               "P\"Rec\"{\"A\"C\"Inner\"{\"B\"S\"C\"L}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_brace));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 29, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 28, apx_parser_get_error_offset(&parser));
  CuAssertStrEquals(tc, "P\"Rec\"{\"A\"C\"Inner\"{\"B\"S\"C\"L}", apx_parser_get_error_line_text(&parser));
  adt_str_t *formatted = apx_parser_format_error(&parser, "rec.apx");
  CuAssertPtrNotNull(tc, formatted);
  CuAssertStrEquals(tc,
    "rec.apx:3:29: error: Parse error\n"
    "    P\"Rec\"{\"A\"C\"Inner\"{\"B\"S\"C\"L}\n"
    "                                ^\n",
    adt_str_cstr(formatted));
  adt_str_delete(formatted);

  // Unmatched array bracket inside nested record:
  // Col:     12345678901234567890123456
  // Line 3:  P"Rec"{"A"C[10"B"S}
  const char *unclosed_bracket = "APX/1.3\n"
                                 "N\"TestNode\"\n"
                                 "P\"Rec\"{\"A\"C[10\"B\"S}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_bracket));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 15, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 14, apx_parser_get_error_offset(&parser));

  // Unmatched limit parenthesis inside record:
  // Col:     12345678901234567890123456
  // Line 3:  P"Rec"{"A"C(0,7"B"S}
  const char *unclosed_paren = "APX/1.3\n"
                               "N\"TestNode\"\n"
                               "P\"Rec\"{\"A\"C(0,7\"B\"S}\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_paren));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 16, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 15, apx_parser_get_error_offset(&parser));

  // Lone opening brace at end of line:
  const char *lone_brace = "APX/1.3\n"
                           "N\"TestNode\"\n"
                           "P\"Rec\"{\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, lone_brace));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_offset(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_diagnostics_invalid_type_specifier_and_indentation(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Leading whitespace is preserved when computing 1-based column and formatting caret
  // Col:     123456789012345678
  // Line 3:    P"BadType"Z:=0
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "  P\"BadType\"Z:=0\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 13, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 12, apx_parser_get_error_offset(&parser));
  CuAssertStrEquals(tc, "  P\"BadType\"Z:=0", apx_parser_get_error_line_text(&parser));
  adt_str_t *formatted = apx_parser_format_error(&parser, "bad_type.apx");
  CuAssertPtrNotNull(tc, formatted);
  CuAssertStrEquals(tc,
    "bad_type.apx:3:13: error: Parse error\n"
    "      P\"BadType\"Z:=0\n"
    "                ^\n",
    adt_str_cstr(formatted));
  adt_str_delete(formatted);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_diagnostics_signature_too_long(CuTest *tc)
{
  adt_str_t *apx = adt_str_new_cstr("APX/1.3\nN\"LongSig\"\nP\"Big\"{");
  CuAssertPtrNotNull(tc, apx);
  int i = 0;
  while (adt_str_length(apx) < (APX_MAX_PSG_LEN + 64))
  {
    char field[32];
    snprintf(field, sizeof(field), "\"f%d\"C", i++);
    adt_str_append_cstr(apx, field);
  }
  adt_str_append_cstr(apx, "}\n");

  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertIntEquals(tc, APX_LENGTH_ERROR, apx_parser_parse_cstr(&parser, adt_str_cstr(apx)));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  // P"Big"{ -> '{' is at offset 6, 1-based column 7
  CuAssertIntEquals(tc, 7, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 6, apx_parser_get_error_offset(&parser));
  adt_str_t *formatted = apx_parser_format_error(&parser, "long.apx");
  CuAssertPtrNotNull(tc, formatted);
  CuAssertPtrNotNull(tc, strstr(adt_str_cstr(formatted), "long.apx:3:7: error: Length error\n"));
  CuAssertPtrNotNull(tc, strstr(adt_str_cstr(formatted), "...\n    "));
  CuAssertPtrNotNull(tc, strstr(adt_str_cstr(formatted), "          ^\n"));
  adt_str_delete(formatted);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
  adt_str_delete(apx);
}

static void test_error_diagnostics_malformed_attributes_and_stray_chars(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // Stray characters after data signature
  // Col:     12345678901234
  // Line 3:  P"Sig"C extra
  const char *stray_sig = "APX/1.3\nN\"Node\"\nP\"Sig\"C extra\n";
  CuAssertIntEquals(tc, APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR, apx_parser_parse_cstr(&parser, stray_sig));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 7, apx_parser_get_error_offset(&parser));

  // Stray characters after node declaration
  // Col:     1234567890123
  // Line 2:  N"Node" extra
  const char *stray_node = "APX/1.3\nN\"Node\" extra\n";
  CuAssertIntEquals(tc, APX_STRAY_CHARACTERS_AFTER_PARSE_ERROR, apx_parser_parse_cstr(&parser, stray_node));
  CuAssertIntEquals(tc, 2, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 8, apx_parser_get_error_column(&parser));

  // Malformed second port attribute
  // Col:     123456789012345
  // Line 3:  P"Sig"C:=1,BAD
  const char *bad_second_attr = "APX/1.3\nN\"Node\"\nP\"Sig\"C:=1,BAD\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, bad_second_attr));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 12, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 11, apx_parser_get_error_offset(&parser));

  // Unclosed initializer list
  // Col:     1234567890123456789
  // Line 3:  P"Arr"C[2]:={1, 2
  const char *unclosed_init = "APX/1.3\nN\"Node\"\nP\"Arr\"C[2]:={1, 2\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, unclosed_init));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 18, apx_parser_get_error_column(&parser));

  // Malformed type attribute (invalid VT argument)
  // Col:     12345678901234567890123456
  // Line 3:  T"Spd"S:VT(0,"Off",99)
  const char *bad_vt = "APX/1.3\nN\"Node\"\nT\"Spd\"S:VT(0,\"Off\",99)\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, bad_vt));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 20, apx_parser_get_error_column(&parser));

  // Malformed RS argument
  // Col:     123456789012345678901234567890
  // Line 3:  T"Spd"S:RS(0,10,0,bad,1,"m")
  const char *bad_rs = "APX/1.3\nN\"Node\"\nT\"Spd\"S:RS(0,10,0,bad,1,\"m\")\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, bad_rs));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 19, apx_parser_get_error_column(&parser));

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_error_diagnostics_utf8_column_and_finalize_error(CuTest *tc)
{
  apx_parser_t parser;
  apx_istream_t stream;
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);

  // UTF-8 multibyte char before error: "ä" is 2 bytes (0xC3 0xA4) but 1 character column
  // Chars:  P " M s g " A [ 8 ] : = " ä " , B A D
  // Cols:   1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7
  // Bytes:  0 1 2 3 4 5 6 7 8 9 0 1 2 3,4 5 6 7 (B is at byte 17, col 17)
  const char *utf8_attr_err = "APX/1.3\nN\"Node\"\nP\"Msg\"A[8]:=\"\xC3\xA4\",BAD\n";
  CuAssertIntEquals(tc, APX_PARSE_ERROR, apx_parser_parse_cstr(&parser, utf8_attr_err));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 17, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, 17, apx_parser_get_error_offset(&parser));
  adt_str_t *formatted = apx_parser_format_error(&parser, NULL);
  CuAssertPtrNotNull(tc, formatted);
  CuAssertStrEquals(tc,
    "<input>:3:17: error: Parse error\n"
    "    P\"Msg\"A[8]:=\"\xC3\xA4\",BAD\n"
    "                    ^\n",
    adt_str_cstr(formatted));
  adt_str_delete(formatted);

  // Finalize-time error has line number but no column/caret
  const char *bad_type_ref = "APX/1.3\nN\"Node\"\nP\"Speed\"T[\"MissingType\"]\n";
  CuAssertIntEquals(tc, APX_INVALID_TYPE_REF_ERROR, apx_parser_parse_cstr(&parser, bad_type_ref));
  CuAssertIntEquals(tc, 3, apx_parser_get_error_line(&parser));
  CuAssertIntEquals(tc, 0, apx_parser_get_error_column(&parser));
  CuAssertIntEquals(tc, -1, apx_parser_get_error_offset(&parser));
  CuAssertPtrEquals(tc, NULL, (void *)apx_parser_get_error_line_text(&parser));
  formatted = apx_parser_format_error(&parser, "missing.apx");
  CuAssertPtrNotNull(tc, formatted);
  CuAssertStrEquals(tc, "missing.apx:3: error: Invalid type reference\n", adt_str_cstr(formatted));
  adt_str_delete(formatted);

  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}
