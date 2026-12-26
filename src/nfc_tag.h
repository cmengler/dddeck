// Printer and spool NFC payloads. No hardware in here: the PN532 reader, the simulator and
// the unit tests share the parser.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum class NfcKind : uint8_t { None, Printer, Spool };

struct NfcScan {
  NfcKind kind = NfcKind::None;
  int id = 0;
  char type[12] = "";
  char brand[24] = "";
  char colorHex[8] = "";
};

// One JSON object from an NDEF MIME record. False when it is not a printer or spool tag
// this panel can use (missing id, unknown protocol).
bool parse_nfc_json(const char *json, NfcScan &out);
// What a PN532 answered, from the bytes read off I2C: the status byte, an ACK frame when it is
// still there, then the answer's frame. Copies the answer from its command code on; returns how
// many bytes, or -1 when there is no whole answer.
int pn532_answer(const uint8_t *buf, int got, uint8_t *out, int max);
// Walks an NDEF message and parses the first application/json record.
bool parse_nfc_ndef(const uint8_t *data, size_t n, NfcScan &out);
