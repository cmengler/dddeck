// Which screen is up. Screens ask for each other by name here, so none of them has to know
// another; the app says what each name stands for (app/ui_app.cpp).
#pragma once
#include <cstdint>
#include "bambuddy/model.h"

// In the order screens that were left are taken away.
enum class ScreenId : uint8_t { Status, Maintenance, Filament, Printers, Home, Queue, Assign, Count };

// What a screen does when it is moved to and from. Any of them can be null.
struct Screen {
  void (*open)(); // starts afresh, each time it is opened by name
  void (*draw)(const Snapshot &s, const Roster &r);
  // Takes it away. `now`: at once, which is safe from ui_update but not from one of its own
  // buttons. Otherwise after the tap that is being handled.
  void (*close)(bool now);
  // Call often. True when it should be drawn again.
  bool (*tick)(const Snapshot &s, const Roster &r);
  // Stays until the next screen is drawn, rather than going when it is left.
  bool lingers;
};

void nav_begin(void (*moved)());             // `moved` is called whenever another screen is up
void nav_add(ScreenId id, const Screen &s);  // `s` must stay where it is
void nav_open(ScreenId id);                  // from the start
void nav_show(ScreenId id);                  // as it is: its own code has set it up
ScreenId nav_current();
bool nav_showing(ScreenId id);
void nav_clear(bool now); // takes away what is left of the other screens
bool nav_tick(const Snapshot &s, const Roster &r);
void nav_draw(const Snapshot &s, const Roster &r);
