// What a screen asks of the panel it runs on. Not part of the UI: main_esp32.cpp has the
// panel's, the simulator its own.
#pragma once

// Restarts the panel, into its settings screen or into normal running.
void panel_restart(bool intoSettings);
// Manage this printer from now on, and remember it. The screen keeps the list up until that
// printer's first status arrives.
void panel_select_printer(int printerId);
// The printer list is on screen: poll the fleet, not the one printer.
void panel_show_printers();
// Home or the Queue screen is: poll the fleet and the whole queue.
void panel_show_queue();
