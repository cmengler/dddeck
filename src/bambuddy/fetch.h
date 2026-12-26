// How the polling and the edit screens ask Bambuddy for something. The panel passes HTTPClient,
// the simulator curl, and the unit tests canned JSON.
#pragma once
#include <ArduinoJson.h>
#include "bambuddy/response_json.h"

// GETs `path` (starting with /api/v1), keeping only the fields in `filter`. Returns the HTTP
// code, or a negative client error; `doc` is valid on 200.
typedef int (*FetchFn)(const char *path, JsonDocument &doc, const JsonDocument &filter, void *ctx);

// As FetchFn, for a list too long to keep whole: gives `each` one object at a time.
typedef int (*FetchListFn)(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *ctx);
