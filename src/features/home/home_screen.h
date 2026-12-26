// 480x272 home: Bambuddy connection, fleet counts, Printers, Assign, Queue and Reset Device.
#pragma once
#include "bambuddy/model.h"

void home_open();
void home_close();
bool home_showing();
bool home_tick(); // call often; true when the queue has been read again
void home_draw(const Roster &r);
