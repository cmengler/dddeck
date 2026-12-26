// program --shots: a picture of every screen the panel can show.
#pragma once
#include <string>
#include "bambuddy/model.h"

uint32_t nextSeq();
Snapshot scenario_named(const char *name);
bool expect(bool ok, const char *what);
int run_shots(const std::string &dir);
