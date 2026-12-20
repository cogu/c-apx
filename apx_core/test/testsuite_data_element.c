/*****************************************************************************
 * \file      testsuite_data_element.c
 * \author    Conny Gustafsson
 * \date      2017-08-13
 * \brief     Unit tests for data element
 *
 * Copyright (c) 2017-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/data_element.h"
#include "apx/data_type.h"
#include "dtl_type.h"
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

static void test_apx_data_element_derive_proper_init_value_uint8(CuTest *tc);
static void test_apx_data_element_derive_proper_init_value_array_of_records(CuTest *tc);
static void test_apx_data_element_to_string_uint8_without_limits(CuTest *tc);
static void test_apx_data_element_to_string_uint8_with_limits(CuTest *tc);
static void test_apx_data_element_to_string_uint8_array_without_limits(CuTest *tc);
static void test_apx_data_element_to_string_uint8_array_with_limits(CuTest *tc);
static void test_apx_data_element_to_string_dynamic_uint8_array_with_limits(CuTest *tc);
static void test_apx_data_element_clone_flattened_nested_record(CuTest *tc);


//////////////////////////////////////////////////////////////////////////////
// GLOBAL VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// LOCAL VARIABLES
//////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////
// GLOBAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////


CuSuite *testsuite_apx_data_element(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_apx_data_element_derive_proper_init_value_uint8);
  SUITE_ADD_TEST(suite, test_apx_data_element_derive_proper_init_value_array_of_records);
  SUITE_ADD_TEST(suite, test_apx_data_element_to_string_uint8_without_limits);
  SUITE_ADD_TEST(suite, test_apx_data_element_to_string_uint8_with_limits);
  SUITE_ADD_TEST(suite, test_apx_data_element_to_string_uint8_array_without_limits);
  SUITE_ADD_TEST(suite, test_apx_data_element_to_string_uint8_array_with_limits);
  SUITE_ADD_TEST(suite, test_apx_data_element_to_string_dynamic_uint8_array_with_limits);
  SUITE_ADD_TEST(suite, test_apx_data_element_clone_flattened_nested_record);


  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// LOCAL FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void test_apx_data_element_derive_proper_init_value_uint8(CuTest *tc)
{
  // Signature: C
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  dtl_sv_t *parsed_init_value = dtl_sv_make_u32(7u);
  dtl_dv_t *proper_init_value = NULL;
  CuAssertUIntEquals(tc, APX_NO_ERROR,
    apx_data_element_derive_proper_init_value(data_element, (dtl_dv_t *)parsed_init_value, &proper_init_value));
  CuAssertPtrNotNull(tc, proper_init_value);
  dtl_dec_ref(parsed_init_value);
  dtl_dec_ref(proper_init_value);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_derive_proper_init_value_array_of_records(CuTest *tc)
{
  // APX: {"Id"S"Value"C}[2]:={ {0xFFFF,0}, {0xFFFF,0} }
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_RECORD);
  CuAssertPtrNotNull(tc, data_element);
  apx_data_element_t *child_element = apx_data_element_new(APX_TYPE_CODE_UINT16);
  CuAssertPtrNotNull(tc, child_element);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_data_element_set_name_cstr(child_element, "Id"));
  apx_data_element_append_child(data_element, child_element);
  child_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, child_element);
  CuAssertUIntEquals(tc, APX_NO_ERROR, apx_data_element_set_name_cstr(child_element, "Value"));
  apx_data_element_append_child(data_element, child_element);
  apx_data_element_set_array_length(data_element, 2u);

  dtl_av_t *parsed_init_value;
  dtl_av_t *child_init_value;
  dtl_dv_t *proper_init_value = NULL;

  parsed_init_value = dtl_av_new();
  child_init_value = dtl_av_new();
  dtl_av_push(child_init_value, (dtl_dv_t *)dtl_sv_make_u32(0xFFFF), false);
  dtl_av_push(child_init_value, (dtl_dv_t *)dtl_sv_make_u32(0u), false);
  dtl_av_push(parsed_init_value, (dtl_dv_t *)child_init_value, false);
  child_init_value = dtl_av_new();
  dtl_av_push(child_init_value, (dtl_dv_t *)dtl_sv_make_u32(0xFFFF), false);
  dtl_av_push(child_init_value, (dtl_dv_t *)dtl_sv_make_u32(0u), false);
  dtl_av_push(parsed_init_value, (dtl_dv_t *)child_init_value, false);
  CuAssertUIntEquals(tc, APX_NO_ERROR,
    apx_data_element_derive_proper_init_value(data_element, (dtl_dv_t *)parsed_init_value, &proper_init_value));
  dtl_dec_ref(parsed_init_value);
  dtl_dec_ref(proper_init_value);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_to_string_uint8_without_limits(CuTest *tc)
{
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  adt_str_t *str = apx_data_element_to_string(data_element, false);
  CuAssertPtrNotNull(tc, str);
  CuAssertStrEquals(tc, "C", adt_str_cstr(str));
  adt_str_delete(str);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_to_string_uint8_with_limits(CuTest *tc)
{
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  apx_data_element_set_limits_uint32(data_element, 0u, 7u);
  adt_str_t *str = apx_data_element_to_string(data_element, false);
  CuAssertPtrNotNull(tc, str);
  CuAssertStrEquals(tc, "C(0,7)", adt_str_cstr(str));
  adt_str_delete(str);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_to_string_uint8_array_without_limits(CuTest *tc)
{
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  apx_data_element_set_array_length(data_element, 10u);
  adt_str_t *str = apx_data_element_to_string(data_element, false);
  CuAssertPtrNotNull(tc, str);
  CuAssertStrEquals(tc, "C[10]", adt_str_cstr(str));
  adt_str_delete(str);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_to_string_uint8_array_with_limits(CuTest *tc)
{
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  apx_data_element_set_array_length(data_element, 10u);
  apx_data_element_set_limits_uint32(data_element, 0u, 7u);
  adt_str_t *str = apx_data_element_to_string(data_element, false);
  CuAssertPtrNotNull(tc, str);
  CuAssertStrEquals(tc, "C(0,7)[10]", adt_str_cstr(str));
  adt_str_delete(str);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_to_string_dynamic_uint8_array_with_limits(CuTest *tc)
{
  apx_data_element_t *data_element = apx_data_element_new(APX_TYPE_CODE_UINT8);
  CuAssertPtrNotNull(tc, data_element);
  apx_data_element_set_array_length(data_element, 10u);
  apx_data_element_set_dynamic_array(data_element);
  apx_data_element_set_limits_uint32(data_element, 0u, 7u);
  adt_str_t *str = apx_data_element_to_string(data_element, false);
  CuAssertPtrNotNull(tc, str);
  CuAssertStrEquals(tc, "C(0,7)[10*]", adt_str_cstr(str));
  adt_str_delete(str);
  apx_data_element_delete(data_element);
}

static void test_apx_data_element_clone_flattened_nested_record(CuTest *tc)
{
  // Inner type: T"Coord2D_t"{"X"s(-1000,1000)"Y"s(-1000,1000)}
  apx_data_element_t *coord_rec = apx_data_element_new(APX_TYPE_CODE_RECORD);
  CuAssertPtrNotNull(tc, coord_rec);
  apx_data_element_t *x_elem = apx_data_element_new(APX_TYPE_CODE_INT16);
  apx_data_element_set_name_cstr(x_elem, "X");
  apx_data_element_set_limits_int32(x_elem, -1000, 1000);
  apx_data_element_append_child(coord_rec, x_elem);
  apx_data_element_t *y_elem = apx_data_element_new(APX_TYPE_CODE_INT16);
  apx_data_element_set_name_cstr(y_elem, "Y");
  apx_data_element_set_limits_int32(y_elem, -1000, 1000);
  apx_data_element_append_child(coord_rec, y_elem);

  apx_data_type_t *coord_type = apx_data_type_new("Coord2D_t", 1);
  CuAssertPtrNotNull(tc, coord_type);
  apx_data_signature_set_element(&coord_type->data_signature, coord_rec);

  // Outer record: {"Coord"T["Coord2D_t"]"Heading"S(0,3599)}
  apx_data_element_t *outer_rec = apx_data_element_new(APX_TYPE_CODE_RECORD);
  CuAssertPtrNotNull(tc, outer_rec);
  apx_data_element_t *coord_ref = apx_data_element_new(APX_TYPE_CODE_REF_PTR);
  apx_data_element_set_name_cstr(coord_ref, "Coord");
  apx_data_element_set_type_ref_ptr(coord_ref, coord_type);
  apx_data_element_append_child(outer_rec, coord_ref);
  apx_data_element_t *heading_elem = apx_data_element_new(APX_TYPE_CODE_UINT16);
  apx_data_element_set_name_cstr(heading_elem, "Heading");
  apx_data_element_set_limits_uint32(heading_elem, 0u, 3599u);
  apx_data_element_append_child(outer_rec, heading_elem);

  apx_data_element_t *flattened = NULL;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_data_element_clone_flattened(outer_rec, &flattened));
  CuAssertPtrNotNull(tc, flattened);

  // Free both outer_rec and coord_type BEFORE stringifying to prove zero dangling type_ref.ptr!
  apx_data_element_delete(outer_rec);
  apx_data_type_delete(coord_type);

  adt_str_t *sig = apx_data_element_to_string(flattened, true);
  CuAssertPtrNotNull(tc, sig);
  CuAssertStrEquals(tc, "{\"Coord\"{\"X\"s(-1000,1000)\"Y\"s(-1000,1000)}\"Heading\"S(0,3599)}", adt_str_cstr(sig));
  adt_str_delete(sig);
  apx_data_element_delete(flattened);
}