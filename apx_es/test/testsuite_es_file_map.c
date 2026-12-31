/*****************************************************************************
 * \file      testsuite_es_file_map.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Unit tests for zero-heap apx_es_file and apx_es_file_map
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include "apx_es/file_map.h"
#include <stdio.h>
#include <string.h>

static void test_auto_assign_all_apx13_regions(CuTest *tc)
{
  static uint8_t const def1[128] = {1u};
  static uint8_t const def2[64] = {2u};
  uint8_t out1_buf[32];
  uint8_t out2_buf[1200];
  uint8_t cout1_buf[8];
  uint8_t cout2_buf[16];
  uint8_t user1_buf[64];
  uint8_t user2_buf[64];
  apx_es_file_t f_def1;
  apx_es_file_t f_def2;
  apx_es_file_t f_out1;
  apx_es_file_t f_out2;
  apx_es_file_t f_cout1;
  apx_es_file_t f_cout2;
  apx_es_file_t f_user1;
  apx_es_file_t f_user2;
  apx_es_file_map_t map;

  apx_es_file_map_create(&map, false);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_const(&f_def1, "NodeA.apx", def1, sizeof(def1)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_const(&f_def2, "NodeB.apx", def2, sizeof(def2)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_out1, "NodeA.out", out1_buf, sizeof(out1_buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_out2, "NodeB.out", out2_buf, sizeof(out2_buf)));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_cout1, "NodeA.cout", cout1_buf, sizeof(cout1_buf)));
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_cout2, "NodeB.cout", cout2_buf, sizeof(cout2_buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_user1, "Log1.bin", user1_buf, sizeof(user1_buf)));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_local_ram(&f_user2, "Log2.bin", user2_buf, sizeof(user2_buf)));

  /* Insert out of address order to verify sorted array invariant */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_user1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_def1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_cout1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_out1));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_out2));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_def2));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_cout2));
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f_user2));

  CuAssertUIntEquals(tc, 8u, apx_es_file_map_length(&map));
  CuAssertUIntEquals(tc, APX_PORT_DATA_ADDRESS_START, f_out1.info.address);
  CuAssertUIntEquals(tc, APX_PORT_DATA_ADDRESS_START + APX_PORT_DATA_ADDRESS_ALIGNMENT, f_out2.info.address);
  CuAssertUIntEquals(tc, APX_DEFINITION_ADDRESS_START, f_def1.info.address);
  CuAssertUIntEquals(tc, APX_DEFINITION_ADDRESS_START + APX_DEFINITION_ADDRESS_ALIGNMENT, f_def2.info.address);
  CuAssertUIntEquals(tc, APX_PORT_COUNT_ADDRESS_START, f_cout1.info.address);
  CuAssertUIntEquals(tc, APX_PORT_COUNT_ADDRESS_START + APX_PORT_COUNT_ADDRESS_ALIGNMENT, f_cout2.info.address);
  CuAssertUIntEquals(tc, APX_USER_DEFINED_ADDRESS_START, f_user1.info.address);
  CuAssertUIntEquals(tc, APX_USER_DEFINED_ADDRESS_START + APX_USER_DEFINED_ADDRESS_ALIGNMENT, f_user2.info.address);

  /* Verify sorted ascending order */
  CuAssertPtrEquals(tc, &f_out1, apx_es_file_map_get(&map, 0u));
  CuAssertPtrEquals(tc, &f_out2, apx_es_file_map_get(&map, 1u));
  CuAssertPtrEquals(tc, &f_def1, apx_es_file_map_get(&map, 2u));
  CuAssertPtrEquals(tc, &f_def2, apx_es_file_map_get(&map, 3u));
  CuAssertPtrEquals(tc, &f_cout1, apx_es_file_map_get(&map, 4u));
  CuAssertPtrEquals(tc, &f_cout2, apx_es_file_map_get(&map, 5u));
  CuAssertPtrEquals(tc, &f_user1, apx_es_file_map_get(&map, 6u));
  CuAssertPtrEquals(tc, &f_user2, apx_es_file_map_get(&map, 7u));

  /* Lookup by address (including interior offsets and repeated cache hits) */
  CuAssertPtrEquals(tc, &f_out1, apx_es_file_map_find_by_address(&map, 0u));
  CuAssertPtrEquals(tc, &f_out1, apx_es_file_map_find_by_address(&map, 31u));
  CuAssertPtrEquals(tc, NULL, apx_es_file_map_find_by_address(&map, 32u));
  CuAssertPtrEquals(tc, &f_out2, apx_es_file_map_find_by_address(&map, 0x400u + 1199u));
  CuAssertPtrEquals(tc, &f_cout2, apx_es_file_map_find_by_address(&map, 0x8000405u));
  CuAssertPtrEquals(tc, &f_def2, apx_es_file_map_find_by_name(&map, "NodeB.apx"));
  CuAssertPtrEquals(tc, &f_def2, apx_es_file_map_find_by_name(&map, "NodeB.apx")); /* cache hit */
  CuAssertPtrEquals(tc, NULL, apx_es_file_map_find_by_name(&map, "Missing.apx"));
}

static void test_overlap_duplicate_and_capacity_errors(CuTest *tc)
{
  uint8_t buf[16];
  apx_es_file_t f1;
  apx_es_file_t f2;
  apx_es_file_t dup;
  apx_es_file_t bad_addr;
  apx_es_file_t pool[APX_ES_MAX_FILES + 1u];
  apx_es_file_map_t map;
  uint16_t i;

  apx_es_file_map_create(&map, true);

  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_remote(&f1, "A.in", buf, 16u, sizeof(buf)));
  f1.info.address = 0x100u;
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &f1));
  CuAssertUIntEquals(tc, 0x100u | RMF_REMOTE_ADDRESS_BIT, f1.info.address);

  /* Duplicate name rejected */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_remote(&dup, "A.in", buf, 16u, sizeof(buf)));
  dup.info.address = 0x200u;
  CuAssertIntEquals(tc, APX_FILE_ALREADY_EXISTS_ERROR, apx_es_file_map_insert(&map, &dup));

  /* Overlapping explicit range rejected */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_remote(&f2, "B.in", buf, 16u, sizeof(buf)));
  f2.info.address = 0x108u;
  CuAssertIntEquals(tc, APX_INVALID_ADDRESS_ERROR, apx_es_file_map_insert(&map, &f2));

  /* Overlapping command area rejected */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_remote(&bad_addr, "Cmd.in", buf, 16u, sizeof(buf)));
  bad_addr.info.address = RMF_CMD_AREA_START_ADDRESS - 4u;
  CuAssertIntEquals(tc, APX_INVALID_ADDRESS_ERROR, apx_es_file_map_insert(&map, &bad_addr));

  /* Remove and re-check */
  CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_remove(&map, &f1));
  CuAssertUIntEquals(tc, 0u, apx_es_file_map_length(&map));
  CuAssertIntEquals(tc, APX_NOT_FOUND_ERROR, apx_es_file_map_remove(&map, &f1));

  /* Fill up to APX_ES_MAX_FILES, then verify APX_BUFFER_FULL_ERROR */
  apx_es_file_map_clear(&map);
  for (i = 0u; i < APX_ES_MAX_FILES; i++)
  {
    char name[32];
    sprintf(name, "File%u.in", (unsigned)i);
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_create_remote(&pool[i], name, buf, 4u, sizeof(buf)));
    CuAssertIntEquals(tc, APX_NO_ERROR, apx_es_file_map_insert(&map, &pool[i]));
  }
  CuAssertIntEquals(
    tc, APX_NO_ERROR, apx_es_file_create_remote(&pool[APX_ES_MAX_FILES], "Overflow.in", buf, 4u, sizeof(buf)));
  CuAssertIntEquals(tc, APX_BUFFER_FULL_ERROR, apx_es_file_map_insert(&map, &pool[APX_ES_MAX_FILES]));
}

CuSuite *testsuite_es_file_map(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_auto_assign_all_apx13_regions);
  SUITE_ADD_TEST(suite, test_overlap_duplicate_and_capacity_errors);
  return suite;
}
