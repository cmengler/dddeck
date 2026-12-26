// Desktop simulator: runs the panel's real UI code in a window the size of a panel's screen.
//
//   program                 interactive, made-up states (Left/Right to switch, Q to quit)
//   program --live          interactive, read-only status from a real Bambuddy
//                           (BAMBUDDY_URL and BAMBUDDY_KEY; the printer list chooses which
//                           one, and BAMBUDDY_PRINTER is optional)
//   program --shots <dir>   no window; writes a .bmp of every screen the panel can show, the
//                           same with the touch targets framed (targets/), and checks.txt
//   program --web <dir>     writes the settings web page as the panel would serve it, in each
//                           of its states, as .html files
//   program --demo <dir>    no window; plays a scripted tour of the panel and writes it as raw
//                           video frames
//
// Buttons work with the mouse. Commands change the made-up state and print the request the
// panel would send; nothing is ever sent anywhere, in live mode either.
//
// What is the panel's own code here: app/, features/ and ui/, the parsing, the request building and the polling
// round (poll_session.cpp). What is stood in for: the display and touch drivers, the background task
// and HTTP (curl, in this thread), the LED, and Bambuddy itself in made-up mode.
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "bambuddy/api.h"
#include "sim/scenarios.h"
#include "app/ui_app.h"
#include "ui/message_screen.h"
#include "bambuddy/model.h"
#include "sim/state.h"
#include "sim/live_bambuddy.h"
#include "sim/fake_bambuddy.h"
#include "sim/finger.h"
#include "sim/shots.h"
#include "sim/demo.h"
#include "sim/web_pages.h"

static int scenario = 0;

static void load_scenario(int i)
{
  scenario = (i + scenarioCount) % scenarioCount;
  uint32_t seq = cur.seq, toasts = cur.toastSeq;
  cur = scenarios[scenario].make();
  cur.seq = seq + 1;
  if (cur.toastSeq == 0) cur.toastSeq = toasts; // no new toast
  else cur.toastSeq = toasts + 1;
}

static bool pressed(SDL_Scancode key)
{
  static bool was[SDL_NUM_SCANCODES];
  bool now = SDL_GetKeyboardState(nullptr)[key];
  bool edge = now && !was[key];
  was[key] = now;
  return edge;
}

static void update_title(lv_display_t *disp)
{
  static std::string shown;
  std::string led = ledG && ledB ? "cyan" : ledR && ledG ? "yellow" : ledR && ledB ? "purple" : ledR ? "red" : ledG ? "green" : ledB ? "blue" : "off";
  std::string title = std::string("Deckbuddy - ") + (live ? "live" : scenarios[scenario].name) + " - LED " + led;
  if (title == shown) return;
  shown = title;
  lv_sdl_window_set_title(disp, title.c_str());
}

static int run_window()
{
  lv_display_t *disp = lv_sdl_window_create(screenW, screenH);
  lv_sdl_window_set_zoom(disp, screenW <= 480 ? 2 : 1); // small panels are shown at 2x
  lv_sdl_mouse_create();
  ui_begin();

  if (live) ui_message("Connecting", "Asking Bambuddy...");
  else load_scenario(0);
  if (!live) {
    make_queue();
    read_mock_queue();
    Roster home;
    home.attempted = home.known = true;
    home.seq = 1;
    home.count = 8;
    home.connected = 8;
    home.printing = 2;
    for (int i = 0; i < home.count; i++) {
      home.printers[i].id = i + 1;
      snprintf(home.printers[i].name, sizeof(home.printers[i].name), "Printer %d", i + 1);
      home.printers[i].pill = i < 2 ? PrinterPill::Printing : PrinterPill::Idle;
    }
    ui_set_roster(home);
  }

  uint32_t lastPoll = 0;
  for (;;) {
    if (!live) {
      if (pressed(SDL_SCANCODE_RIGHT)) load_scenario(scenario + 1);
      if (pressed(SDL_SCANCODE_LEFT)) load_scenario(scenario - 1);
    }
    if (pressed(SDL_SCANCODE_N)) scan_printer();
    if (pressed(SDL_SCANCODE_S)) scan_spool();
    if (pressed(SDL_SCANCODE_Q)) return 0;

    // Input before the poll. A live poll blocks, and a tap that starts and ends during it
    // would otherwise never reach the screen.
    bambuddy_tick();
    lv_timer_handler();
    ui_update(cur);
    if (live && (lastPoll == 0 || livePollSoon || millis() - lastPoll >= 4000)) {
      livePollSoon = false;
      live_poll(); // blocks the window for a moment; the panel polls in the background
      lastPoll = millis() | 1;
      ui_update(cur); // the printer asked for has been read: leave "Opening"
    }
    update_title(disp);
    SDL_Delay(5);
  }
}

int main(int argc, char **argv)
{
  std::string shots, web, demo;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--live") live = true;
    else if (a == "--shots" && i + 1 < argc) shots = argv[++i];
    else if (a == "--web" && i + 1 < argc) web = argv[++i];
    else if (a == "--demo" && i + 1 < argc) demo = argv[++i];
    else {
      fprintf(stderr, "usage: %s [--live | --shots <dir> | --web <dir> | --demo <dir>]\n", argv[0]);
      return 2;
    }
  }
  if (live) {
    if (env("BAMBUDDY_URL").empty() || env("BAMBUDDY_KEY").empty()) {
      fprintf(stderr, "--live needs BAMBUDDY_URL and BAMBUDDY_KEY in the environment\n");
      return 2;
    }
    char url[256];
    if (env("BAMBUDDY_URL").size() + 7 >= sizeof(url)) return 2;
    snprintf(url, sizeof(url), "%s", env("BAMBUDDY_URL").c_str());
    normalize_url(url, sizeof(url));
    setenv("BAMBUDDY_URL", url, 1);
    if (!safe_url(url)) {
      fprintf(stderr, "BAMBUDDY_URL must be an http:// address\n");
      return 2;
    }
    if (env("BAMBUDDY_KEY").find_first_of("\r\n") != std::string::npos) {
      fprintf(stderr, "can't pass the API key to curl\n");
      return 2;
    }
    if (!env("BAMBUDDY_PRINTER").empty()) {
      if (!digits(env("BAMBUDDY_PRINTER"))) {
        fprintf(stderr, "BAMBUDDY_PRINTER must be a number\n");
        return 2;
      }
      errno = 0;
      long id = strtol(env("BAMBUDDY_PRINTER").c_str(), nullptr, 10);
      if (errno || id <= 0 || id > INT_MAX) return 2;
      savedPrinterId = (int)id;
      session.poller.printerId = savedPrinterId;
      cur.printerId = savedPrinterId; // outlined on the list before its status has arrived
    }
  }

  if (!web.empty()) return run_web(web);

  lv_init();
  lv_tick_set_cb(millis);
  if (!demo.empty()) return run_demo(demo);
  return shots.empty() ? run_window() : run_shots(shots);
}
