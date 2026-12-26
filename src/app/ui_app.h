// Which screen is up, and drawing it when Bambuddy has something new.
#pragma once
#include "bambuddy/model.h"

void ui_begin();
void ui_update(const Snapshot &s);                    // call often; redraws only on change
void ui_set_roster(const Roster &r);                  // the printer list; call alongside ui_update
