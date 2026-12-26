// program --web: the settings web page in each of its states.
#pragma once
#include <string>

// The page in each state setup_web_esp32.cpp serves it in. The messages are that file's own words,
// copied: it needs the panel's web server, so it can't be built in here.
int run_web(const std::string &dir);
