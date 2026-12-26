// The whole print queue, every printer's, as the Queue screen lists it. The Snapshot keeps its
// own small view of one printer's next jobs; this is not part of it.
// No network code here: the panel, the simulator and the unit tests share it.
#pragma once
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include "bambuddy/model.h"

// The queue request, for every printer. History rows stay on the server: with them the answer
// runs to megabytes.
extern const char *const QUEUE_PATH;
void print_queue_filter(JsonDocument &filter);

// GET QUEUE_PATH. Printing jobs first, then the pending ones in the order Bambuddy starts them.
// `serverNow` is the server's clock (seconds since 1970, 0 when unknown); the panel has none of
// its own to tell a scheduled job from one whose time has come. False, and nothing changed, when
// there is no memory for the list.
bool parse_print_queue(JsonDocument &doc, uint32_t serverNow, QueueStore &st);
bool queue_copy(const QueueStore &from, QueueStore &to); // `to` gets its own memory

int queue_page(const QueueStore &st, int offset, QueueItem *out, int max);
bool queue_view(const QueueStore &st, int id, QueueView &out); // false when it is not in the list

// What a queue command acts on, from the job as shown. `item` is 0 when it is not allowed.
CommandTarget queue_target(const Job &job, const QueueView &v);
// As command_stale (command_rules.h), for a queue command: 0 when it may still be sent.
int queue_command_stale(const Job &job, const QueueStore &now, const CommandTarget &expected, uint32_t waitedMs);
// The body of a QueueMove: every pending job with its new place, as Bambuddy's own queue page
// sends it. False when the job can't move that way or the body doesn't fit.
bool queue_move_body(const QueueStore &st, int id, int direction, char *out, size_t size);
// The same with one job put before every other pending one.
bool queue_top_body(const QueueStore &st, int id, char *out, size_t size);
static const size_t QUEUE_BODY_SIZE = 16 + MAX_QUEUE * 40;

// Seconds since 1970 from "2026-12-24T21:30:00Z" (fractions and a missing Z allowed: Bambuddy
// sends UTC) and from an HTTP Date header, "Fri, 25 Dec 2026 05:26:08 GMT". 0 when unreadable.
uint32_t parse_iso_time(const char *text);
uint32_t parse_http_date(const char *text);
void format_iso_time(char *out, size_t size, uint32_t at); // "2026-12-24T21:30:00Z"
