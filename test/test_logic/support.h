// What several of the test files need: the clock, reading JSON as the panel does, and a pretend
// Bambuddy with some of its answers.
#pragma once
#include <unity.h>

#include <map>
#include <string>
#include <vector>

#include "bambuddy/response_json.h"
#include "bambuddy/api.h"
#include "bambuddy/print_queue.h"

extern uint32_t now; // what millis() says; every test starts at 0

// Reads JSON the way the panel does: through the filter, then the parser.
template <class Filter, class Parse>
static void read(const char *json, Filter filter, Parse parse)
{
  JsonDocument f, doc;
  filter(f);
  DeserializationError err = deserializeJson(doc, json, DeserializationOption::Filter(f));
  TEST_ASSERT_FALSE_MESSAGE(err, err.c_str());
  parse(doc);
}

extern const char *STATUS_FINISHED;

// GET /print-log/?printer_id=1&limit=1 as Bambuddy 1.3.1 and 1.3.2 answer it, every field of the
// run included: the filter has to find the few the panel reads among them.
extern const char *LAST_RUN;

void expect_request(Job job, const char *method, const char *path, const char *body);

struct FakeBambuddy {
  std::vector<std::string> asked;
  std::string status = STATUS_FINISHED;
  int statusCode = 200;
  std::string lastRun = LAST_RUN;
  std::string queue = "[]";
  std::map<std::string, int> fail; // part of a path -> the code that request gets instead of 200
};

int fake_fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *ctx);

Snapshot idle_printer();

extern const char *WHOLE_QUEUE;

static const uint32_t QUEUE_NOW = 1798136280; // 2026-12-24T18:18:00Z

QueueStore whole_queue(const char *json = WHOLE_QUEUE, uint32_t at = QUEUE_NOW);
