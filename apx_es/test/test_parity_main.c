/*****************************************************************************
 * \file      test_parity_main.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Wire-parity test runner comparing apx_es against apx_core
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include <stdio.h>

CuSuite *testsuite_es_rmf_parity(void);

int main(void)
{
  int fail_count;
  CuString *output = CuStringNew();
  CuSuite *suite = CuSuiteNew();

  CuSuiteAddSuite(suite, testsuite_es_rmf_parity());

  CuSuiteRun(suite);
  CuSuiteSummary(suite, output);
  CuSuiteDetails(suite, output);
  printf("%s\n", output->buffer);
  fail_count = suite->failCount;

  CuSuiteDelete(suite);
  CuStringDelete(output);
  return (fail_count == 0) ? 0 : 1;
}
