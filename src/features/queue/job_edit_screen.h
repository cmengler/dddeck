// Editing a queued job, in front of the Queue screen, which owns when it is drawn.
#pragma once
#include "bambuddy/model.h"

void jobedit_open(const QueueView &v);
void jobedit_close();
bool jobedit_showing();
bool jobedit_tick(); // call often; true when the screen should be drawn again
void jobedit_draw(const Roster &r);
