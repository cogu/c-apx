/*****************************************************************************
 * \file      test_main.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Unit test runner for standalone zero-heap APX-ES
 *
 * Copyright (c) 2026-2027 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include <stdio.h>

CuSuite *testsuite_es_rmf_codec(void);
CuSuite *testsuite_es_file_map(void);
CuSuite *testsuite_es_file_manager(void);
CuSuite *testsuite_es_node(void);
CuSuite *testsuite_es_client(void);

int main(void)
{
  int fail_count;
  CuString *output = CuStringNew();
  CuSuite *suite = CuSuiteNew();

  CuSuiteAddSuite(suite, testsuite_es_rmf_codec());
  CuSuiteAddSuite(suite, testsuite_es_file_map());
  CuSuiteAddSuite(suite, testsuite_es_file_manager());
  CuSuiteAddSuite(suite, testsuite_es_node());
  CuSuiteAddSuite(suite, testsuite_es_client());

  CuSuiteRun(suite);
  CuSuiteSummary(suite, output);
  CuSuiteDetails(suite, output);
  printf("%s\n", output->buffer);
  fail_count = suite->failCount;

  CuSuiteDelete(suite);
  CuStringDelete(output);
  return (fail_count == 0) ? 0 : 1;
}
