// Sending one command at a time, and remembering it until Bambuddy has answered and been read.
#pragma once
#include "bambuddy/model.h"

// Sends a command and remembers it as under way until Bambuddy has answered and been read
// again; meanwhile ui_busy() is true and nothing else is sent.
void ui_send(Command c, int arg = 0, int arg2 = 0);
// The same for a command about a job on the Queue screen, `v` as that screen shows it.
void ui_send_queue(Command c, int arg2, const QueueView &v);
void ui_cancel_pending();
bool ui_can_write();
bool ui_busy();
bool ui_pending(Command c, int arg); // this very command is the one under way
bool ui_answered();                  // Bambuddy has said yes to it; its effect hasn't been read yet
// Redraw on the next ui_update, without waiting for new data.
void ui_redraw_soon();
// Restarts the panel into its settings screen, saying so first.
void ui_open_settings();
