// Slots, spools and the Assign screen.
#include "support.h"
#include "tests.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "bambuddy/api.h"
#include "bambuddy/parse.h"
#include "bambuddy/poller.h"
#include "features/filament/assign_view.h"
#include "features/filament/filament_text.h"
#include "bambuddy/command_rules.h"
#include "bambuddy/spools.h"
#include "ui/format.h"

// A small inventory, for the spool list tests and the pretend Bambuddy below.
static const char *SPOOLS = R"([
  {"id": 1, "material": "PLA", "brand": "Bambu Lab", "color_name": "Jade White", "rgba": "FFFFFFFF", "label_weight": 1000, "weight_used": 100},
  {"id": 2, "material": "PETG", "brand": "Prusament", "color_name": "Galaxy Black", "rgba": "101010FF", "label_weight": 1000, "weight_used": 1200},
  {"id": 3, "material": "pla", "brand": "eSun", "subtype": "Silk", "color_name": null, "rgba": "nonsense"},
  {"id": 4, "material": "PETG", "brand": null, "color_name": "Gr\u00fcn", "rgba": "00FF00"},
  {"id": 0, "material": "PLA"}
])";

struct StringReader {
  const std::string &s;
  size_t at = 0;
  int read() { return at < s.size() ? (unsigned char)s[at++] : -1; }
};

// `ctx` is the answer and its code.
static int list_fetch(const char *path, const JsonDocument &filter, EachFn each, void *eachCtx, void *ctx)
{
  const auto &answer = *(std::pair<std::string, int> *)ctx;
  TEST_ASSERT_EQUAL_STRING("/api/v1/inventory/spools", path);
  StringReader in{answer.first};
  if (answer.second != 200) return answer.second;
  return read_each(in, filter, each, eachCtx) ? 200 : ERR_BAD_JSON;
}

static void test_status_lists_the_slots()
{
  const char *json = R"({
    "name": "X1C", "connected": true, "state": "IDLE",
    "ams": [{"id": 0, "tray": [{"id": 0, "tray_type": "PETG", "tray_color": "1A1A1AFF"},
                               {"id": 1, "tray_type": "PLA", "tray_color": "FFFFFFFF"},
                               {"id": 2, "tray_type": null, "tray_color": null},
                               {"id": 3, "tray_type": "", "tray_color": "00000000"}]},
            {"id": 128, "tray": [{"id": 0, "tray_type": "PA-CF", "tray_color": "#202020"}]}],
    "vt_tray": [{"id": 254, "tray_type": "TPU", "tray_color": "FF0000FF"}, {"id": 255}, {"id": 250, "tray_type": "PLA"}]
  })";
  Snapshot s;
  read(json, status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_INT(7, s.slotCount); // rack inputs (250) are not slots the panel offers
  TEST_ASSERT_EQUAL_STRING("PETG", s.slots[0].type);
  TEST_ASSERT_EQUAL_HEX32(0x1A1A1A, s.slots[0].rgb);
  TEST_ASSERT_EQUAL_STRING("", s.slots[2].type); // nothing in it
  TEST_ASSERT_EQUAL_INT(128, s.slots[4].ams);
  TEST_ASSERT_EQUAL_HEX32(0x202020, s.slots[4].rgb);
  TEST_ASSERT_EQUAL_INT(EXTERNAL_AMS, s.slots[5].ams); // tray 254 is Bambuddy's slot 0 of unit 255
  TEST_ASSERT_EQUAL_INT(0, s.slots[5].tray);
  TEST_ASSERT_EQUAL_INT(1, s.slots[6].tray);

  char out[12];
  format_slot(out, sizeof(out), s.slots[1]);
  TEST_ASSERT_EQUAL_STRING("A2", out);
  format_slot(out, sizeof(out), s.slots[4]);
  TEST_ASSERT_EQUAL_STRING("HT-A", out);
  format_slot(out, sizeof(out), s.slots[5]);
  TEST_ASSERT_EQUAL_STRING("Ext", out);
  format_slot(out, sizeof(out), s.slots[6]);
  TEST_ASSERT_EQUAL_STRING("Ext 2", out);

  // A printer with no AMS answer keeps no slots from before.
  read(R"({"name": "A1", "connected": true, "state": "IDLE"})", status_filter, [&](JsonDocument &d) { parse_status(d, s); });
  TEST_ASSERT_EQUAL_INT(0, s.slotCount);
}

static void test_assignments_for_this_printer()
{
  const char *json = R"([
    {"id": 1, "spool_id": 40, "printer_id": 1, "ams_id": 0, "tray_id": 1,
     "spool": {"id": 40, "material": "PLA", "brand": "Bambu Lab", "color_name": "Jade White", "label_weight": 1000, "weight_used": 360.4}},
    {"id": 2, "spool_id": 41, "printer_id": 2, "ams_id": 0, "tray_id": 0, "spool": {"brand": "Other", "color_name": "Printer"}},
    {"id": 3, "spool_id": 42, "printer_id": 1, "ams_id": 255, "tray_id": 0, "spool": {"brand": null, "subtype": "CF", "color_name": null}}
  ])";
  Snapshot s;
  read(json, assignments_filter, [&](JsonDocument &d) { parse_assignments(d, 1, s); });
  TEST_ASSERT_TRUE(s.assignedKnown);
  TEST_ASSERT_EQUAL_INT(2, s.assignedCount);
  TEST_ASSERT_EQUAL_INT(40, s.assigned[0].spoolId);
  TEST_ASSERT_EQUAL_STRING("Bambu Lab Jade White", s.assigned[0].name);
  TEST_ASSERT_EQUAL_INT(640, s.assigned[0].remainG);
  TEST_ASSERT_EQUAL_INT(EXTERNAL_AMS, s.assigned[1].ams);
  TEST_ASSERT_EQUAL_STRING("CF", s.assigned[1].name); // the subtype stands in for a missing colour
  TEST_ASSERT_EQUAL_INT(-1, s.assigned[1].remainG);   // Bambuddy didn't say

  Slot slot;
  slot.ams = 0;
  slot.tray = 1;
  TEST_ASSERT_NOT_NULL(assignment_of(s, slot));
  slot.tray = 2;
  TEST_ASSERT_NULL(assignment_of(s, slot));

  // Not a list (an error body): what was known stays.
  read(R"({"detail": "nope"})", assignments_filter, [&](JsonDocument &d) { parse_assignments(d, 1, s); });
  TEST_ASSERT_EQUAL_INT(2, s.assignedCount);
}

static SpoolStore spools_of(const std::string &json, int code = 200)
{
  SpoolStore st;
  std::pair<std::string, int> answer(json, code);
  poll_spools(st, list_fetch, &answer);
  return st;
}

static void test_spool_list_and_pages()
{
  SpoolStore st = spools_of(SPOOLS);
  TEST_ASSERT_EQUAL(SpoolState::Ready, st.state);
  TEST_ASSERT_EQUAL_INT(4, st.count); // the one without an id is left out
  TEST_ASSERT_EQUAL_STRING("Bambu Lab Jade White", st.items[0].name);
  TEST_ASSERT_EQUAL_INT(900, st.items[0].remainG);
  TEST_ASSERT_EQUAL_INT(0, st.items[1].remainG);  // used more than it held: empty, not negative
  TEST_ASSERT_EQUAL_STRING("eSun Silk", st.items[2].name);
  TEST_ASSERT_EQUAL_HEX32(0, st.items[2].rgb);    // unreadable colour
  TEST_ASSERT_EQUAL_INT(-1, st.items[2].remainG);
  TEST_ASSERT_EQUAL_STRING("Grun", st.items[3].name);
  TEST_ASSERT_EQUAL_HEX32(0x00FF00, st.items[3].rgb);

  SpoolMaterial materials[4];
  TEST_ASSERT_EQUAL_INT(2, spools_materials(st, materials, 4)); // "PLA" and "pla" are one
  TEST_ASSERT_EQUAL_STRING("PLA", materials[0].name);
  TEST_ASSERT_EQUAL_INT(2, materials[0].count);
  TEST_ASSERT_EQUAL_STRING("PETG", materials[1].name);

  Spool page[4];
  int total;
  TEST_ASSERT_EQUAL_INT(2, spools_page(st, "PLA", ANY_COLOUR, 0, page, 4, total));
  TEST_ASSERT_EQUAL_INT(2, total);
  TEST_ASSERT_EQUAL_INT(3, page[1].id);
  TEST_ASSERT_EQUAL_INT(1, spools_page(st, "", ANY_COLOUR, 3, page, 4, total)); // all, from the fourth
  TEST_ASSERT_EQUAL_INT(4, total);
  TEST_ASSERT_EQUAL_INT(2, page[0].id); // nothing left on it: last
  TEST_ASSERT_EQUAL_INT(0, spools_page(st, "ABS", ANY_COLOUR, 0, page, 4, total));

  // One colour: by its name, or by the colour itself when the name doesn't say.
  TEST_ASSERT_EQUAL_INT(1, spools_page(st, "PETG", 0, 0, page, 4, total));
  TEST_ASSERT_EQUAL_STRING("Prusament Galaxy Black", page[0].name);
  TEST_ASSERT_EQUAL_INT(1, spools_page(st, "", 6, 0, page, 4, total));
  TEST_ASSERT_EQUAL_INT(4, page[0].id);
  int colours[SPOOL_COLOURS];
  TEST_ASSERT_EQUAL_INT(2, spools_count_colours(st, "PETG", colours));
  TEST_ASSERT_EQUAL_INT(1, colours[0]);
  TEST_ASSERT_EQUAL_INT(1, colours[6]);
  TEST_ASSERT_EQUAL_INT(0, colours[1]);
  free(st.items);
}

// By number: the exact one first, then those that start with it, whatever order they came in.
static void test_spools_by_number()
{
  std::string json = "[";
  for (int id : {1400, 149, 41, 14, 1, 140, 214, 15, 14001})
    json += std::string(json.size() > 1 ? "," : "") + "{\"id\":" + std::to_string(id) + ",\"label_weight\":1000,\"weight_used\":" +
            (id == 14 ? "1000" : "0") + "}";
  SpoolStore st = spools_of(json + "]");
  Spool page[4];
  int total;
  TEST_ASSERT_EQUAL_INT(4, spools_numbered(st, 14, 0, page, 4, total));
  TEST_ASSERT_EQUAL_INT(5, total);
  const int ids[] = {14, 140, 149, 1400};
  for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_INT(ids[i], page[i].id); // 14 is empty, and still first
  TEST_ASSERT_EQUAL_INT(1, spools_numbered(st, 14, 4, page, 4, total));
  TEST_ASSERT_EQUAL_INT(14001, page[0].id);
  TEST_ASSERT_EQUAL_INT(1, spools_numbered(st, 2, 0, page, 4, total)); // no exact one
  TEST_ASSERT_EQUAL_INT(214, page[0].id);
  TEST_ASSERT_EQUAL_INT(0, spools_numbered(st, 9, 0, page, 4, total));
  TEST_ASSERT_EQUAL_INT(0, total);
  TEST_ASSERT_EQUAL_INT(0, spools_numbered(st, 0, 0, page, 4, total));
  TEST_ASSERT_EQUAL_INT(0, total);
  free(st.items);
}

static void test_spool_colours()
{
  const struct {
    const char *name, *hex, *colour;
  } cases[] = {{"Black", "0e171bff", "Black"},       {"Jade White", "FFFFFFFF", "White"},  {"Ice Blue", "46C8D4FF", "Blue"},
               {"Space Grey", "5D5D5DFF", "Grey"},   {"Orange Red", "FF4500FF", "Red"},    {"Lavender Purple", "B392E2FF", "Purple"},
               {"Skin", "dec281ff", "Brown"},        {"Corals", "FFFF9EFF", "Yellow"},     {"Mint", "98ff98ff", "Green"},
               {"Marble", "adadadff", "Grey"},       {"Sakura", "f6a6bbff", "Pink"},       {"Tequila Sunrise", "F59752FF", "Orange"},
               {"Infrared", "000000FF", "Black"},    {"", "2F5BD6", "Blue"},               {nullptr, "#8f482cff", "Brown"}};
  for (const auto &c : cases) {
    const int got = spool_colour(c.name, c.hex);
    TEST_ASSERT_TRUE(got != ANY_COLOUR);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(c.colour, spool_colours[got].name, c.hex);
  }
  TEST_ASSERT_EQUAL_INT(ANY_COLOUR, spool_colour("Sand", nullptr));
  TEST_ASSERT_EQUAL_INT(ANY_COLOUR, spool_colour(nullptr, "nonsense"));
}

// A farm's inventory: more than fits in memory as one document, and long material names whole.
static void test_a_large_spool_list_is_read_piece_by_piece()
{
  std::string json = " [ ";
  for (int i = 1; i <= MAX_SPOOLS + 5; i++) {
    if (i > 1) json += i % 2 ? "," : " ,\n";
    json += "{\"id\":" + std::to_string(i) + ",\"material\":\"" + (i % 3 ? "PLA Flexible" : "PLA") +
            "\",\"brand\":\"ELEGOO\",\"color_name\":\"Black\",\"k_profiles\":[{\"a\":[1,2]}],\"note\":\"a ] and a }, in words\"}";
  }
  SpoolStore st = spools_of(json + "]");
  TEST_ASSERT_EQUAL(SpoolState::Ready, st.state);
  TEST_ASSERT_EQUAL_INT(MAX_SPOOLS, st.count);
  TEST_ASSERT_EQUAL_INT(MAX_SPOOLS + 5, st.total);
  SpoolMaterial materials[4];
  TEST_ASSERT_EQUAL_INT(2, spools_materials(st, materials, 4));
  TEST_ASSERT_EQUAL_STRING("PLA Flexible", materials[0].name);
  free(st.items);

  st = spools_of(json); // cut off
  TEST_ASSERT_EQUAL(SpoolState::Failed, st.state);
  TEST_ASSERT_EQUAL_INT(0, st.count);
  free(st.items);
  st = spools_of("[]");
  TEST_ASSERT_EQUAL(SpoolState::Ready, st.state);
  TEST_ASSERT_EQUAL_INT(0, st.total);
  st = spools_of(R"({"detail": "nope"})");
  TEST_ASSERT_EQUAL(SpoolState::Failed, st.state);
  st = spools_of("[]", 403);
  TEST_ASSERT_EQUAL(SpoolState::Failed, st.state);
  TEST_ASSERT_EQUAL_INT(403, st.code);
}

static void test_spool_requests()
{
  expect_request({Command::AssignSpool, 40, slot_code(0, 1)}, "POST", "/api/v1/inventory/assignments",
                 R"({"spool_id":40,"printer_id":3,"ams_id":0,"tray_id":1,"move":true})");
  expect_request({Command::AssignSpool, 123456, slot_code(255, 1)}, "POST", "/api/v1/inventory/assignments",
                 R"({"spool_id":123456,"printer_id":3,"ams_id":255,"tray_id":1,"move":true})");
  expect_request({Command::UnassignSpool, 0, slot_code(128, 0)}, "DELETE", "/api/v1/inventory/assignments/3/128/0", "");
  Request r;
  TEST_ASSERT_FALSE(command_request({Command::AssignSpool, 0, slot_code(0, 1)}, 3, r));
  TEST_ASSERT_FALSE(command_request({Command::LoadSpools, 0, 0}, 3, r)); // never sent to Bambuddy
  char out[40];
  command_result({Command::AssignSpool, 40, 1}, 403, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("Access denied (Manage Inventory)", out);
  TEST_ASSERT_TRUE(command_result({Command::UnassignSpool, 0, 1}, 200, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Spool removed", out);
}

// A spool command checked again just before it goes out says why it didn't: changed, not read
// again, or queued too long. Each in words that fit the notice.
static void test_spool_command_says_why_it_was_not_sent()
{
  Snapshot s = idle_printer();
  s.slotCount = 1;
  s.slots[0].tray = 1;
  s.slots[0].rgb = 0xFF0000;
  s.assignedKnown = true;
  Job assign = {Command::AssignSpool, 40, slot_code(0, 1)};
  const CommandTarget shown = command_target(assign, s);
  TEST_ASSERT_EQUAL_INT(1, shown.printer);
  TEST_ASSERT_EQUAL_INT(0, command_stale(assign, s, shown, 1500));
  TEST_ASSERT_EQUAL_INT(ERR_STALE_LATE, command_stale(assign, s, shown, COMMAND_MAX_WAIT_MS));

  Snapshot unread = s;
  unread.assignedKnown = false; // the assignments didn't come back this time
  TEST_ASSERT_EQUAL_INT(ERR_STALE_UNREAD, command_stale(assign, unread, shown, 1500));
  unread = s;
  unread.httpCode = -11;
  TEST_ASSERT_EQUAL_INT(ERR_STALE_UNREAD, command_stale(assign, unread, shown, 1500));

  Snapshot changed = s;
  changed.slots[0].rgb = 0x00FF00; // another filament went in
  TEST_ASSERT_EQUAL_INT(ERR_STALE, command_stale(assign, changed, shown, 1500));
  changed = s;
  changed.assignedCount = 1; // someone put this very spool there meanwhile
  changed.assigned[0].tray = 1;
  changed.assigned[0].spoolId = 40;
  TEST_ASSERT_EQUAL_INT(ERR_STALE, command_stale(assign, changed, shown, 1500));

  char out[40];
  const struct {
    Job job;
    int code;
    const char *text;
  } cases[] = {
      {assign, ERR_STALE, "Slot changed. Check and retry."},
      {{Command::Pause, 0, 0}, ERR_STALE, "Status changed. Check and retry."},
      {assign, ERR_STALE_UNREAD, "Couldn't recheck Bambuddy. Retry."},
      {assign, ERR_STALE_LATE, "Waited too long. Try again."},
  };
  for (const auto &c : cases) {
    TEST_ASSERT_FALSE(command_result(c.job, c.code, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(c.text, out);
    TEST_ASSERT_TRUE(strlen(out) < sizeof(Snapshot().toast));
  }
}

static AssignIn assign_blank()
{
  AssignIn in;
  in.reader = true;
  return in;
}

static void fill_six_slots(AssignIn &in)
{
  in.slotsReady = true;
  in.slotCount = 6;
  const char *types[] = {"PLA", "PLA", "", "PETG", "ABS", "TPU"};
  const char *colors[] = {"White", "Black", "", "Red", "Blue", "Green"};
  for (int i = 0; i < 6; i++) {
    snprintf(in.slots[i].type, sizeof(in.slots[i].type), "%s", types[i]);
    snprintf(in.slots[i].color, sizeof(in.slots[i].color), "%s", colors[i]);
    in.slots[i].empty = !types[i][0];
  }
}

static void test_assign_nothing_scanned()
{
  AssignOut o;
  resolveAssign(assign_blank(), o);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a printer and a spool", o.hint);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a printer and a spool", o.button);
  TEST_ASSERT_EQUAL(AssignHintTone::Dim, o.hintTone);
  TEST_ASSERT_EQUAL(AssignBtnStyle::Disabled, o.btn);
  TEST_ASSERT_FALSE(o.btnEnabled);
  TEST_ASSERT_FALSE(o.printerFilled);
  TEST_ASSERT_FALSE(o.spoolFilled);
  TEST_ASSERT_FALSE(o.showSlots);
  TEST_ASSERT_FALSE(o.tilesLive);
  TEST_ASSERT_EQUAL_STRING("Slots appear once a printer is picked", o.slotPlaceholder);
}

static void test_assign_printer_only()
{
  AssignIn in = assign_blank();
  in.printer = true;
  fill_six_slots(in);
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a spool", o.hint);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a spool", o.button);
  TEST_ASSERT_TRUE(o.printerFilled);
  TEST_ASSERT_FALSE(o.spoolFilled);
  TEST_ASSERT_TRUE(o.showSlots);
  TEST_ASSERT_FALSE(o.tilesLive);
  TEST_ASSERT_TRUE(o.showPageLabel);
  TEST_ASSERT_EQUAL_STRING("Slots 1-4 of 6", o.pageLabel);
  TEST_ASSERT_EQUAL_INT(4, o.tileCount);
  TEST_ASSERT_EQUAL_STRING("PRINTER \xC2\xB7 6 SLOTS", o.printerKicker);
  TEST_ASSERT_FALSE(o.prevOn);
  TEST_ASSERT_TRUE(o.nextOn);
}

static void test_assign_spool_only()
{
  AssignIn in = assign_blank();
  in.spool = true;
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a printer", o.hint);
  TEST_ASSERT_EQUAL_STRING("Scan or pick a printer", o.button);
  TEST_ASSERT_FALSE(o.printerFilled);
  TEST_ASSERT_TRUE(o.spoolFilled);
  TEST_ASSERT_FALSE(o.showSlots);
  TEST_ASSERT_EQUAL_STRING("Pick a printer to see its slots", o.slotPlaceholder);
}

static void test_assign_both_no_slot()
{
  AssignIn in = assign_blank();
  in.printer = in.spool = true;
  fill_six_slots(in);
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Pick a slot, then assign", o.hint);
  TEST_ASSERT_EQUAL(AssignHintTone::Teal, o.hintTone);
  TEST_ASSERT_EQUAL_STRING("Pick a slot", o.button);
  TEST_ASSERT_EQUAL(AssignBtnStyle::Disabled, o.btn);
  TEST_ASSERT_FALSE(o.btnEnabled);
  TEST_ASSERT_TRUE(o.tilesLive);
}

static void test_assign_both_slot_picked()
{
  AssignIn in = assign_blank();
  in.printer = in.spool = true;
  in.selected = 2;
  fill_six_slots(in);
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Pick a slot, then assign", o.hint);
  TEST_ASSERT_EQUAL_STRING("Assign to slot 3", o.button);
  TEST_ASSERT_EQUAL(AssignBtnStyle::Enabled, o.btn);
  TEST_ASSERT_TRUE(o.btnEnabled);
  TEST_ASSERT_TRUE(o.tiles[2].selected);
}

static void test_assign_just_assigned()
{
  AssignIn in = assign_blank();
  in.printer = true;
  in.justAssigned = true;
  in.assignedSlot = 3;
  fill_six_slots(in);
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Spool assigned to slot 3", o.hint);
  TEST_ASSERT_EQUAL(AssignHintTone::Ok, o.hintTone);
  TEST_ASSERT_EQUAL_STRING("Assigned to slot 3", o.button);
  TEST_ASSERT_EQUAL(AssignBtnStyle::Assigned, o.btn);
  TEST_ASSERT_FALSE(o.btnEnabled);
  TEST_ASSERT_FALSE(o.spoolFilled);
  TEST_ASSERT_TRUE(o.tiles[2].assigned);
  TEST_ASSERT_EQUAL_STRING("Assigned", o.tiles[2].color);
}

static void test_assign_pages_six_slots()
{
  AssignIn in = assign_blank();
  in.printer = true;
  fill_six_slots(in);
  in.page = 1;
  in.selected = 4;
  in.spool = true;
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Slots 5-6 of 6", o.pageLabel);
  TEST_ASSERT_EQUAL_INT(2, o.tileCount);
  TEST_ASSERT_EQUAL_INT(5, o.tiles[0].number);
  TEST_ASSERT_EQUAL_INT(6, o.tiles[1].number);
  TEST_ASSERT_TRUE(o.prevOn);
  TEST_ASSERT_FALSE(o.nextOn);
  TEST_ASSERT_TRUE(o.tiles[0].selected);
}

static void test_assign_tiles_need_both_scans()
{
  AssignIn in = assign_blank();
  in.printer = true;
  fill_six_slots(in);
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_FALSE(o.tilesLive);
  in.spool = true;
  resolveAssign(in, o);
  TEST_ASSERT_TRUE(o.tilesLive);
}

static void test_assign_error_and_inflight()
{
  AssignIn in = assign_blank();
  in.printer = in.spool = true;
  in.selected = 0;
  fill_six_slots(in);
  snprintf(in.error, sizeof(in.error), "Slot changed");
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Slot changed", o.hint);
  TEST_ASSERT_EQUAL(AssignHintTone::Fail, o.hintTone);
  TEST_ASSERT_FALSE(o.btnEnabled);

  in.error[0] = 0;
  in.inFlight = true;
  resolveAssign(in, o);
  TEST_ASSERT_FALSE(o.btnEnabled);
  TEST_ASSERT_FALSE(o.tilesLive);
  TEST_ASSERT_EQUAL_STRING("Assign to slot 1", o.button);
}

// The board without a reader never asks for a tag, and a printer that can't be read says so.
static void test_assign_words_without_a_reader_or_an_answer()
{
  AssignIn in;
  AssignOut o;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Pick a printer and a spool", o.button);
  in.printer = true;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Pick a spool", o.hint);
  TEST_ASSERT_EQUAL_STRING("PRINTER", o.printerKicker);
  TEST_ASSERT_EQUAL_STRING("Reading slots...", o.slotPlaceholder);
  in.unread = true;
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("Bambuddy didn't answer for this printer", o.slotPlaceholder);
  in.unread = false;
  in.slotsReady = true; // none
  resolveAssign(in, o);
  TEST_ASSERT_EQUAL_STRING("This printer reports no filament slots", o.slotPlaceholder);
  TEST_ASSERT_FALSE(o.showSlots);
}

static void test_number_pad()
{
  TEST_ASSERT_EQUAL_INT(0, pad_press(0, 0)); // none starts with a 0
  TEST_ASSERT_EQUAL_INT(140, pad_press(14, 0));
  TEST_ASSERT_EQUAL_INT(1402, pad_press(140, 2));
  TEST_ASSERT_EQUAL_INT(1402, pad_press(1402, 7)); // four digits at most
  TEST_ASSERT_EQUAL_INT(140, pad_press(1402, PAD_DELETE));
  TEST_ASSERT_EQUAL_INT(0, pad_press(1, PAD_DELETE));
  TEST_ASSERT_EQUAL_INT(0, pad_press(1402, PAD_CLEAR));

  Spool sp;
  NumberPadOut o;
  resolve_number_pad(0, 0, sp, o);
  TEST_ASSERT_EQUAL_STRING("#", o.number);
  TEST_ASSERT_EQUAL_STRING("Searches all spools", o.sub);
  TEST_ASSERT_EQUAL_STRING("Enter a number", o.button);
  TEST_ASSERT_FALSE(o.go || o.exact || o.missing);

  resolve_number_pad(99, 0, sp, o);
  TEST_ASSERT_EQUAL_STRING("No spool with this number", o.sub);
  TEST_ASSERT_EQUAL_STRING("No match", o.button);
  TEST_ASSERT_TRUE(o.missing);
  TEST_ASSERT_FALSE(o.go);

  sp.id = 142;
  sp.remainG = 685;
  snprintf(sp.name, sizeof(sp.name), "ELEGOO Black");
  snprintf(sp.material, sizeof(sp.material), "PLA Flexible");
  resolve_number_pad(14, 10, sp, o);
  TEST_ASSERT_EQUAL_STRING("Numbers starting with 14", o.sub);
  TEST_ASSERT_EQUAL_STRING("Show 10 spools", o.button);
  TEST_ASSERT_EQUAL_STRING("", o.name);
  TEST_ASSERT_TRUE(o.go);

  resolve_number_pad(142, 1, sp, o);
  TEST_ASSERT_TRUE(o.exact);
  TEST_ASSERT_EQUAL_STRING("#142", o.number);
  TEST_ASSERT_EQUAL_STRING("ELEGOO Black", o.name);
  TEST_ASSERT_EQUAL_STRING("PLA Flexible \xC2\xB7 685 g left", o.sub);
  TEST_ASSERT_EQUAL_STRING("Show 1 spool", o.button);
  sp.remainG = -1;
  resolve_number_pad(142, 1, sp, o);
  TEST_ASSERT_EQUAL_STRING("PLA Flexible", o.sub);
}

static void test_assign_opens_on_one_material()
{
  SpoolMaterial list[2];
  snprintf(list[0].name, sizeof(list[0].name), "PLA Flexible");
  snprintf(list[1].name, sizeof(list[1].name), "PLA");
  TEST_ASSERT_EQUAL_STRING("PLA Flexible", assign_material(list, 2, false, "")); // the most common
  TEST_ASSERT_EQUAL_STRING("PLA", assign_material(list, 2, true, "pla"));        // the last one chosen
  TEST_ASSERT_EQUAL_STRING("", assign_material(list, 2, true, ""));              // all of them, by choice
  TEST_ASSERT_EQUAL_STRING("PLA Flexible", assign_material(list, 2, true, "ABS")); // none left
  TEST_ASSERT_EQUAL_STRING("", assign_material(list, 0, false, ""));

  Spool sp;
  sp.id = 12;
  snprintf(sp.material, sizeof(sp.material), "PLA");
  char line[48];
  assign_spool_line(line, sizeof(line), sp);
  TEST_ASSERT_EQUAL_STRING("#12 \xC2\xB7 PLA", line);
}

// A1 with spool 12, A2 filament only, A3 empty, A4 something the printer doesn't name, an AMS HT
// and the external holder.
static Snapshot six_slots()
{
  Snapshot s;
  s.seq = 5;
  s.printerId = 1;
  s.reachable = true;
  s.httpCode = 200;
  snprintf(s.name, sizeof(s.name), "X1C");
  const int where[][2] = {{0, 0}, {0, 1}, {0, 2}, {0, 3}, {128, 0}, {EXTERNAL_AMS, 0}};
  const char *types[] = {"PETG", "PLA", "", "", "ABS", "TPU"};
  for (int i = 0; i < 6; i++) {
    Slot &slot = s.slots[s.slotCount++];
    slot.ams = (uint8_t)where[i][0];
    slot.tray = (uint8_t)where[i][1];
    snprintf(slot.type, sizeof(slot.type), "%s", types[i]);
    slot.empty = i == 2;
    slot.rgb = 0x112233;
  }
  s.assignedKnown = true;
  s.assignedCount = 1;
  s.assigned[0].spoolId = 12;
  s.assigned[0].remainG = 640;
  snprintf(s.assigned[0].name, sizeof(s.assigned[0].name), "Prusament Galaxy Black");
  return s;
}

static void test_filament_rows()
{
  Snapshot s = six_slots();
  SlotRow r;
  resolve_slot_row(s, s.slots[0], r);
  TEST_ASSERT_EQUAL_STRING("A1", r.slot);
  TEST_ASSERT_EQUAL_STRING("Prusament Galaxy Black", r.line1);
  TEST_ASSERT_EQUAL_STRING("#12 \xC2\xB7 PETG \xC2\xB7 640 g left", r.line2);
  TEST_ASSERT_TRUE(r.assigned && r.swatch && r.live && !r.dim);
  TEST_ASSERT_EQUAL_HEX32(0x112233, r.rgb);

  resolve_slot_row(s, s.slots[1], r);
  TEST_ASSERT_EQUAL_STRING("PLA", r.line1);
  TEST_ASSERT_EQUAL_STRING("No spool assigned", r.line2);
  TEST_ASSERT_TRUE(!r.assigned && r.swatch && r.live && !r.dim);

  resolve_slot_row(s, s.slots[2], r);
  TEST_ASSERT_EQUAL_STRING("Empty", r.line1);
  TEST_ASSERT_EQUAL_STRING("No spool assigned", r.line2);
  TEST_ASSERT_TRUE(!r.assigned && !r.swatch && r.live && r.dim);

  resolve_slot_row(s, s.slots[3], r); // the printer didn't say that it is empty
  TEST_ASSERT_EQUAL_STRING("Unknown", r.line1);
  TEST_ASSERT_FALSE(r.swatch);
  resolve_slot_row(s, s.slots[4], r);
  TEST_ASSERT_EQUAL_STRING("HT-A", r.slot);
  resolve_slot_row(s, s.slots[5], r);
  TEST_ASSERT_EQUAL_STRING("Ext", r.slot);

  // What isn't known of a spool is left out.
  s.assigned[0].remainG = -1;
  resolve_slot_row(s, s.slots[0], r);
  TEST_ASSERT_EQUAL_STRING("#12 \xC2\xB7 PETG", r.line2);
  s.slots[0].type[0] = s.assigned[0].name[0] = 0;
  resolve_slot_row(s, s.slots[0], r);
  TEST_ASSERT_EQUAL_STRING("Spool 12", r.line1);
  TEST_ASSERT_EQUAL_STRING("#12", r.line2);
  TEST_ASSERT_TRUE(r.assigned && !r.swatch);
  s.assigned[0].remainG = 0;
  resolve_slot_row(s, s.slots[0], r);
  TEST_ASSERT_EQUAL_STRING("#12 \xC2\xB7 Empty", r.line2);
}

static void test_filament_rows_before_assignments_are_known()
{
  Snapshot s = six_slots();
  s.assignedKnown = false;
  s.assignedCount = 0;
  SlotRow r;
  for (int i = 0; i < s.slotCount; i++) {
    resolve_slot_row(s, s.slots[i], r);
    TEST_ASSERT_EQUAL_STRING("", r.line2);
    TEST_ASSERT_FALSE(r.live);
  }
  resolve_slot_row(s, s.slots[0], r);
  TEST_ASSERT_EQUAL_STRING("PETG", r.line1);
}

static void test_filament_subtitle_and_pages()
{
  Snapshot s = six_slots();
  char out[64];
  filament_subtitle(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("X1C \xC2\xB7 1 of 6 slots assigned", out);
  s.assignedKnown = false;
  filament_subtitle(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("X1C", out);
  s.assignedKnown = true;
  s.slotCount = 0;
  filament_subtitle(out, sizeof(out), s);
  TEST_ASSERT_EQUAL_STRING("X1C", out);

  PrinterWindow w = printer_window(6, 1); // the list turns pages as the printer list does
  TEST_ASSERT_EQUAL_INT(2, w.pages);
  TEST_ASSERT_EQUAL_INT(4, w.first);
  TEST_ASSERT_EQUAL_INT(2, w.count);
  TEST_ASSERT_TRUE(w.up && !w.down);

  TEST_ASSERT_FALSE(filament_unread(s, 1));
  TEST_ASSERT_TRUE(filament_unread(s, 2)); // still the printer before
  s.seq = 0;
  TEST_ASSERT_TRUE(filament_unread(s, 1));
}

static void show(const AssignPicks &p, const Snapshot &s, AssignOut &o, bool assigning = false, bool removing = false)
{
  static AssignIn in;
  assign_input(p, s, assigning, removing, in);
  resolveAssign(in, o);
}

static void test_assign_from_a_slot_keeps_it()
{
  const Snapshot s = six_slots();
  AssignPicks p;
  AssignOut o;
  assign_begin(p, 1, slot_code(128, 0), 4);
  show(p, s, o);
  TEST_ASSERT_EQUAL_INT(1, o.page); // the slot's own
  TEST_ASSERT_TRUE(o.tiles[0].selected);
  TEST_ASSERT_TRUE(o.printerFilled);
  TEST_ASSERT_FALSE(o.spoolFilled);
  TEST_ASSERT_EQUAL_STRING("Pick a spool", o.button);

  assign_choose_spool(p);
  show(p, s, o);
  TEST_ASSERT_EQUAL_STRING("Assign to slot HT-A", o.button);
  TEST_ASSERT_TRUE(o.btnEnabled);
  assign_choose_spool(p); // another one
  assign_choose_printer(p, 1); // and the same printer again
  show(p, s, o);
  TEST_ASSERT_TRUE(o.btnEnabled);

  assign_choose_printer(p, 2); // not that printer's slot
  TEST_ASSERT_EQUAL_INT(-1, p.slot);
  TEST_ASSERT_EQUAL_INT(0, p.page);
  Snapshot other = s;
  other.printerId = 2;
  show(p, other, o);
  TEST_ASSERT_EQUAL_STRING("Pick a slot", o.button);
  TEST_ASSERT_FALSE(o.btnEnabled);
}

static void test_assign_from_home_starts_the_slot_over()
{
  AssignPicks p;
  assign_begin(p, 0, -1, -1);
  assign_choose_printer(p, 1);
  assign_choose_spool(p);
  assign_choose_slot(p, slot_code(0, 1));
  assign_choose_spool(p);
  TEST_ASSERT_EQUAL_INT(-1, p.slot);
  assign_choose_slot(p, slot_code(0, 1));
  assign_choose_printer(p, 1);
  TEST_ASSERT_EQUAL_INT(-1, p.slot);
}

static void test_assign_follows_the_slot_not_its_place()
{
  Snapshot s = six_slots();
  AssignPicks p;
  AssignOut o;
  assign_begin(p, 1, slot_code(0, 2), 2);
  assign_choose_spool(p);
  for (int i = 0; i < 5; i++) s.slots[i] = s.slots[i + 1]; // the first one has gone
  s.slotCount = 5;
  show(p, s, o);
  TEST_ASSERT_TRUE(o.tiles[1].selected);
  TEST_ASSERT_FALSE(o.tiles[2].selected);
  TEST_ASSERT_EQUAL_STRING("Assign to slot A3", o.button);
  TEST_ASSERT_EQUAL_INT(1, slot_index(s, slot_code(0, 2)));

  for (int i = 1; i < 4; i++) s.slots[i] = s.slots[i + 1]; // and now this one
  s.slotCount = 4;
  TEST_ASSERT_EQUAL_INT(-1, slot_index(s, slot_code(0, 2)));
  show(p, s, o);
  TEST_ASSERT_FALSE(o.btnEnabled);
  for (const AssignTile &t : o.tiles) TEST_ASSERT_FALSE(t.selected);
}

static void test_assign_slot_names_or_numbers()
{
  const Snapshot s = six_slots();
  AssignOut o;
  AssignPicks named, numbered;
  assign_begin(named, 1, slot_code(0, 2), 2);
  assign_begin(numbered, 0, -1, -1);
  assign_choose_printer(numbered, 1);
  const char *want[][4] = {{"SLOT A3", "Assign to slot A3", "Spool assigned to slot A3", "Assigned to slot A3"},
                           {"SLOT 3", "Assign to slot 3", "Spool assigned to slot 3", "Assigned to slot 3"}};
  AssignPicks *picks[] = {&named, &numbered};
  for (int i = 0; i < 2; i++) {
    AssignPicks &p = *picks[i];
    assign_choose_spool(p);
    assign_choose_slot(p, slot_code(0, 2));
    show(p, s, o);
    TEST_ASSERT_EQUAL_STRING(want[i][0], o.tiles[2].label);
    TEST_ASSERT_EQUAL_STRING(want[i][1], o.button);
    assign_sent(p, 2);
    assign_result(p, Command::AssignSpool, true, "Spool assigned");
    show(p, s, o);
    TEST_ASSERT_EQUAL_STRING(want[i][2], o.hint);
    TEST_ASSERT_EQUAL_STRING(want[i][3], o.button);
    TEST_ASSERT_TRUE(o.tiles[2].assigned);
    Snapshot unread = s; // the words stay while the list is read again
    unread.assignedKnown = false;
    show(p, unread, o);
    TEST_ASSERT_EQUAL_STRING(want[i][3], o.button);
  }
}

static void test_remove_is_offered_for_a_spool()
{
  const Snapshot s = six_slots();
  AssignPicks p;
  AssignOut o;
  assign_begin(p, 1, slot_code(0, 0), 0);
  show(p, s, o);
  TEST_ASSERT_TRUE(o.showRemove && o.removeOn); // without a spool to put in its place
  assign_choose_slot(p, slot_code(0, 1));
  show(p, s, o);
  TEST_ASSERT_FALSE(o.showRemove);

  assign_begin(p, 0, -1, -1); // from Home
  assign_choose_printer(p, 1);
  assign_choose_spool(p);
  show(p, s, o);
  TEST_ASSERT_FALSE(o.showRemove); // no slot chosen
  assign_choose_slot(p, slot_code(0, 0));
  show(p, s, o);
  TEST_ASSERT_TRUE(o.showRemove && o.removeOn && o.btnEnabled);
  show(p, s, o, true); // an assign is under way
  TEST_ASSERT_TRUE(o.showRemove);
  TEST_ASSERT_FALSE(o.removeOn);
  Snapshot unread = s;
  unread.assignedKnown = false;
  show(p, unread, o);
  TEST_ASSERT_FALSE(o.showRemove);
}

static void test_remove_under_way_and_done()
{
  Snapshot s = six_slots();
  AssignPicks p;
  AssignOut o;
  assign_begin(p, 0, -1, -1);
  assign_choose_printer(p, 1);
  assign_choose_spool(p);
  assign_choose_slot(p, slot_code(0, 0));
  assign_sent(p, 0);
  show(p, s, o, false, true);
  TEST_ASSERT_EQUAL_STRING("Removing...", o.removeText);
  TEST_ASSERT_TRUE(o.showRemove);
  TEST_ASSERT_FALSE(o.removeOn || o.btnEnabled || o.tilesLive);

  assign_result(p, Command::UnassignSpool, true, "Spool removed");
  show(p, s, o, false, true); // Bambuddy said yes, and hasn't been read again
  TEST_ASSERT_FALSE(o.showRemove);
  TEST_ASSERT_EQUAL_STRING("", o.tiles[0].color);
  s.assignedCount = 0;
  show(p, s, o);
  TEST_ASSERT_FALSE(o.showRemove);
  TEST_ASSERT_EQUAL_STRING("Spool removed from slot 1", o.hint);
  TEST_ASSERT_EQUAL(AssignHintTone::Ok, o.hintTone);
  TEST_ASSERT_TRUE(o.tiles[0].selected && !o.tiles[0].assigned);
  TEST_ASSERT_EQUAL_STRING("Assign to slot 1", o.button);
  TEST_ASSERT_TRUE(o.btnEnabled);
  assign_choose_spool(p); // the next spool, for the slot just emptied
  show(p, s, o);
  TEST_ASSERT_EQUAL_STRING("Pick a slot, then assign", o.hint);
  TEST_ASSERT_TRUE(o.btnEnabled);
}

static void test_assign_and_remove_results_differ()
{
  const Snapshot s = six_slots();
  AssignPicks p;
  AssignOut o;
  assign_begin(p, 1, slot_code(0, 0), 0);
  assign_sent(p, 0);
  assign_result(p, Command::UnassignSpool, true, "Spool removed");
  show(p, s, o, false, true);
  TEST_ASSERT_EQUAL(AssignDone::Removed, p.done);
  TEST_ASSERT_EQUAL_STRING("Spool removed from slot A1", o.hint);
  TEST_ASSERT_NOT_EQUAL(AssignBtnStyle::Assigned, o.btn);
  TEST_ASSERT_EQUAL_INT(slot_code(0, 0), p.slot);

  assign_choose_spool(p);
  assign_sent(p, 0);
  assign_result(p, Command::AssignSpool, true, "Spool assigned");
  TEST_ASSERT_EQUAL(AssignDone::Assigned, p.done);
  TEST_ASSERT_EQUAL_INT(-1, p.slot);
  TEST_ASSERT_FALSE(p.spool);

  // A failure says why, or which of the two failed, and leaves the slot chosen.
  assign_begin(p, 1, slot_code(0, 0), 0);
  assign_result(p, Command::UnassignSpool, false, "");
  show(p, s, o);
  TEST_ASSERT_EQUAL_STRING("Remove failed", o.hint);
  TEST_ASSERT_EQUAL(AssignHintTone::Fail, o.hintTone);
  TEST_ASSERT_TRUE(o.showRemove && o.removeOn); // to try again
  assign_result(p, Command::AssignSpool, false, nullptr);
  TEST_ASSERT_EQUAL_STRING("Assign failed", p.error);
  assign_result(p, Command::AssignSpool, false, "Slot changed. Check and retry.");
  TEST_ASSERT_EQUAL_STRING("Slot changed. Check and retry.", p.error);
  TEST_ASSERT_EQUAL_INT(slot_code(0, 0), p.slot);
}

void run_filament_tests()
{
  RUN_TEST(test_spool_command_says_why_it_was_not_sent);
  RUN_TEST(test_status_lists_the_slots);
  RUN_TEST(test_assignments_for_this_printer);
  RUN_TEST(test_spool_list_and_pages);
  RUN_TEST(test_spool_colours);
  RUN_TEST(test_spools_by_number);
  RUN_TEST(test_number_pad);
  RUN_TEST(test_a_large_spool_list_is_read_piece_by_piece);
  RUN_TEST(test_spool_requests);
  RUN_TEST(test_assign_nothing_scanned);
  RUN_TEST(test_assign_printer_only);
  RUN_TEST(test_assign_spool_only);
  RUN_TEST(test_assign_both_no_slot);
  RUN_TEST(test_assign_both_slot_picked);
  RUN_TEST(test_assign_just_assigned);
  RUN_TEST(test_assign_pages_six_slots);
  RUN_TEST(test_assign_tiles_need_both_scans);
  RUN_TEST(test_assign_error_and_inflight);
  RUN_TEST(test_assign_words_without_a_reader_or_an_answer);
  RUN_TEST(test_assign_opens_on_one_material);
  RUN_TEST(test_filament_rows);
  RUN_TEST(test_filament_rows_before_assignments_are_known);
  RUN_TEST(test_filament_subtitle_and_pages);
  RUN_TEST(test_assign_from_a_slot_keeps_it);
  RUN_TEST(test_assign_from_home_starts_the_slot_over);
  RUN_TEST(test_assign_follows_the_slot_not_its_place);
  RUN_TEST(test_assign_slot_names_or_numbers);
  RUN_TEST(test_remove_is_offered_for_a_spool);
  RUN_TEST(test_remove_under_way_and_done);
  RUN_TEST(test_assign_and_remove_results_differ);
}
