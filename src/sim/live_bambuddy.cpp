#include "sim/live_bambuddy.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <curl/curl.h>
#include <sstream>

#include "bambuddy/api.h"
#include "app/ui_app.h"
#include "ui/panel.h"
#include "bambuddy/model.h"
#include "sim/state.h"
#include "sim/fake_bambuddy.h"

PollSession session;
static bool liveDiscover = true;
bool livePollSoon = false;
int savedPrinterId = 0; // BAMBUDDY_PRINTER, when it was set

void panel_select_printer(int id)
{
  if (!live) {
    cur.printerId = id; // the screenshot tour checks the tap landed on this printer
    return;
  }
  const bool wasFleet = session.fleet;
  // Another one: the list stays up until its first status.
  if (session_select(session, cur, id) || (wasFleet && id > 0)) livePollSoon = true;
}

static void watch_fleet(bool queue)
{
  if (!live) return;
  session_watch_fleet(session, queue);
  livePollSoon = true;
}

void panel_show_printers() { watch_fleet(false); }
void panel_show_queue() { watch_fleet(true); }

std::string env(const char *name) { const char *v = getenv(name); return v ? v : ""; }

bool safe_url(const std::string &s)
{
  for (char c : s)
    if (!isalnum((unsigned char)c) && !strchr(":/._-[]", c)) return false;
  return s.rfind("http://", 0) == 0;
}

bool digits(const std::string &s)
{
  if (s.empty()) return false;
  for (char c : s)
    if (!isdigit((unsigned char)c)) return false;
  return true;
}

struct StreamReader {
  std::istream &in;
  int read() { return in.get(); }
};

static size_t receive_body(char *data, size_t size, size_t count, void *ctx)
{
  auto &body = *static_cast<std::string *>(ctx);
  const size_t bytes = size * count;
  if (bytes > 2 * 1024 * 1024 - body.size()) return 0;
  body.append(data, bytes);
  return bytes;
}

static int get(const char *path, std::string &body)
{
  CURL *curl = curl_easy_init();
  if (!curl) return ERR_NO_MEMORY;
  std::string key = "X-API-Key: " + env("BAMBUDDY_KEY");
  curl_slist *headers = curl_slist_append(nullptr, key.c_str());
  if (!headers) { curl_easy_cleanup(curl); return ERR_NO_MEMORY; }
  std::string url = env("BAMBUDDY_URL") + path;
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_NOPROXY, "*");
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 4L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_body);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
  CURLcode result = curl_easy_perform(curl);
  long code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_easy_cleanup(curl);
  curl_slist_free_all(headers);
  if (result != CURLE_OK) return result == CURLE_WRITE_ERROR ? ERR_BAD_JSON : -1;
  return static_cast<int>(code);
}

int fetch(const char *path, JsonDocument &doc, const JsonDocument &filter, void *)
{
  std::string body;
  const int code = get(path, body);
  return code == 200 && deserializeJson(doc, body, DeserializationOption::Filter(filter)) ? ERR_BAD_JSON : code;
}

int fetch_list(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *)
{
  std::string body;
  const int code = get(path, body);
  std::istringstream in(body);
  auto reader = StreamReader{in};
  return code == 200 && !read_each(reader, filter, each, eachCtx) ? ERR_BAD_JSON : code;
}

static void queue_read() { printf("[sim] queue: %d, %d jobs\n", queueStore.info.code, queueStore.info.total); }

void live_poll()
{
  static uint32_t shownRoster = 0;
  bool listed = false;
  if (liveDiscover) {
    session_read_roster(session, fetch, nullptr, true);
    if (!session.roster.known && savedPrinterId <= 0) return; // ask again on the next poll
    listed = session.roster.known;
    liveDiscover = false;
    session.fleet = true; // Home keeps the fleet counts until a printer is opened
  }
  // The panel goes by the server's clock.
  if (session.fleet || session.poller.printerId > 0)
    session_poll(session, cur, queueStore, fetch, nullptr, (uint32_t)time(nullptr), queue_read, listed);
  // A failed first list is not shown: the screen would treat it as "no printers" and never open
  // the list when the next attempt works.
  if (session.roster.known && session.roster.seq != shownRoster) {
    shownRoster = session.roster.seq;
    ui_set_roster(session.roster);
  }
}
