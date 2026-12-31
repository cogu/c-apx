/*****************************************************************************
 * \file      testsuite_es_rmf_codec.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Unit tests for zero-heap apx_es RMFP 1.0/1.1 wire codec
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include "apx_es/rmf_codec.h"
#include <string.h>

static void test_address_encode_decode(CuTest *tc)
{
  uint8_t buf[8];
  uint32_t addr = 0u;
  bool more = false;

  /* 16-bit low address without more_bit */
  CuAssertUIntEquals(tc, 2u, apx_es_rmf_address_encoded_size(0x0000u));
  CuAssertUIntEquals(tc, 2u, apx_es_rmf_address_encode(buf, sizeof(buf), 0x1234u, false));
  CuAssertUIntEquals(tc, 0x12u, buf[0]);
  CuAssertUIntEquals(tc, 0x34u, buf[1]);
  CuAssertUIntEquals(tc, 2u, apx_es_rmf_address_decode(buf, buf + 2, &addr, &more));
  CuAssertUIntEquals(tc, 0x1234u, addr);
  CuAssertFalse(tc, more);

  /* 16-bit max low address with more_bit */
  CuAssertUIntEquals(tc, 2u, apx_es_rmf_address_encode(buf, sizeof(buf), RMF_LOW_ADDR_MAX, true));
  CuAssertUIntEquals(tc, 2u, apx_es_rmf_address_decode(buf, buf + 2, &addr, &more));
  CuAssertUIntEquals(tc, RMF_LOW_ADDR_MAX, addr);
  CuAssertTrue(tc, more);

  /* 32-bit high address boundary (0x4000) without more_bit */
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_address_encoded_size(RMF_HIGH_ADDR_MIN));
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_address_encode(buf, sizeof(buf), RMF_HIGH_ADDR_MIN, false));
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_address_decode(buf, buf + 4, &addr, &more));
  CuAssertUIntEquals(tc, RMF_HIGH_ADDR_MIN, addr);
  CuAssertFalse(tc, more);

  /* 32-bit command area address with more_bit */
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_address_encode(buf, sizeof(buf), RMF_CMD_AREA_START_ADDRESS, true));
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_address_decode(buf, buf + 4, &addr, &more));
  CuAssertUIntEquals(tc, RMF_CMD_AREA_START_ADDRESS, addr);
  CuAssertTrue(tc, more);

  /* Invalid inputs & truncated buffers */
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_address_encode(buf, sizeof(buf), RMF_HIGH_ADDR_MAX + 1u, false));
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_address_encode(buf, 1u, 0x10u, false));
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_address_encode(buf, 3u, RMF_HIGH_ADDR_MIN, false));
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_address_decode(buf, buf + 3, &addr, &more));
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_address_decode(buf, buf, &addr, &more));
}

static void test_simple_commands(CuTest *tc)
{
  uint8_t buf[64];
  uint32_t val = 0u;
  apx_size_t n;
  apx_es_rmf_nack_t nack;

  /* ACK */
  n = apx_es_rmf_encode_ack(buf, sizeof(buf));
  CuAssertUIntEquals(tc, 4u, n);
  CuAssertUIntEquals(tc, 4u, apx_es_rmf_decode_cmd_type(buf, buf + n, &val));
  CuAssertUIntEquals(tc, RMF_CMD_ACK_MSG, val);

  /* OPEN / CLOSE / REVOKE */
  n = apx_es_rmf_encode_open_file(buf, sizeof(buf), 0x4000000u);
  CuAssertUIntEquals(tc, 8u, n);
  CuAssertUIntEquals(tc, 8u, apx_es_rmf_decode_open_file(buf, buf + n, &val));
  CuAssertUIntEquals(tc, 0x4000000u, val);
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_decode_close_file(buf, buf + n, &val));

  n = apx_es_rmf_encode_close_file(buf, sizeof(buf), 0x8000000u);
  CuAssertUIntEquals(tc, 8u, n);
  CuAssertUIntEquals(tc, 8u, apx_es_rmf_decode_close_file(buf, buf + n, &val));
  CuAssertUIntEquals(tc, 0x8000000u, val);

  n = apx_es_rmf_encode_revoke_file(buf, sizeof(buf), 0x400u);
  CuAssertUIntEquals(tc, 8u, n);
  CuAssertUIntEquals(tc, 8u, apx_es_rmf_decode_revoke_file(buf, buf + n, &val));
  CuAssertUIntEquals(tc, 0x400u, val);

  /* HEADER ACCEPTED */
  n = apx_es_rmf_encode_header_accepted(buf, sizeof(buf), 42u);
  CuAssertUIntEquals(tc, 8u, n);
  CuAssertUIntEquals(tc, 8u, apx_es_rmf_decode_header_accepted(buf, buf + n, &val));
  CuAssertUIntEquals(tc, 42u, val);

  /* NACK with name */
  n = apx_es_rmf_encode_nack(buf, sizeof(buf), (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, "Sensor.apx");
  CuAssertUIntEquals(tc, 8u + 10u + 1u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_nack(buf, buf + n, &nack));
  CuAssertUIntEquals(tc, (uint32_t)APX_SIGNATURE_VERIFICATION_ERROR, nack.error_code);
  CuAssertStrEquals(tc, "Sensor.apx", nack.name);

  /* NACK without name */
  n = apx_es_rmf_encode_nack(buf, sizeof(buf), (uint32_t)APX_SIGNATURE_MISSING_ERROR, NULL);
  CuAssertUIntEquals(tc, 9u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_nack(buf, buf + n, &nack));
  CuAssertUIntEquals(tc, (uint32_t)APX_SIGNATURE_MISSING_ERROR, nack.error_code);
  CuAssertStrEquals(tc, "", nack.name);
}

static void test_publish_all_four_variants(CuTest *tc)
{
  uint8_t buf[256];
  apx_es_rmf_file_info_t in_info;
  apx_es_rmf_file_info_t out_info;
  apx_error_t err = APX_NO_ERROR;
  apx_size_t n;
  uint32_t i;

  /* 1. Plain PUBLISH_FILE with SHA-256 */
  apx_es_rmf_file_info_init(&in_info);
  in_info.address = APX_DEFINITION_ADDRESS_START;
  in_info.size = 512u;
  in_info.rmf_file_type = RMF_FILE_TYPE_FIXED;
  in_info.digest_type = RMF_DIGEST_TYPE_SHA256;
  for (i = 0u; i < RMF_SHA256_SIZE; i++)
  {
    in_info.digest_data[i] = (uint8_t)(i + 1u);
  }
  strcpy(in_info.name, "PlainNode.apx");

  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &in_info);
  CuAssertUIntEquals(tc, RMF_FILE_INFO_HEADER_SIZE + strlen("PlainNode.apx") + 1u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_publish_file(buf, buf + n, &out_info, &err));
  CuAssertIntEquals(tc, APX_NO_ERROR, err);
  CuAssertUIntEquals(tc, in_info.address, out_info.address);
  CuAssertUIntEquals(tc, in_info.size, out_info.size);
  CuAssertUIntEquals(tc, RMF_DIGEST_TYPE_SHA256, out_info.digest_type);
  CuAssertUIntEquals(tc, RMF_SIGNATURE_TYPE_NONE, out_info.signature_type);
  CuAssertUIntEquals(tc, RMF_COMPRESSION_TYPE_NONE, out_info.compression_type);
  CuAssertIntEquals(tc, 0, memcmp(in_info.digest_data, out_info.digest_data, RMF_SHA256_SIZE));
  CuAssertStrEquals(tc, "PlainNode.apx", out_info.name);

  /* 2. PUBLISH_SIGNED_FILE */
  apx_es_rmf_file_info_init(&in_info);
  in_info.address = APX_DEFINITION_ADDRESS_START;
  in_info.size = 640u;
  in_info.digest_type = RMF_DIGEST_TYPE_SHA256;
  in_info.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
  for (i = 0u; i < RMF_SHA256_SIZE; i++)
  {
    in_info.digest_data[i] = (uint8_t)(0xA0u + i);
  }
  for (i = 0u; i < RMF_SIGNATURE_SIZE_ECDSA_P256; i++)
  {
    in_info.signature_data[i] = (uint8_t)(0x30u + i);
  }
  strcpy(in_info.name, "SignedNode.apx");

  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &in_info);
  CuAssertUIntEquals(tc, RMF_SIGNED_FILE_INFO_HEADER_SIZE + strlen("SignedNode.apx") + 1u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_publish_file(buf, buf + n, &out_info, &err));
  CuAssertIntEquals(tc, APX_NO_ERROR, err);
  CuAssertUIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, out_info.signature_type);
  CuAssertUIntEquals(tc, RMF_DIGEST_TYPE_SHA256, out_info.digest_type);
  CuAssertIntEquals(tc, 0, memcmp(in_info.digest_data, out_info.digest_data, RMF_SHA256_SIZE));
  CuAssertIntEquals(tc, 0, memcmp(in_info.signature_data, out_info.signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256));
  CuAssertStrEquals(tc, "SignedNode.apx", out_info.name);

  /* 3. PUBLISH_COMPRESSED_FILE */
  apx_es_rmf_file_info_init(&in_info);
  in_info.address = APX_DEFINITION_ADDRESS_START;
  in_info.size = 210u;
  in_info.uncompressed_size = 900u;
  in_info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
  in_info.digest_type = RMF_DIGEST_TYPE_SHA256;
  memset(in_info.digest_data, 0x5Au, RMF_SHA256_SIZE);
  strcpy(in_info.name, "CompNode.apx");

  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &in_info);
  CuAssertUIntEquals(tc, RMF_PUBLISH_COMPRESSED_FILE_HEADER_SIZE + strlen("CompNode.apx") + 1u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_publish_file(buf, buf + n, &out_info, &err));
  CuAssertIntEquals(tc, APX_NO_ERROR, err);
  CuAssertUIntEquals(tc, 210u, out_info.size);
  CuAssertUIntEquals(tc, 900u, out_info.uncompressed_size);
  CuAssertUIntEquals(tc, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, out_info.compression_type);
  CuAssertUIntEquals(tc, RMF_DIGEST_TYPE_SHA256, out_info.digest_type);
  CuAssertIntEquals(tc, 0, memcmp(in_info.digest_data, out_info.digest_data, RMF_SHA256_SIZE));
  CuAssertStrEquals(tc, "CompNode.apx", out_info.name);

  /* 4. PUBLISH_SIGNED_COMPRESSED_FILE */
  apx_es_rmf_file_info_init(&in_info);
  in_info.address = APX_DEFINITION_ADDRESS_START;
  in_info.size = 180u;
  in_info.uncompressed_size = 1200u;
  in_info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
  in_info.digest_type = RMF_DIGEST_TYPE_SHA256;
  in_info.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
  memset(in_info.digest_data, 0x77u, RMF_SHA256_SIZE);
  memset(in_info.signature_data, 0x99u, RMF_SIGNATURE_SIZE_ECDSA_P256);
  strcpy(in_info.name, "SignedComp.apx");

  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &in_info);
  CuAssertUIntEquals(tc, RMF_PUBLISH_SIGNED_COMPRESSED_FILE_HEADER_SIZE + strlen("SignedComp.apx") + 1u, n);
  CuAssertUIntEquals(tc, n, apx_es_rmf_decode_publish_file(buf, buf + n, &out_info, &err));
  CuAssertIntEquals(tc, APX_NO_ERROR, err);
  CuAssertUIntEquals(tc, 180u, out_info.size);
  CuAssertUIntEquals(tc, 1200u, out_info.uncompressed_size);
  CuAssertUIntEquals(tc, RMF_COMPRESSION_TYPE_ZLIB_DEFLATE, out_info.compression_type);
  CuAssertUIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, out_info.signature_type);
  CuAssertUIntEquals(tc, RMF_DIGEST_TYPE_SHA256, out_info.digest_type);
  CuAssertIntEquals(tc, 0, memcmp(in_info.digest_data, out_info.digest_data, RMF_SHA256_SIZE));
  CuAssertIntEquals(tc, 0, memcmp(in_info.signature_data, out_info.signature_data, RMF_SIGNATURE_SIZE_ECDSA_P256));
  CuAssertStrEquals(tc, "SignedComp.apx", out_info.name);
}

static void test_malformed_publish_rejected(CuTest *tc)
{
  uint8_t buf[256];
  apx_es_rmf_file_info_t info;
  apx_error_t err = APX_NO_ERROR;
  apx_size_t n;

  /* Truncated buffer */
  memset(buf, 0, sizeof(buf));
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_decode_publish_file(buf, buf + 10u, &info, &err));
  CuAssertTrue(tc, err != APX_NO_ERROR);

  /* Reserved field non-zero in compressed publish */
  apx_es_rmf_file_info_init(&info);
  info.address = APX_DEFINITION_ADDRESS_START;
  info.size = 100u;
  info.uncompressed_size = 300u;
  info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
  strcpy(info.name, "BadRes.apx");
  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &info);
  CuAssertTrue(tc, n > 0u);
  buf[22] = 1u; /* corrupt reserved uint16 */
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_decode_publish_file(buf, buf + n, &info, &err));
  CuAssertIntEquals(tc, APX_INVALID_ARGUMENT_ERROR, err);

  /* Non-printable byte in name */
  apx_es_rmf_file_info_init(&info);
  info.address = 0u;
  info.size = 8u;
  strcpy(info.name, "BadName.out");
  n = apx_es_rmf_encode_publish_file(buf, sizeof(buf), &info);
  CuAssertTrue(tc, n > 0u);
  buf[RMF_FILE_INFO_HEADER_SIZE + 2u] = 0x07u;
  CuAssertUIntEquals(tc, 0u, apx_es_rmf_decode_publish_file(buf, buf + n, &info, &err));
  CuAssertIntEquals(tc, APX_INVALID_NAME_ERROR, err);
}

CuSuite *testsuite_es_rmf_codec(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_address_encode_decode);
  SUITE_ADD_TEST(suite, test_simple_commands);
  SUITE_ADD_TEST(suite, test_publish_all_four_variants);
  SUITE_ADD_TEST(suite, test_malformed_publish_rejected);
  return suite;
}
