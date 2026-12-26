// The made-up Bambuddy: its spools, queue and jobs, and what a command does to them.
#pragma once
#include <string>
#include <vector>
#include "bambuddy/print_queue.h"
#include "bambuddy/model.h"

void toast(const char *text, bool bad);
extern bool moreMaterials;   // more of them than fit on a page
extern bool spoolsFail;      // for the picture of a list that didn't come

// Kept as Bambuddy keeps it and read through the panel's own parser.
struct MockJob {
  int id;
  const char *name;
  int printerId; // 0: any printer of `model`
  const char *printer, *model;
  int minutes;
  const char *colours;
  bool printing, staged;
  const char *scheduled;
};

extern std::vector<MockJob> mockQueue;
extern QueueStore queueStore; // live mode's too
extern int mockQueueCode; // for the pictures of a queue that can't be read
void make_queue();
void read_mock_queue();
extern bool mockTraysFail;
extern std::string lastEdit; // the last PATCH that would have been sent for a job

// A command takes Bambuddy a moment, as it does on the panel: the answer comes after
// `answerAfterMs`, and the made-up state is "read again" a little after that.
extern unsigned mockCommands;

extern int answerAfterMs;
extern bool commandsFail; // with a server error

struct SentCommand {
  bool waiting = false, settling = false;
  Job job;
  uint32_t request;
  uint32_t at = 0;
};

extern SentCommand sent;

// Call often: answers the command that was sent, when its time has come.
void bambuddy_tick();
