// What the NFC reader and its tags say.
#include "support.h"
#include "tests.h"

#include <cstring>

#include "platform/nfc_tag.h"

static void test_nfc_json_printer_and_spool()
{
  NfcScan s;
  TEST_ASSERT_TRUE(parse_nfc_json("{\"protocol\":\"bambuddy\",\"version\":\"1.0\",\"kind\":\"printer\",\"printer_id\":7}", s));
  TEST_ASSERT_EQUAL(NfcKind::Printer, s.kind);
  TEST_ASSERT_EQUAL_INT(7, s.id);

  TEST_ASSERT_TRUE(parse_nfc_json(
      "{\"protocol\":\"openspool\",\"version\":\"1.0\",\"type\":\"PLA\",\"color_hex\":\"#FF7A1A\",\"brand\":\"Bambu Lab\",\"spool_id\":42}",
      s));
  TEST_ASSERT_EQUAL(NfcKind::Spool, s.kind);
  TEST_ASSERT_EQUAL_INT(42, s.id);
  TEST_ASSERT_EQUAL_STRING("PLA", s.type);
  TEST_ASSERT_EQUAL_STRING("Bambu Lab", s.brand);
  TEST_ASSERT_EQUAL_STRING("FF7A1A", s.colorHex);
}

static void test_nfc_json_rejects_missing_id_and_unknown()
{
  NfcScan s;
  TEST_ASSERT_FALSE(parse_nfc_json("{\"protocol\":\"openspool\",\"type\":\"PLA\",\"color_hex\":\"FFAABB\"}", s));
  TEST_ASSERT_FALSE(parse_nfc_json("{\"protocol\":\"bambuddy\",\"kind\":\"printer\"}", s));
  TEST_ASSERT_FALSE(parse_nfc_json("{\"protocol\":\"other\",\"spool_id\":1}", s));
  TEST_ASSERT_FALSE(parse_nfc_json("not json", s));
}

static void test_nfc_ndef_json_record()
{
  const char *json = "{\"protocol\":\"bambuddy\",\"version\":\"1.0\",\"kind\":\"printer\",\"printer_id\":3}";
  uint8_t rec[128];
  size_t n = 0;
  rec[n++] = 0xD2; // MB ME SR TNF=MIME
  rec[n++] = 16;
  rec[n++] = (uint8_t)strlen(json);
  memcpy(rec + n, "application/json", 16);
  n += 16;
  memcpy(rec + n, json, strlen(json));
  n += strlen(json);
  NfcScan s;
  TEST_ASSERT_TRUE(parse_nfc_ndef(rec, n, s));
  TEST_ASSERT_EQUAL(NfcKind::Printer, s.kind);
  TEST_ASSERT_EQUAL_INT(3, s.id);
}

// Answers as a PN532 sends them (UM0701): the command code is the first byte handed on, which is
// what tells one answer from another.
static void test_pn532_answers()
{
  uint8_t out[24];
  const uint8_t sam[] = {0x01, 0x00, 0x00, 0xFF, 0x02, 0xFE, 0xD5, 0x15, 0x16, 0x00};
  TEST_ASSERT_EQUAL_INT(1, pn532_answer(sam, sizeof(sam), out, sizeof(out)));
  TEST_ASSERT_EQUAL_HEX8(0x15, out[0]);

  // One NTAG in the field, with a seven-byte id, and the ACK still in front.
  const uint8_t tag[] = {0x01, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x0F, 0xF1, 0xD5, 0x4B, 0x01, 0x01,
                         0x00, 0x44, 0x00, 0x07, 0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0x80, 0x00, 0x00};
  TEST_ASSERT_EQUAL_INT(14, pn532_answer(tag, sizeof(tag), out, sizeof(out)));
  TEST_ASSERT_EQUAL_HEX8(0x4B, out[0]);
  TEST_ASSERT_EQUAL_INT(1, out[1]);    // tags found
  TEST_ASSERT_EQUAL_INT(7, out[6]);    // the id's length
  TEST_ASSERT_EQUAL_HEX8(0x04, out[7]);
  TEST_ASSERT_EQUAL_HEX8(0x80, out[13]);

  TEST_ASSERT_EQUAL_INT(-1, pn532_answer(tag, 20, out, sizeof(out))); // cut off
  const uint8_t busy[] = {0x00, 0x00, 0x00, 0xFF, 0x02, 0xFE, 0xD5, 0x15, 0x16, 0x00};
  TEST_ASSERT_EQUAL_INT(-1, pn532_answer(busy, sizeof(busy), out, sizeof(out)));
}

void run_nfc_tests()
{
  RUN_TEST(test_nfc_json_printer_and_spool);
  RUN_TEST(test_nfc_json_rejects_missing_id_and_unknown);
  RUN_TEST(test_nfc_ndef_json_record);
  RUN_TEST(test_pn532_answers);
}
