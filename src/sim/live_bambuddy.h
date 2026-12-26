// Live mode: a real Bambuddy, read only, over curl.
#pragma once
#include <string>
#include "bambuddy/poll_session.h"
#include "bambuddy/response_json.h"

extern PollSession session;
extern bool livePollSoon;
extern int savedPrinterId; // BAMBUDDY_PRINTER, when it was set
std::string env(const char *name);

// Live mode accepts a plain HTTP address and a positive printer id.
bool safe_url(const std::string &s);

bool digits(const std::string &s);
int fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *);
int fetch_list(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *);
void live_poll();
