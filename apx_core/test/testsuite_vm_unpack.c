/*****************************************************************************
 * \file      testsuite_vm_unpack.c
 * \author    Conny Gustafsson
 * \date      2021-02-07
 * \brief     Unit tests for VM unpack
 *
 * Copyright (c) 2021-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/compiler.h"
#include "apx/parser.h"
#include "apx/vm.h"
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
static void test_apx_vm_unpack_uint8(CuTest *tc);
static void test_apx_vm_unpack_uint16(CuTest *tc);
static void test_apx_vm_unpack_uint32(CuTest *tc);
static void test_apx_vm_unpack_uint64(CuTest *tc);
static void test_apx_vm_unpack_int8(CuTest *tc);
static void test_apx_vm_unpack_int16(CuTest *tc);
static void test_apx_vm_unpack_int32(CuTest *tc);
static void test_apx_vm_unpack_int64(CuTest *tc);
static void test_apx_vm_unpack_uint8_with_range_check(CuTest *tc);
static void test_apx_vm_unpack_uint8_array(CuTest *tc);
static void test_apx_vm_unpack_uint8_array_with_range_check(CuTest *tc);
static void test_apx_vm_unpack_bool(CuTest *tc);
static void test_apx_vm_unpack_byte_array(CuTest *tc);
static void test_apx_vm_unpack_dynamic_byte_array(CuTest *tc);
static void test_apx_vm_unpack_char(CuTest *tc);
static void test_apx_vm_unpack_char_string(CuTest *tc);
static void test_apx_vm_unpack_char8_string(CuTest *tc);
static void test_apx_vm_roundtrip_utf8_and_latin1_strings(CuTest *tc);
static void test_apx_vm_unpack_record_u16_u8(CuTest *tc);
static void test_apx_vm_unpack_array_of_record_u16_u8(CuTest *tc);
static void test_apx_vm_unpack_record_element_with_range_check(CuTest *tc);
static void test_apx_vm_roundtrip_empty_dynamic_arrays(CuTest *tc);
static void test_apx_vm_roundtrip_dynamic_array_of_records(CuTest *tc);
static void test_apx_vm_roundtrip_record_with_array_fields(CuTest *tc);
static void test_apx_vm_roundtrip_fixed_array_of_records(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_vm_unpack(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint8);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint16);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint32);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint64);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_int8);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_int16);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_int32);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_int64);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint8_with_range_check);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint8_array);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_uint8_array_with_range_check);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_bool);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_byte_array);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_dynamic_byte_array);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_char);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_char_string);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_char8_string);
  SUITE_ADD_TEST(suite, test_apx_vm_roundtrip_utf8_and_latin1_strings);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_record_u16_u8);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_array_of_record_u16_u8);
  SUITE_ADD_TEST(suite, test_apx_vm_unpack_record_element_with_range_check);
  SUITE_ADD_TEST(suite, test_apx_vm_roundtrip_empty_dynamic_arrays);
  SUITE_ADD_TEST(suite, test_apx_vm_roundtrip_dynamic_array_of_records);
  SUITE_ADD_TEST(suite, test_apx_vm_roundtrip_record_with_array_fields);
  SUITE_ADD_TEST(suite, test_apx_vm_roundtrip_fixed_array_of_records);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void test_apx_vm_unpack_uint8(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"C";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE] = {0x0u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 0u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 255;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 255u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_uint16(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"S";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT16_SIZE] = {0x0u, 0x00};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 0u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = buf[1] = 255;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, UINT16_MAX, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}


static void test_apx_vm_unpack_uint32(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"L";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT32_SIZE] = {0x0u, 0x0u, 0x0u, 0x0u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 0u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = buf[1] = buf[2] = buf[3] = 255;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, UINT32_MAX, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_uint64(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"Q";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT64_SIZE] = {0x0u, 0x0u, 0x0u, 0x0u, 0x0u, 0x0u, 0x0u, 0x0u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertULIntEquals(tc, 0u, dtl_sv_to_u64(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  memset(buf, 0xff, sizeof(buf));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertULIntEquals(tc, UINT64_MAX, dtl_sv_to_u64(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}


static void test_apx_vm_unpack_int8(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"c";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[INT8_SIZE] = {0x7fu};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT8_MAX, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 0x80;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT8_MIN, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_int16(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"s";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[INT16_SIZE] = {0xffu, 0x7fu};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT16_MAX, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  memset(buf, 0, sizeof(buf));
  buf[1] = 0x80;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT16_MIN, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_int32(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"l";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[INT32_SIZE] = {0xffu, 0xffu, 0xffu, 0x7fu};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT32_MAX, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  memset(buf, 0, sizeof(buf));
  buf[3] = 0x80;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, INT32_MIN, dtl_sv_to_i32(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_int64(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"q";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[INT64_SIZE] = {0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0x7fu};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertLIntEquals(tc, INT64_MAX, dtl_sv_to_i64(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  memset(buf, 0, sizeof(buf));
  buf[7] = 0x80;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertLIntEquals(tc, INT64_MIN, dtl_sv_to_i64(sv, &ok));
  CuAssertTrue(tc, ok);

  apx_vm_delete(vm);
  dtl_dec_ref(sv);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_uint8_with_range_check(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"C(0,7)";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE] = {0x0u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 0u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 7;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertUIntEquals(tc, 7u, dtl_sv_to_u32(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 8;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_uint8_array(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"C[3]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_av_t *av = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE * 3] = {0x0u, 0x12u, 0xff};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&av));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, av);
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type((dtl_dv_t *)av));
  child_sv = (dtl_sv_t *)dtl_av_value(av, 0);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)child_sv));
  CuAssertUIntEquals(tc, 0u, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(av, 1);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)child_sv));
  CuAssertUIntEquals(tc, 0x12u, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(av, 2);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)child_sv));
  CuAssertUIntEquals(tc, 0xffu, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(av);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_uint8_array_with_range_check(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"C(0,3)[3]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_av_t *av = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE * 3] = {0x3u, 0x3u, 0x3u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&av));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, av);
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type((dtl_dv_t *)av));
  CuAssertUIntEquals(tc, 3, dtl_av_length(av));
  child_sv = (dtl_sv_t *)dtl_av_value(av, 0);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(av, 1);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_av_value(av, 2);
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(av);

  buf[2] = 4;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&av));

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_bool(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"b";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE] = {0x0u};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_BOOL, dtl_sv_type(sv));
  CuAssertFalse(tc, dtl_sv_to_bool(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 1;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_BOOL, dtl_sv_type(sv));
  CuAssertTrue(tc, dtl_sv_to_bool(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_byte_array(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"B[4]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  uint8_t buf[UINT8_SIZE * 4] = {0x18u, 0x22u, 0x31u, 0x14u};
  apx_size_t array_length = 4u;
  adt_bytearray_t const *byte_array;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_BYTEARRAY, dtl_sv_type(sv));
  byte_array = dtl_sv_get_bytearray(sv);
  CuAssertPtrNotNull(tc, byte_array);
  CuAssertIntEquals(tc, array_length, adt_bytearray_length(byte_array));
  CuAssertTrue(tc, adt_bytearray_data_equals(byte_array, buf, (uint32_t)sizeof(buf)));
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_dynamic_byte_array(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"B[10*]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  apx_size_t const array_length = 4u;
  uint8_t buf[UINT8_SIZE * 5] = {(uint8_t)array_length, 0x18u, 0x22u, 0x31u, 0x14u};
  adt_bytearray_t const *byte_array = NULL;

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, UINT8_SIZE * 5, (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_BYTEARRAY, dtl_sv_type(sv));
  byte_array = dtl_sv_get_bytearray(sv);
  CuAssertPtrNotNull(tc, byte_array);
  CuAssertIntEquals(tc, array_length, adt_bytearray_length(byte_array));
  CuAssertTrue(tc, adt_bytearray_data_equals(byte_array, &buf[1], array_length));
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_char(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"a";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE] = {'a'};

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_CHAR, dtl_sv_type(sv));
  CuAssertIntEquals(tc, 'a', dtl_sv_to_char(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  buf[0] = 'z';
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_CHAR, dtl_sv_type(sv));
  CuAssertIntEquals(tc, 'z', dtl_sv_to_char(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_char_string(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"a[10]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE * 10] = {'H', 'e', 'l', 'l', 'o', '\0', '\0', '\0', '\0', '\0'};
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_STR, dtl_sv_type(sv));
  CuAssertStrEquals(tc, "Hello", dtl_sv_to_cstr(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_char8_string(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"A[10]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_sv_t *sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE * 10] = {'H', 'e', 'l', 'l', 'o', '\0', '\0', '\0', '\0', '\0'};
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&sv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, sv);
  CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type((dtl_dv_t *)sv));
  CuAssertIntEquals(tc, DTL_SV_STR, dtl_sv_type(sv));
  CuAssertStrEquals(tc, "Hello", dtl_sv_to_cstr(sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(sv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_record_u16_u8(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"{\"First\"S\"Second\"C}";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_hv_t *hv = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  uint8_t buf[UINT16_SIZE + UINT8_SIZE] = {0x34, 0x12, 0x12};
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&hv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x1234, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x12, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(hv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_array_of_record_u16_u8(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"{\"First\"S\"Second\"C}[2]";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_av_t *av = NULL;
  dtl_hv_t *child_hv = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  uint8_t buf[(UINT16_SIZE + UINT8_SIZE) * 2] = {0x34, 0x12, 0x12, 0x78, 0x56, 0x34};
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&av));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, av);
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type((dtl_dv_t *)av));
  CuAssertIntEquals(tc, 2, dtl_av_length(av));
  child_hv = (dtl_hv_t *)dtl_av_value(av, 0);
  CuAssertPtrNotNull(tc, child_hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)child_hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x1234, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x12, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_hv = (dtl_hv_t *)dtl_av_value(av, 1);
  CuAssertPtrNotNull(tc, child_hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)child_hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x5678, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(child_hv, "Second");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 0x34, dtl_sv_to_u32(child_sv, &ok));
  CuAssertTrue(tc, ok);
  dtl_dec_ref(av);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_unpack_record_element_with_range_check(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"TestNode\"\n"
                         "R\"TestPort\"{\"First\"C(0,7)}";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_node_t *node = NULL;
  apx_port_t *port = NULL;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_program_t *program;
  apx_vm_t *vm = apx_vm_new();
  dtl_hv_t *hv = NULL;
  dtl_sv_t *child_sv = NULL;
  bool ok = false;
  uint8_t buf[UINT8_SIZE] = {7u};
  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  port = apx_node_get_last_require_port(node);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  program = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertPtrNotNull(tc, program);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, program));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, buf, sizeof(buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&hv));
  CuAssertUIntEquals(tc, (unsigned int)sizeof(buf), (unsigned int)apx_vm_get_bytes_read(vm));
  CuAssertPtrNotNull(tc, hv);
  CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type((dtl_dv_t *)hv));
  child_sv = (dtl_sv_t *)dtl_hv_get_cstr(hv, "First");
  CuAssertPtrNotNull(tc, child_sv);
  CuAssertIntEquals(tc, DTL_SV_U32, dtl_sv_type(child_sv));
  CuAssertUIntEquals(tc, 7u, dtl_sv_to_u32(child_sv, &ok));
  dtl_dec_ref(hv);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(program);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_roundtrip_utf8_and_latin1_strings(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"StringNode\"\n"
                         "P\"Utf8Port\"A[16]\n"
                         "P\"Latin1Port\"a[16]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_vm_t *vm = apx_vm_new();

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_port_t *utf8_port = apx_node_get_provide_port(node, 0);
  apx_port_t *latin1_port = apx_node_get_provide_port(node, 1);

  apx_compiler_create(&compiler);
  apx_program_t *utf8_pack = apx_compiler_compile_port(&compiler, utf8_port, APX_PACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *utf8_unpack = apx_compiler_compile_port(&compiler, utf8_port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *latin1_pack = apx_compiler_compile_port(&compiler, latin1_port, APX_PACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *latin1_unpack = apx_compiler_compile_port(&compiler, latin1_port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  // 1. UTF-8 port A[16]: round-trip multi-byte UTF-8 including 2-byte ö and 4-byte emoji
  {
    const char *utf8_input = "Malm\xC3\xB6 \xF0\x9F\x98\x80";
    uint8_t wire[16];
    memset(wire, 0xAA, sizeof(wire));
    dtl_sv_t *in_sv = dtl_sv_make_cstr(utf8_input);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, utf8_pack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)in_sv));
    CuAssertIntEquals(tc, 0, memcmp(wire, utf8_input, strlen(utf8_input)));
    CuAssertUIntEquals(tc, 0u, wire[strlen(utf8_input)]);
    dtl_dec_ref(in_sv);

    dtl_sv_t *out_sv = NULL;
    bool ok = false;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, utf8_unpack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&out_sv));
    CuAssertPtrNotNull(tc, out_sv);
    CuAssertStrEquals(tc, utf8_input, dtl_sv_to_cstr(out_sv, &ok));
    CuAssertTrue(tc, ok);
    dtl_dec_ref(out_sv);

    // Malformed UTF-8 bytes on wire for A[16] are rejected cleanly
    uint8_t bad_wire[16] = {0xC3u, 0x28u, 0u};
    out_sv = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, utf8_unpack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, bad_wire, sizeof(bad_wire)));
    CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&out_sv));
    if (out_sv != NULL)
    {
      dtl_dec_ref(out_sv);
    }
  }

  // 2. Latin-1 port a[16]: "Malmö" packs to single-byte 0xF6 on wire and unpacks back to UTF-8 "Malmö"
  {
    const char *utf8_latin1 = "Malm\xC3\xB6";
    uint8_t wire[16];
    memset(wire, 0xAA, sizeof(wire));
    dtl_sv_t *in_sv = dtl_sv_make_cstr(utf8_latin1);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, latin1_pack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)in_sv));
    CuAssertUIntEquals(tc, 'M', wire[0]);
    CuAssertUIntEquals(tc, 'a', wire[1]);
    CuAssertUIntEquals(tc, 'l', wire[2]);
    CuAssertUIntEquals(tc, 'm', wire[3]);
    CuAssertUIntEquals(tc, 0xF6u, wire[4]);
    CuAssertUIntEquals(tc, 0x00u, wire[5]);
    dtl_dec_ref(in_sv);

    dtl_sv_t *out_sv = NULL;
    bool ok = false;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, latin1_unpack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, (dtl_dv_t **)&out_sv));
    CuAssertPtrNotNull(tc, out_sv);
    CuAssertStrEquals(tc, utf8_latin1, dtl_sv_to_cstr(out_sv, &ok));
    CuAssertTrue(tc, ok);
    dtl_dec_ref(out_sv);

    // Non-Latin-1 code point (U+20AC Euro sign) rejected when packing to a[16]
    dtl_sv_t *non_latin1 = dtl_sv_make_cstr("\xE2\x82\xAC");
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, latin1_pack));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_VALUE_CONVERSION_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)non_latin1));
    dtl_dec_ref(non_latin1);
  }

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(utf8_pack);
  APX_PROGRAM_DELETE(utf8_unpack);
  APX_PROGRAM_DELETE(latin1_pack);
  APX_PROGRAM_DELETE(latin1_unpack);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_roundtrip_empty_dynamic_arrays(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"EmptyDynNode\"\n"
                         "P\"DynScalars\"S[4*]\n"
                         "P\"DynLatin1\"a[8*]\n"
                         "P\"DynUtf8\"A[8*]\n"
                         "P\"DynBytes\"B[8*]\n"
                         "P\"DynRecords\"{\"Code\"S\"Label\"a[9*]}[4*]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_vm_t *vm = apx_vm_new();

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_compiler_create(&compiler);

  // 1. Empty dynamic scalar array S[4*]
  {
    apx_port_t *port = apx_node_get_provide_port(node, 0);
    apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
    apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

    uint8_t wire[1u + 4u * 2u];
    memset(wire, 0xAA, sizeof(wire));
    dtl_av_t *empty_av = dtl_av_new();
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)empty_av));
    CuAssertUIntEquals(tc, 0u, wire[0]);
    dtl_dec_ref(empty_av);

    dtl_dv_t *out = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(out));
    CuAssertIntEquals(tc, 0, dtl_av_length((dtl_av_t *)out));
    dtl_dec_ref(out);
    APX_PROGRAM_DELETE(pack_prog);
    APX_PROGRAM_DELETE(unpack_prog);
  }

  // 2 & 3. Empty dynamic Latin-1 string a[8*] and UTF-8 string A[8*]
  for (int32_t port_idx = 1; port_idx <= 2; port_idx++)
  {
    apx_port_t *port = apx_node_get_provide_port(node, port_idx);
    apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
    apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

    uint8_t wire[1u + 8u];
    memset(wire, 0xAA, sizeof(wire));
    dtl_sv_t *empty_sv = dtl_sv_make_cstr("");
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)empty_sv));
    CuAssertUIntEquals(tc, 0u, wire[0]);
    dtl_dec_ref(empty_sv);

    dtl_dv_t *out = NULL;
    bool ok = false;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type(out));
    CuAssertStrEquals(tc, "", dtl_sv_to_cstr((dtl_sv_t *)out, &ok));
    CuAssertTrue(tc, ok);
    dtl_dec_ref(out);
    APX_PROGRAM_DELETE(pack_prog);
    APX_PROGRAM_DELETE(unpack_prog);
  }

  // 4. Empty dynamic byte array B[8*]
  {
    apx_port_t *port = apx_node_get_provide_port(node, 3);
    apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
    apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

    uint8_t wire[1u + 8u];
    memset(wire, 0xAA, sizeof(wire));
    uint8_t const dummy = 0u;
    dtl_sv_t *empty_bytes = dtl_sv_make_bytearray_raw(&dummy, 0u);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)empty_bytes));
    CuAssertUIntEquals(tc, 0u, wire[0]);
    dtl_dec_ref(empty_bytes);

    dtl_dv_t *out = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_SCALAR, dtl_dv_type(out));
    CuAssertIntEquals(tc, DTL_SV_BYTEARRAY, dtl_sv_type((dtl_sv_t *)out));
    adt_bytearray_t const *ba = dtl_sv_get_bytearray((dtl_sv_t *)out);
    CuAssertPtrNotNull(tc, ba);
    CuAssertUIntEquals(tc, 0u, adt_bytearray_length(ba));
    dtl_dec_ref(out);
    APX_PROGRAM_DELETE(pack_prog);
    APX_PROGRAM_DELETE(unpack_prog);
  }

  // 5. Empty dynamic array of records {"Code"S"Label"a[9*]}[4*]
  {
    apx_port_t *port = apx_node_get_provide_port(node, 4);
    apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
    apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
    CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

    uint8_t wire[1u + 4u * 12u];
    memset(wire, 0xAA, sizeof(wire));
    dtl_av_t *empty_av = dtl_av_new();
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)empty_av));
    CuAssertUIntEquals(tc, 0u, wire[0]);
    dtl_dec_ref(empty_av);

    dtl_dv_t *out = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(out));
    CuAssertIntEquals(tc, 0, dtl_av_length((dtl_av_t *)out));
    dtl_dec_ref(out);
    APX_PROGRAM_DELETE(pack_prog);
    APX_PROGRAM_DELETE(unpack_prog);
  }

  apx_vm_delete(vm);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_roundtrip_dynamic_array_of_records(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"DiagLogNode\"\n"
                         "T\"DiagEvent_t\"{\"Code\"S\"Severity\"C(0,3)\"Label\"a[9*]}\n"
                         "T\"DiagLog_t\"T[\"DiagEvent_t\"][4*]\n"
                         "P\"DiagLog\"T[\"DiagLog_t\"]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_vm_t *vm = apx_vm_new();

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_port_t *port = apx_node_get_provide_port(node, 0);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  // 1. Two elements with short labels verify uniform 13-byte padded_next stride
  {
    dtl_av_t *av = dtl_av_new();
    dtl_hv_t *e0 = dtl_hv_new();
    dtl_hv_set_cstr(e0, "Code", (dtl_dv_t *)dtl_sv_make_u32(0x1234u), false);
    dtl_hv_set_cstr(e0, "Severity", (dtl_dv_t *)dtl_sv_make_u32(1u), false);
    dtl_hv_set_cstr(e0, "Label", (dtl_dv_t *)dtl_sv_make_cstr("OK"), false);
    dtl_av_push(av, (dtl_dv_t *)e0, false);

    dtl_hv_t *e1 = dtl_hv_new();
    dtl_hv_set_cstr(e1, "Code", (dtl_dv_t *)dtl_sv_make_u32(0xABCDu), false);
    dtl_hv_set_cstr(e1, "Severity", (dtl_dv_t *)dtl_sv_make_u32(3u), false);
    dtl_hv_set_cstr(e1, "Label", (dtl_dv_t *)dtl_sv_make_cstr("ERR"), false);
    dtl_av_push(av, (dtl_dv_t *)e1, false);

    uint8_t wire[53];
    memset(wire, 0, sizeof(wire));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)av));
    dtl_dec_ref(av);

    // Check exact wire offsets: count at [0], e0 at [1..13], e1 at [14..26]
    CuAssertUIntEquals(tc, 2u, wire[0]);
    CuAssertUIntEquals(tc, 0x34u, wire[1]);
    CuAssertUIntEquals(tc, 0x12u, wire[2]);
    CuAssertUIntEquals(tc, 1u, wire[3]);
    CuAssertUIntEquals(tc, 2u, wire[4]);
    CuAssertUIntEquals(tc, 'O', wire[5]);
    CuAssertUIntEquals(tc, 'K', wire[6]);
    CuAssertUIntEquals(tc, 0xCDu, wire[14]);
    CuAssertUIntEquals(tc, 0xABu, wire[15]);
    CuAssertUIntEquals(tc, 3u, wire[16]);
    CuAssertUIntEquals(tc, 3u, wire[17]);
    CuAssertUIntEquals(tc, 'E', wire[18]);
    CuAssertUIntEquals(tc, 'R', wire[19]);
    CuAssertUIntEquals(tc, 'R', wire[20]);

    dtl_dv_t *out = NULL;
    bool ok = false;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(out));
    dtl_av_t *out_av = (dtl_av_t *)out;
    CuAssertIntEquals(tc, 2, dtl_av_length(out_av));

    dtl_hv_t *out0 = (dtl_hv_t *)dtl_av_value(out_av, 0);
    CuAssertUIntEquals(tc, 0x1234u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(out0, "Code"), &ok));
    CuAssertTrue(tc, ok);
    CuAssertUIntEquals(tc, 1u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(out0, "Severity"), &ok));
    CuAssertTrue(tc, ok);
    CuAssertStrEquals(tc, "OK", dtl_sv_to_cstr((dtl_sv_t *)dtl_hv_get_cstr(out0, "Label"), &ok));
    CuAssertTrue(tc, ok);

    dtl_hv_t *out1 = (dtl_hv_t *)dtl_av_value(out_av, 1);
    CuAssertUIntEquals(tc, 0xABCDu, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(out1, "Code"), &ok));
    CuAssertTrue(tc, ok);
    CuAssertUIntEquals(tc, 3u, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(out1, "Severity"), &ok));
    CuAssertTrue(tc, ok);
    CuAssertStrEquals(tc, "ERR", dtl_sv_to_cstr((dtl_sv_t *)dtl_hv_get_cstr(out1, "Label"), &ok));
    CuAssertTrue(tc, ok);
    dtl_dec_ref(out);
  }

  // 2. Out-of-range array length (>4) and out-of-range Severity (>3) are rejected
  {
    uint8_t bad_len_wire[53];
    memset(bad_len_wire, 0, sizeof(bad_len_wire));
    bad_len_wire[0] = 5u;
    dtl_dv_t *out = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, bad_len_wire, sizeof(bad_len_wire)));
    CuAssertIntEquals(tc, APX_VALUE_LENGTH_ERROR, apx_vm_unpack_value(vm, &out));
    if (out != NULL)
    {
      dtl_dec_ref(out);
    }

    uint8_t bad_sev_wire[53];
    memset(bad_sev_wire, 0, sizeof(bad_sev_wire));
    bad_sev_wire[0] = 1u;
    bad_sev_wire[3] = 4u; // Severity > 3
    out = NULL;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, bad_sev_wire, sizeof(bad_sev_wire)));
    CuAssertIntEquals(tc, APX_VALUE_RANGE_ERROR, apx_vm_unpack_value(vm, &out));
    if (out != NULL)
    {
      dtl_dec_ref(out);
    }
  }

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(pack_prog);
  APX_PROGRAM_DELETE(unpack_prog);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_roundtrip_record_with_array_fields(CuTest *tc)
{
  const char *apx_text =
    "APX/1.3\n"
    "N\"FrameNode\"\n"
    "T\"PayloadBlob_t\"B[8*]\n"
    "T\"SensorFrame_t\"{\"Header\"B[4]\"Readings\"s(-500,500)[3]\"Payload\"T[\"PayloadBlob_t\"]\"Seq\"C}\n"
    "P\"SensorFrame\"T[\"SensorFrame_t\"]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_vm_t *vm = apx_vm_new();

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_port_t *port = apx_node_get_provide_port(node, 0);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  // Test both populated (3-byte) and empty (0-byte) dynamic Payload; Seq must always be at offset 19
  uint32_t const payload_lens[2] = {3u, 0u};
  uint8_t const payload_data[3] = {0xAAu, 0xBBu, 0xCCu};
  for (size_t case_idx = 0u; case_idx < 2u; case_idx++)
  {
    uint32_t const payload_len = payload_lens[case_idx];
    uint8_t const header_bytes[4] = {0xDEu, 0xADu, 0xBEu, 0xEFu};
    dtl_av_t *readings = dtl_av_new();
    dtl_av_push(readings, (dtl_dv_t *)dtl_sv_make_i32(-250), false);
    dtl_av_push(readings, (dtl_dv_t *)dtl_sv_make_i32(0), false);
    dtl_av_push(readings, (dtl_dv_t *)dtl_sv_make_i32(450), false);

    dtl_hv_t *frame = dtl_hv_new();
    dtl_hv_set_cstr(frame, "Header", (dtl_dv_t *)dtl_sv_make_bytearray_raw(header_bytes, 4u), false);
    dtl_hv_set_cstr(frame, "Readings", (dtl_dv_t *)readings, false);
    dtl_hv_set_cstr(frame, "Payload", (dtl_dv_t *)dtl_sv_make_bytearray_raw(payload_data, payload_len), false);
    dtl_hv_set_cstr(frame, "Seq", (dtl_dv_t *)dtl_sv_make_u32(42u + (uint32_t)case_idx), false);

    uint8_t wire[20];
    memset(wire, 0, sizeof(wire));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)frame));
    dtl_dec_ref(frame);

    CuAssertIntEquals(tc, 0, memcmp(wire, header_bytes, 4u));
    CuAssertUIntEquals(tc, payload_len, wire[10]);
    if (payload_len > 0u)
    {
      CuAssertIntEquals(tc, 0, memcmp(&wire[11], payload_data, payload_len));
    }
    CuAssertUIntEquals(tc, 42u + (uint32_t)case_idx, wire[19]);

    dtl_dv_t *out = NULL;
    bool ok = false;
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
    CuAssertPtrNotNull(tc, out);
    CuAssertIntEquals(tc, DTL_DV_HASH, dtl_dv_type(out));
    dtl_hv_t *out_hv = (dtl_hv_t *)out;

    adt_bytearray_t const *out_hdr = dtl_sv_get_bytearray((dtl_sv_t *)dtl_hv_get_cstr(out_hv, "Header"));
    CuAssertPtrNotNull(tc, out_hdr);
    CuAssertUIntEquals(tc, 4u, adt_bytearray_length(out_hdr));
    CuAssertIntEquals(tc, 0, memcmp(adt_bytearray_data(out_hdr), header_bytes, 4u));

    dtl_av_t *out_readings = (dtl_av_t *)dtl_hv_get_cstr(out_hv, "Readings");
    CuAssertIntEquals(tc, 3, dtl_av_length(out_readings));
    CuAssertIntEquals(tc, -250, dtl_sv_to_i32((dtl_sv_t *)dtl_av_value(out_readings, 0), &ok));
    CuAssertTrue(tc, ok);
    CuAssertIntEquals(tc, 0, dtl_sv_to_i32((dtl_sv_t *)dtl_av_value(out_readings, 1), &ok));
    CuAssertTrue(tc, ok);
    CuAssertIntEquals(tc, 450, dtl_sv_to_i32((dtl_sv_t *)dtl_av_value(out_readings, 2), &ok));
    CuAssertTrue(tc, ok);

    adt_bytearray_t const *out_payload = dtl_sv_get_bytearray((dtl_sv_t *)dtl_hv_get_cstr(out_hv, "Payload"));
    CuAssertPtrNotNull(tc, out_payload);
    CuAssertUIntEquals(tc, payload_len, adt_bytearray_length(out_payload));
    if (payload_len > 0u)
    {
      CuAssertIntEquals(tc, 0, memcmp(adt_bytearray_data(out_payload), payload_data, payload_len));
    }
    CuAssertUIntEquals(tc, 42u + (uint32_t)case_idx, dtl_sv_to_u32((dtl_sv_t *)dtl_hv_get_cstr(out_hv, "Seq"), &ok));
    CuAssertTrue(tc, ok);
    dtl_dec_ref(out);
  }

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(pack_prog);
  APX_PROGRAM_DELETE(unpack_prog);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}

static void test_apx_vm_roundtrip_fixed_array_of_records(CuTest *tc)
{
  const char *apx_text = "APX/1.3\n"
                         "N\"WaypointNode\"\n"
                         "T\"Coord2D_t\"{\"X\"s\"Y\"s}\n"
                         "T\"WaypointList_t\"T[\"Coord2D_t\"][4]\n"
                         "P\"Waypoints\"T[\"WaypointList_t\"]\n";
  apx_parser_t parser;
  apx_istream_t stream;
  apx_compiler_t compiler;
  apx_error_t error_code = APX_NO_ERROR;
  apx_vm_t *vm = apx_vm_new();

  apx_istream_create(&stream);
  apx_parser_create(&parser, &stream);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_parser_parse_cstr(&parser, apx_text));
  apx_node_t *node = apx_parser_take_last_node(&parser);
  CuAssertPtrNotNull(tc, node);
  apx_port_t *port = apx_node_get_provide_port(node, 0);
  CuAssertPtrNotNull(tc, port);
  apx_compiler_create(&compiler);
  apx_program_t *pack_prog = apx_compiler_compile_port(&compiler, port, APX_PACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);
  apx_program_t *unpack_prog = apx_compiler_compile_port(&compiler, port, APX_UNPACK_PROGRAM, &error_code);
  CuAssertIntEquals(tc, APX_NO_ERROR, error_code);

  int32_t const xs[4] = {-100, 0, 250, 32000};
  int32_t const ys[4] = {100, -50, 500, -32000};
  dtl_av_t *av = dtl_av_new();
  for (int32_t i = 0; i < 4; i++)
  {
    dtl_hv_t *pt = dtl_hv_new();
    dtl_hv_set_cstr(pt, "X", (dtl_dv_t *)dtl_sv_make_i32(xs[i]), false);
    dtl_hv_set_cstr(pt, "Y", (dtl_dv_t *)dtl_sv_make_i32(ys[i]), false);
    dtl_av_push(av, (dtl_dv_t *)pt, false);
  }

  uint8_t wire[16];
  memset(wire, 0, sizeof(wire));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, pack_prog));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_write_buffer(vm, wire, sizeof(wire)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_pack_value(vm, (dtl_dv_t *)av));
  dtl_dec_ref(av);

  dtl_dv_t *out = NULL;
  bool ok = false;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_select_program(vm, unpack_prog));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_set_read_buffer(vm, wire, sizeof(wire)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_vm_unpack_value(vm, &out));
  CuAssertPtrNotNull(tc, out);
  CuAssertIntEquals(tc, DTL_DV_ARRAY, dtl_dv_type(out));
  dtl_av_t *out_av = (dtl_av_t *)out;
  CuAssertIntEquals(tc, 4, dtl_av_length(out_av));
  for (int32_t i = 0; i < 4; i++)
  {
    dtl_hv_t *pt = (dtl_hv_t *)dtl_av_value(out_av, i);
    CuAssertIntEquals(tc, xs[i], dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(pt, "X"), &ok));
    CuAssertTrue(tc, ok);
    CuAssertIntEquals(tc, ys[i], dtl_sv_to_i32((dtl_sv_t *)dtl_hv_get_cstr(pt, "Y"), &ok));
    CuAssertTrue(tc, ok);
  }
  dtl_dec_ref(out);

  apx_vm_delete(vm);
  APX_PROGRAM_DELETE(pack_prog);
  APX_PROGRAM_DELETE(unpack_prog);
  apx_compiler_destroy(&compiler);
  apx_node_delete(node);
  apx_parser_destroy(&parser);
  apx_istream_destroy(&stream);
}