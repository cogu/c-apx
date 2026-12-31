/*****************************************************************************
 * \file      testsuite_es_rmf_parity.c
 * \author    Conny Gustafsson
 * \date      2026-12-31
 * \brief     Bidirectional wire-parity tests between apx_es and apx_core RMFP
 *
 * Copyright (c) 2026 Conny Gustafsson
 * SPDX-License-Identifier: MIT
 * See LICENSE in project root for full license terms.
 ******************************************************************************/
#include "CuTest.h"
#include "apx/file_info.h"
#include "apx/remotefile.h"
#include "apx_es/rmf_codec.h"
#include <string.h>

static void test_parity_addresses_and_ctrl_cmds(CuTest *tc)
{
  uint8_t es_buf[64];
  uint8_t core_buf[64];
  uint32_t const test_addrs[] = {0u, 1u, 0x3FFFu, 0x4000u, 0x4000000u, 0x8000000u, RMF_CMD_AREA_START_ADDRESS};
  size_t i;

  for (i = 0u; i < (sizeof(test_addrs) / sizeof(test_addrs[0])); i++)
  {
    int m;
    for (m = 0; m < 2; m++)
    {
      bool const more = (m != 0);
      apx_size_t const es_len = apx_es_rmf_address_encode(es_buf, sizeof(es_buf), test_addrs[i], more);
      apx_size_t const core_len = rmf_address_encode(core_buf, sizeof(core_buf), test_addrs[i], more);
      uint32_t dec_addr = 0u;
      bool dec_more = false;

      CuAssertUIntEquals(tc, core_len, es_len);
      CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, es_len));

      CuAssertUIntEquals(tc, core_len, rmf_address_decode(es_buf, es_buf + es_len, &dec_addr, &dec_more));
      CuAssertUIntEquals(tc, test_addrs[i], dec_addr);
      CuAssertIntEquals(tc, more ? 1 : 0, dec_more ? 1 : 0);

      CuAssertUIntEquals(tc, es_len, apx_es_rmf_address_decode(core_buf, core_buf + core_len, &dec_addr, &dec_more));
      CuAssertUIntEquals(tc, test_addrs[i], dec_addr);
      CuAssertIntEquals(tc, more ? 1 : 0, dec_more ? 1 : 0);
    }
  }

  /* ACK */
  CuAssertUIntEquals(
    tc, rmf_encode_acknowledge_cmd(core_buf, sizeof(core_buf)), apx_es_rmf_encode_ack(es_buf, sizeof(es_buf)));
  CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, 4u));

  /* OPEN / CLOSE / REVOKE */
  CuAssertUIntEquals(tc, rmf_encode_open_file_cmd(core_buf, sizeof(core_buf), 0x4000000u),
    apx_es_rmf_encode_open_file(es_buf, sizeof(es_buf), 0x4000000u));
  CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, 8u));

  CuAssertUIntEquals(tc, rmf_encode_close_file_cmd(core_buf, sizeof(core_buf), 0x8000400u),
    apx_es_rmf_encode_close_file(es_buf, sizeof(es_buf), 0x8000400u));
  CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, 8u));

  CuAssertUIntEquals(tc, rmf_encode_revoke_file_cmd(core_buf, sizeof(core_buf), 0x400u),
    apx_es_rmf_encode_revoke_file(es_buf, sizeof(es_buf), 0x400u));
  CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, 8u));

  /* ACCEPT_HEADER */
  CuAssertUIntEquals(tc, rmf_encode_header_accepted(core_buf, sizeof(core_buf), 0x12345678u),
    apx_es_rmf_encode_header_accepted(es_buf, sizeof(es_buf), 0x12345678u));
  CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, 8u));

  /* NACK */
  {
    apx_size_t const core_len =
      rmf_encode_nack_cmd(core_buf, sizeof(core_buf), (uint32_t)APX_CHECKSUM_ERROR, "TestNode.apx");
    apx_size_t const es_len =
      apx_es_rmf_encode_nack(es_buf, sizeof(es_buf), (uint32_t)APX_CHECKSUM_ERROR, "TestNode.apx");
    apx_es_rmf_nack_t es_nack;
    uint32_t core_err = 0u;
    char const *core_name = NULL;

    CuAssertUIntEquals(tc, core_len, es_len);
    CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, core_len));

    CuAssertUIntEquals(tc, core_len, apx_es_rmf_decode_nack(core_buf, core_buf + core_len, &es_nack));
    CuAssertUIntEquals(tc, (uint32_t)APX_CHECKSUM_ERROR, es_nack.error_code);
    CuAssertStrEquals(tc, "TestNode.apx", es_nack.name);

    CuAssertUIntEquals(tc, es_len, rmf_decode_nack_cmd(es_buf, es_buf + es_len, &core_err, &core_name));
    CuAssertUIntEquals(tc, (uint32_t)APX_CHECKSUM_ERROR, core_err);
    CuAssertStrEquals(tc, "TestNode.apx", core_name);
  }
}

static void test_parity_publish_plain_and_signed(CuTest *tc)
{
  uint8_t es_buf[256];
  uint8_t core_buf[256];
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t sig[RMF_SIGNATURE_SIZE_ECDSA_P256];
  uint32_t i;

  for (i = 0u; i < RMF_SHA256_SIZE; i++)
  {
    digest[i] = (uint8_t)(0x10u + i);
  }
  for (i = 0u; i < RMF_SIGNATURE_SIZE_ECDSA_P256; i++)
  {
    sig[i] = (uint8_t)(0x80u + i);
  }

  /* Plain PUBLISH_FILE with SHA-256 */
  {
    rmf_file_info_t core_info;
    rmf_file_info_t *core_decoded;
    apx_es_rmf_file_info_t es_info;
    apx_es_rmf_file_info_t es_decoded;
    apx_size_t core_len;
    apx_size_t es_len;
    apx_error_t err = APX_NO_ERROR;

    rmf_file_info_create(&core_info, APX_DEFINITION_ADDRESS_START, 256u, "Sensor.apx", RMF_FILE_TYPE_FIXED,
      RMF_DIGEST_TYPE_SHA256, digest);

    apx_es_rmf_file_info_init(&es_info);
    es_info.address = APX_DEFINITION_ADDRESS_START;
    es_info.size = 256u;
    es_info.rmf_file_type = RMF_FILE_TYPE_FIXED;
    es_info.digest_type = RMF_DIGEST_TYPE_SHA256;
    memcpy(es_info.digest_data, digest, RMF_SHA256_SIZE);
    strcpy(es_info.name, "Sensor.apx");

    core_len = rmf_encode_publish_file_cmd(core_buf, sizeof(core_buf), &core_info);
    es_len = apx_es_rmf_encode_publish_file(es_buf, sizeof(es_buf), &es_info);
    CuAssertUIntEquals(tc, core_len, es_len);
    CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, core_len));

    /* Cross-decode: apx_core decodes apx_es bytes, apx_es decodes apx_core bytes */
    core_decoded = rmf_file_info_make_empty();
    CuAssertPtrNotNull(tc, core_decoded);
    CuAssertTrue(tc, rmf_decode_publish_file_cmd(es_buf, es_len, core_decoded) > 0u);
    CuAssertStrEquals(tc, "Sensor.apx", rmf_file_info_name(core_decoded));
    CuAssertUIntEquals(tc, 256u, rmf_file_info_size(core_decoded));

    CuAssertUIntEquals(tc, core_len, apx_es_rmf_decode_publish_file(core_buf, core_buf + core_len, &es_decoded, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "Sensor.apx", es_decoded.name);
    CuAssertUIntEquals(tc, 256u, es_decoded.size);
    CuAssertIntEquals(tc, 0, memcmp(es_decoded.digest_data, digest, RMF_SHA256_SIZE));

    rmf_file_info_delete(core_decoded);
    rmf_file_info_destroy(&core_info);
  }

  /* Signed PUBLISH_SIGNED_FILE */
  {
    rmf_file_info_t core_info;
    rmf_file_info_t *core_decoded;
    apx_es_rmf_file_info_t es_info;
    apx_es_rmf_file_info_t es_decoded;
    apx_size_t core_len;
    apx_size_t es_len;
    apx_error_t err = APX_NO_ERROR;

    rmf_file_info_create(&core_info, APX_DEFINITION_ADDRESS_START, 320u, "Signed.apx", RMF_FILE_TYPE_FIXED,
      RMF_DIGEST_TYPE_SHA256, digest);
    rmf_file_info_set_signature(&core_info, RMF_SIGNATURE_TYPE_ECDSA_P256, sig);

    apx_es_rmf_file_info_init(&es_info);
    es_info.address = APX_DEFINITION_ADDRESS_START;
    es_info.size = 320u;
    es_info.rmf_file_type = RMF_FILE_TYPE_FIXED;
    es_info.digest_type = RMF_DIGEST_TYPE_SHA256;
    es_info.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
    memcpy(es_info.digest_data, digest, RMF_SHA256_SIZE);
    memcpy(es_info.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256);
    strcpy(es_info.name, "Signed.apx");

    core_len = rmf_encode_publish_signed_file_cmd(core_buf, sizeof(core_buf), &core_info);
    es_len = apx_es_rmf_encode_publish_file(es_buf, sizeof(es_buf), &es_info);
    CuAssertUIntEquals(tc, core_len, es_len);
    CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, core_len));

    core_decoded = rmf_file_info_make_empty();
    CuAssertPtrNotNull(tc, core_decoded);
    CuAssertTrue(tc, rmf_decode_publish_signed_file_cmd(es_buf, es_len, core_decoded) > 0u);
    CuAssertStrEquals(tc, "Signed.apx", rmf_file_info_name(core_decoded));
    CuAssertUIntEquals(tc, RMF_SIGNATURE_TYPE_ECDSA_P256, rmf_file_info_signature_type(core_decoded));

    CuAssertUIntEquals(tc, core_len, apx_es_rmf_decode_publish_file(core_buf, core_buf + core_len, &es_decoded, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "Signed.apx", es_decoded.name);
    CuAssertIntEquals(tc, 0, memcmp(es_decoded.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256));

    rmf_file_info_delete(core_decoded);
    rmf_file_info_destroy(&core_info);
  }
}

static void test_parity_publish_compressed_and_signed_compressed(CuTest *tc)
{
  uint8_t es_buf[256];
  uint8_t core_buf[256];
  uint8_t digest[RMF_SHA256_SIZE];
  uint8_t sig[RMF_SIGNATURE_SIZE_ECDSA_P256];
  apx_error_t err = APX_NO_ERROR;
  uint32_t i;

  for (i = 0u; i < RMF_SHA256_SIZE; i++)
  {
    digest[i] = (uint8_t)(0x40u + i);
  }
  for (i = 0u; i < RMF_SIGNATURE_SIZE_ECDSA_P256; i++)
  {
    sig[i] = (uint8_t)(0xC0u + i);
  }

  /* PUBLISH_COMPRESSED_FILE */
  {
    rmf_publish_compressed_file_cmd_t core_cmd;
    rmf_publish_compressed_file_cmd_t core_dec;
    apx_es_rmf_file_info_t es_info;
    apx_es_rmf_file_info_t es_dec;
    apx_size_t core_len;
    apx_size_t es_len;

    memset(&core_cmd, 0, sizeof(core_cmd));
    core_cmd.start_address = APX_DEFINITION_ADDRESS_START;
    core_cmd.uncompressed_size = 1024u;
    core_cmd.compressed_size = 240u;
    core_cmd.file_type = RMF_FILE_TYPE_FIXED;
    core_cmd.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    core_cmd.digest_type = RMF_DIGEST_TYPE_SHA256;
    memcpy(core_cmd.digest_data, digest, RMF_SHA256_SIZE);
    core_cmd.name = "Comp.apx";

    apx_es_rmf_file_info_init(&es_info);
    es_info.address = APX_DEFINITION_ADDRESS_START;
    es_info.uncompressed_size = 1024u;
    es_info.size = 240u;
    es_info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    es_info.digest_type = RMF_DIGEST_TYPE_SHA256;
    memcpy(es_info.digest_data, digest, RMF_SHA256_SIZE);
    strcpy(es_info.name, "Comp.apx");

    core_len = rmf_encode_publish_compressed_file_cmd(core_buf, sizeof(core_buf), &core_cmd);
    es_len = apx_es_rmf_encode_publish_file(es_buf, sizeof(es_buf), &es_info);
    CuAssertUIntEquals(tc, core_len, es_len);
    CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, core_len));

    CuAssertUIntEquals(tc, es_len, rmf_decode_publish_compressed_file_cmd(es_buf, es_buf + es_len, &core_dec, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "Comp.apx", core_dec.name);
    CuAssertUIntEquals(tc, 1024u, core_dec.uncompressed_size);
    CuAssertUIntEquals(tc, 240u, core_dec.compressed_size);

    CuAssertUIntEquals(tc, core_len, apx_es_rmf_decode_publish_file(core_buf, core_buf + core_len, &es_dec, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "Comp.apx", es_dec.name);
    CuAssertUIntEquals(tc, 1024u, es_dec.uncompressed_size);
    CuAssertUIntEquals(tc, 240u, es_dec.size);
  }

  /* PUBLISH_SIGNED_COMPRESSED_FILE */
  {
    rmf_publish_signed_compressed_file_cmd_t core_cmd;
    rmf_publish_signed_compressed_file_cmd_t core_dec;
    apx_es_rmf_file_info_t es_info;
    apx_es_rmf_file_info_t es_dec;
    apx_size_t core_len;
    apx_size_t es_len;

    memset(&core_cmd, 0, sizeof(core_cmd));
    core_cmd.start_address = APX_DEFINITION_ADDRESS_START;
    core_cmd.uncompressed_size = 2048u;
    core_cmd.compressed_size = 412u;
    core_cmd.file_type = RMF_FILE_TYPE_FIXED;
    core_cmd.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    core_cmd.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
    memcpy(core_cmd.digest_data, digest, RMF_SHA256_SIZE);
    memcpy(core_cmd.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256);
    core_cmd.name = "SignedComp.apx";

    apx_es_rmf_file_info_init(&es_info);
    es_info.address = APX_DEFINITION_ADDRESS_START;
    es_info.uncompressed_size = 2048u;
    es_info.size = 412u;
    es_info.compression_type = RMF_COMPRESSION_TYPE_ZLIB_DEFLATE;
    es_info.digest_type = RMF_DIGEST_TYPE_SHA256;
    es_info.signature_type = RMF_SIGNATURE_TYPE_ECDSA_P256;
    memcpy(es_info.digest_data, digest, RMF_SHA256_SIZE);
    memcpy(es_info.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256);
    strcpy(es_info.name, "SignedComp.apx");

    core_len = rmf_encode_publish_signed_compressed_file_cmd(core_buf, sizeof(core_buf), &core_cmd);
    es_len = apx_es_rmf_encode_publish_file(es_buf, sizeof(es_buf), &es_info);
    CuAssertUIntEquals(tc, core_len, es_len);
    CuAssertIntEquals(tc, 0, memcmp(es_buf, core_buf, core_len));

    CuAssertUIntEquals(
      tc, es_len, rmf_decode_publish_signed_compressed_file_cmd(es_buf, es_buf + es_len, &core_dec, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "SignedComp.apx", core_dec.name);
    CuAssertUIntEquals(tc, 2048u, core_dec.uncompressed_size);
    CuAssertUIntEquals(tc, 412u, core_dec.compressed_size);
    CuAssertIntEquals(tc, 0, memcmp(core_dec.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256));

    CuAssertUIntEquals(tc, core_len, apx_es_rmf_decode_publish_file(core_buf, core_buf + core_len, &es_dec, &err));
    CuAssertIntEquals(tc, APX_NO_ERROR, err);
    CuAssertStrEquals(tc, "SignedComp.apx", es_dec.name);
    CuAssertUIntEquals(tc, 2048u, es_dec.uncompressed_size);
    CuAssertUIntEquals(tc, 412u, es_dec.size);
    CuAssertIntEquals(tc, 0, memcmp(es_dec.signature_data, sig, RMF_SIGNATURE_SIZE_ECDSA_P256));
  }
}

CuSuite *testsuite_es_rmf_parity(void)
{
  CuSuite *suite = CuSuiteNew();
  SUITE_ADD_TEST(suite, test_parity_addresses_and_ctrl_cmds);
  SUITE_ADD_TEST(suite, test_parity_publish_plain_and_signed);
  SUITE_ADD_TEST(suite, test_parity_publish_compressed_and_signed_compressed);
  return suite;
}
