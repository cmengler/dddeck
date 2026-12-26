#include "platform/nfc.h"

static NfcScan pending;
static bool have = false;

bool simNfc = true; // false: the board without a reader

void nfc_begin() {}
bool nfc_ready() { return simNfc; }

bool nfc_take(NfcScan &out)
{
  if (!have) return false;
  out = pending;
  have = false;
  return true;
}

void nfc_inject(const NfcScan &scan)
{
  pending = scan;
  have = true;
}
