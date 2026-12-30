/*****************************************************************************
 * \file      testsuite_util.c
 * \author    Conny Gustafsson
 * \date      2020-04-22
 * \brief     Unit tests for apx_util
 *
 * Copyright (c) 2020-2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
//////////////////////////////////////////////////////////////////////////////
// INCLUDES
//////////////////////////////////////////////////////////////////////////////
#include "CuTest.h"
#include "apx/util.h"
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
static void test_apx_strerror(CuTest *tc);
static void test_apx_log_level_conversions(CuTest *tc);
static void test_apx_timestamps(CuTest *tc);
static void test_apx_fprint_hex_bytes(CuTest *tc);

//////////////////////////////////////////////////////////////////////////////
// PRIVATE VARIABLES
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS
//////////////////////////////////////////////////////////////////////////////
CuSuite *testsuite_apx_util(void)
{
  CuSuite *suite = CuSuiteNew();

  SUITE_ADD_TEST(suite, test_apx_strerror);
  SUITE_ADD_TEST(suite, test_apx_log_level_conversions);
  SUITE_ADD_TEST(suite, test_apx_timestamps);
  SUITE_ADD_TEST(suite, test_apx_fprint_hex_bytes);

  return suite;
}

//////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS
//////////////////////////////////////////////////////////////////////////////

static void test_apx_strerror(CuTest *tc)
{
  CuAssertStrEquals(tc, "No error", apx_strerror(APX_NO_ERROR));
  CuAssertStrEquals(tc, "No such file or directory", apx_strerror(APX_FILE_NOT_FOUND_ERROR));
  CuAssertStrEquals(tc, "Parse error", apx_strerror(APX_PARSE_ERROR));
  CuAssertStrEquals(tc, "Invalid argument", apx_strerror(APX_INVALID_ARGUMENT_ERROR));
  CuAssertStrEquals(tc, "Out of memory", apx_strerror(APX_MEM_ERROR));
  CuAssertStrEquals(tc, "Not a directory", apx_strerror(APX_NOT_A_DIRECTORY_ERROR));
  CuAssertStrEquals(tc, "Compression error", apx_strerror(APX_COMPRESSION_ERROR));
  CuAssertStrEquals(tc, "Decompression error", apx_strerror(APX_DECOMPRESSION_ERROR));
  CuAssertStrEquals(tc, "Checksum error", apx_strerror(APX_CHECKSUM_ERROR));
  CuAssertStrEquals(tc, "File not complete", apx_strerror(APX_FILE_NOT_COMPLETE_ERROR));
  CuAssertStrEquals(tc, "Unknown error", apx_strerror(9999));
}

static void test_apx_log_level_conversions(CuTest *tc)
{
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_CRITICAL, (int)apx_log_level_from_string("CRITICAL"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_CRITICAL, (int)apx_log_level_from_string("critical"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_ERROR, (int)apx_log_level_from_string("ERROR"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_ERROR, (int)apx_log_level_from_string("error"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)apx_log_level_from_string("WARNING"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)apx_log_level_from_string("warning"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)apx_log_level_from_string("WARN"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_WARNING, (int)apx_log_level_from_string("warn"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_INFO, (int)apx_log_level_from_string("INFO"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_INFO, (int)apx_log_level_from_string("info"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_DEBUG, (int)apx_log_level_from_string("DEBUG"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_DEBUG, (int)apx_log_level_from_string("debug"));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_INVALID, (int)apx_log_level_from_string(NULL));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_INVALID, (int)apx_log_level_from_string(""));
  CuAssertIntEquals(tc, (int)APX_LOG_LEVEL_INVALID, (int)apx_log_level_from_string("UNKNOWN"));

  CuAssertStrEquals(tc, "CRITICAL", apx_log_level_to_string(APX_LOG_LEVEL_CRITICAL));
  CuAssertStrEquals(tc, "ERROR", apx_log_level_to_string(APX_LOG_LEVEL_ERROR));
  CuAssertStrEquals(tc, "WARNING", apx_log_level_to_string(APX_LOG_LEVEL_WARNING));
  CuAssertStrEquals(tc, "INFO", apx_log_level_to_string(APX_LOG_LEVEL_INFO));
  CuAssertStrEquals(tc, "DEBUG", apx_log_level_to_string(APX_LOG_LEVEL_DEBUG));
  CuAssertStrEquals(tc, "UNKNOWN", apx_log_level_to_string(APX_LOG_LEVEL_INVALID));
}

static void test_apx_timestamps(CuTest *tc)
{
  uint64_t const unix_ns1 = apx_get_unix_time_ns();
  uint64_t const ts_ns = apx_get_timestamp_ns();
  uint64_t const unix_ns2 = apx_get_unix_time_ns();

  // Unix epoch nanoseconds in 2024+ is > 1.7e18 ns
  CuAssertTrue(tc, unix_ns1 > 1700000000000000000ULL);
  CuAssertTrue(tc, ts_ns >= unix_ns1);
  CuAssertTrue(tc, unix_ns2 >= ts_ns);

  uint64_t const mono_ns1 = apx_get_monotonic_time_ns();
  uint64_t const mono_ns2 = apx_get_monotonic_time_ns();
  CuAssertTrue(tc, mono_ns1 > 0ULL);
  CuAssertTrue(tc, mono_ns2 >= mono_ns1);
}

static void test_apx_fprint_hex_bytes(CuTest *tc)
{
  char const *tmp_path = "apx_unit_test_hex.tmp";
  uint8_t const bytes[5] = {0x01u, 0xABu, 0xCDu, 0xEFu, 0x05u};

  FILE *fp = fopen(tmp_path, "wb");
  CuAssertPtrNotNull(tc, fp);
  apx_fprint_hex_bytes(fp, 2, bytes, (apx_size_t)sizeof(bytes));
  fclose(fp);

  fp = fopen(tmp_path, "rb");
  CuAssertPtrNotNull(tc, fp);
  char buf[64];
  memset(buf, 0, sizeof(buf));
  size_t const nread = fread(buf, 1u, sizeof(buf) - 1u, fp);
  fclose(fp);
  (void)remove(tmp_path);

  CuAssertTrue(tc, nread > 0u);
  CuAssertStrEquals(tc, "01 AB\nCD EF\n05\n", buf);
}
