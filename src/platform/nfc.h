// NFC reader: a PN532 on the resistive JC4827, or injected scans in the simulator.
// The reader task posts scans; the UI loop takes them.
#pragma once
#include "platform/nfc_tag.h"

void nfc_begin();
bool nfc_ready(); // there is a reader, and it answers
// True once per scan waiting for the UI. The UI owns Assign state after this.
bool nfc_take(NfcScan &out);
// Simulator: queue a scan as if a tag had been read.
void nfc_inject(const NfcScan &scan);
