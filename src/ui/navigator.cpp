#include "ui/navigator.h"

static const int SCREENS = (int)ScreenId::Count;
static const Screen NOTHING = {nullptr, nullptr, nullptr, nullptr, false};

static const Screen *screens[SCREENS];
static bool made[SCREENS]; // shown, and not taken away since
static ScreenId current = ScreenId::Status;
static void (*onMove)() = nullptr;

static const Screen &screen(int i) { return screens[i] ? *screens[i] : NOTHING; }

static void take_away(int i, bool now)
{
  if (!made[i]) return;
  made[i] = false;
  if (screen(i).close) screen(i).close(now);
}

void nav_begin(void (*moved)())
{
  onMove = moved;
  current = ScreenId::Status;
  for (bool &m : made) m = false;
}

void nav_add(ScreenId id, const Screen &s) { screens[(int)id] = &s; }

void nav_show(ScreenId id)
{
  const int from = (int)current;
  current = id;
  made[(int)id] = true;
  if (from != (int)id && !screen(from).lingers) take_away(from, false);
  if (onMove) onMove();
}

void nav_open(ScreenId id)
{
  nav_show(id);
  if (screen((int)id).open) screen((int)id).open();
}

ScreenId nav_current() { return current; }

bool nav_showing(ScreenId id) { return current == id; }

void nav_clear(bool now)
{
  for (int i = 0; i < SCREENS; i++)
    if (i != (int)current) take_away(i, now);
}

bool nav_tick(const Snapshot &s, const Roster &r)
{
  const Screen &up = screen((int)current);
  return up.tick && up.tick(s, r);
}

void nav_draw(const Snapshot &s, const Roster &r)
{
  const Screen &up = screen((int)current);
  if (up.draw) up.draw(s, r);
}
