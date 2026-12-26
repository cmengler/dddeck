// The settings web page, and the check of an uploaded firmware.
#include "support.h"
#include "tests.h"

#include <cstring>
#include <string>

#include "features/setup/fw_check.h"
#include "features/setup/setup_page.h"

struct TextPage : PageText {
  std::string s;
  using PageText::operator+=;
  PageText &operator+=(const char *text) override
  {
    s += text;
    return *this;
  }
};

static bool has(const TextPage &p, const char *part) { return p.s.find(part) != std::string::npos; }

// What Bambuddy or the person typed goes into the page as text, never as markup.
static void test_settings_page_escapes_what_it_is_given()
{
  static const PageChoice printers[] = {{7, "A1 <mini> & \"co\""}};
  PageData d;
  d.typedCode = "'><script>";
  d.url = "http://x/\"onfocus=\"y";
  d.choices = printers;
  d.choiceCount = 1;
  d.printerId = 7;
  d.printerName = printers[0].name;
  TextPage p;
  setup_page(p, d);
  TEST_ASSERT_FALSE(has(p, "'><script>"));
  TEST_ASSERT_TRUE(has(p, "&#39;&gt;&lt;script&gt;"));
  TEST_ASSERT_FALSE(has(p, "\"onfocus=\"y"));
  TEST_ASSERT_FALSE(has(p, "<mini>"));
  TEST_ASSERT_TRUE(has(p, "A1 &lt;mini&gt; &amp; &quot;co&quot;</option>"));
  TEST_ASSERT_TRUE(has(p, "<title>Deckbuddy: A1 &lt;mini&gt;")); // which panel this page belongs to
}

static void test_settings_page_states()
{
  PageData d;
  TextPage first;
  setup_page(first, d);
  TEST_ASSERT_TRUE(has(first, "action='/save'"));
  TEST_ASSERT_TRUE(has(first, "from Bambuddy's settings")); // no key yet
  TEST_ASSERT_FALSE(has(first, "action='/finish'"));       // only offered when Bambuddy didn't accept
  TEST_ASSERT_FALSE(has(first, "Firmware"));               // no version given, none shown
  TEST_ASSERT_FALSE(has(first, "action='/update'"));       // no build name given, no update offered

  d.locked = true;
  d.url = "http://private.example";
  d.printerId = 42;
  d.keySaved = true;
  TextPage locked;
  setup_page(locked, d);
  TEST_ASSERT_TRUE(has(locked, "name='code'"));
  TEST_ASSERT_FALSE(has(locked, "private.example"));
  TEST_ASSERT_FALSE(has(locked, "action='/save'"));
  TEST_ASSERT_FALSE(has(locked, "42"));
  d.locked = false;
  d.version = "1.2.3";
  TextPage versioned;
  setup_page(versioned, d);
  TEST_ASSERT_TRUE(has(versioned, "<small>Firmware 1.2.3</small></body>"));

  d.board = "jc4827w543r";
  TextPage updatable;
  setup_page(updatable, d);
  TEST_ASSERT_TRUE(has(updatable, "version <b>1.2.3</b>, build <b>jc4827w543r</b>"));
  TEST_ASSERT_TRUE(has(updatable, "deckbuddy-&lt;version&gt;-jc4827w543r-app.bin")); // which file to pick
  TEST_ASSERT_TRUE(has(updatable, "Not the <code>-full.bin</code>"));
  TEST_ASSERT_TRUE(has(updatable, "href='https://github.com/cmengler/deckbuddy/releases'"));
  TEST_ASSERT_TRUE(has(updatable, "application/octet-stream"));
  TEST_ASSERT_TRUE(has(updatable, "name='fw' type='file'"));
  // The code goes in the address, where the panel can read it before the file arrives.
  TEST_ASSERT_TRUE(has(updatable, "fetch('/update?code='+encodeURIComponent("));
  TEST_ASSERT_TRUE(updatable.s.find("action='/update'") > updatable.s.find("action='/save'")); // below the settings
  d.board = "x<y";
  TextPage odd;
  setup_page(odd, d);
  TEST_ASSERT_FALSE(has(odd, "x<y"));
  d.board = "jc4827w543r";

  d.keySaved = true;
  d.finishAnyway = true;
  TextPage refused;
  setup_page(refused, d);
  TEST_ASSERT_TRUE(has(refused, "saved; leave blank to keep it")); // the key itself is never in the page
  TEST_ASSERT_TRUE(has(refused, "action='/finish'"));

  d.msg = "Saved.";
  d.kind = "ok";
  d.done = true;
  TextPage done;
  setup_page(done, d);
  TEST_ASSERT_TRUE(has(done, "Saved."));
  TEST_ASSERT_FALSE(has(done, "<form")); // nothing left to fill in
}

static const size_t ROOM = 0x1E0000; // an application slot

// A pretend firmware file: starts like an application, with `text` somewhere in the filler.
static std::string image_with(const std::string &text, size_t at = 3000, size_t size = 9000)
{
  std::string f(size, '\x5a');
  f[0] = '\xE9';
  f.replace(at, text.size(), text);
  return f;
}

static FwCheck scan(const std::string &file, size_t piece = 1436)
{
  FwCheck c;
  for (size_t i = 0; i < file.size(); i += piece)
    fw_check_feed(c, (const uint8_t *)file.data() + i, std::min(piece, file.size() - i));
  return c;
}

static void test_firmware_check_finds_the_board()
{
  FwCheck c = scan(image_with(FW_BOARD_MARKER "jc4827w543r;"));
  TEST_ASSERT_TRUE(c.found);
  TEST_ASSERT_EQUAL_STRING("jc4827w543r", c.board);
  TEST_ASSERT_EQUAL(FwVerdict::Ok, fw_check_end(c, "jc4827w543r", ROOM));
  TEST_ASSERT_EQUAL(FwVerdict::OtherBoard, fw_check_end(c, "jc4827w543c", ROOM));
  TEST_ASSERT_EQUAL(FwVerdict::OtherBoard, fw_check_end(c, "jc4827w543r-v2", ROOM)); // the whole name counts
  TEST_ASSERT_EQUAL(FwVerdict::TooBig, fw_check_end(c, "jc4827w543r", 8999));
  TEST_ASSERT_EQUAL(FwVerdict::Ok, fw_check_end(c, "jc4827w543r", 9000));

  // As it sits in a real image: between other strings, each ending in a zero byte.
  std::string between = std::string("abc\0", 4) + FW_BOARD_MARKER "esp32-3248s035c;" + std::string("\0def", 4);
  c = scan(image_with(between));
  TEST_ASSERT_EQUAL_STRING("esp32-3248s035c", c.board);

  // The firmware also holds the marker alone, where this check looks for it; the name counts.
  c = scan(image_with(std::string(FW_BOARD_MARKER "\0", sizeof(FW_BOARD_MARKER)) + "zz" FW_BOARD_MARKER "jc2432w328c;"));
  TEST_ASSERT_EQUAL_STRING("jc2432w328c", c.board);
  // A marker that starts inside something marker-like.
  c = scan(image_with("dddeck-dddeck-board:" FW_BOARD_MARKER "wt32-sc01;"));
  TEST_ASSERT_EQUAL_STRING("wt32-sc01", c.board);
  c = scan(image_with("dd" FW_BOARD_MARKER "wt32-sc01;"));
  TEST_ASSERT_EQUAL_STRING("wt32-sc01", c.board);
  // The first complete stamp is the one.
  c = scan(image_with(FW_BOARD_MARKER "one;" FW_BOARD_MARKER "two;"));
  TEST_ASSERT_EQUAL_STRING("one", c.board);
}

// The web server hands the file over in pieces of its own choosing: wherever the cut falls,
// through the marker or through the name, the result is the same.
static void test_firmware_check_across_pieces()
{
  const std::string stamp = FW_BOARD_MARKER "jc4827w543c;";
  const size_t at = 100;
  std::string file = image_with(stamp, at, 300);
  for (size_t cut = at - 1; cut <= at + stamp.size() + 1; cut++) {
    FwCheck c;
    fw_check_feed(c, (const uint8_t *)file.data(), cut);
    fw_check_feed(c, (const uint8_t *)file.data() + cut, file.size() - cut);
    TEST_ASSERT_TRUE_MESSAGE(c.found, std::to_string(cut).c_str());
    TEST_ASSERT_EQUAL_STRING("jc4827w543c", c.board);
    TEST_ASSERT_EQUAL_UINT(300, c.size);
  }
  for (size_t piece : {1, 2, 3, 7, 21, 22, 64}) {
    FwCheck c = scan(file, piece);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("jc4827w543c", c.board, std::to_string(piece).c_str());
  }
}

static void test_firmware_check_refuses()
{
  // No stamp: some other ESP32 program, or a file cut short.
  FwCheck c = scan(image_with("nothing to see"));
  TEST_ASSERT_FALSE(c.found);
  TEST_ASSERT_EQUAL(FwVerdict::NoStamp, fw_check_end(c, "jc4827w543r", ROOM));

  // The marker at the very end, with the name missing, unfinished, or not a name.
  for (const char *tail : {FW_BOARD_MARKER, FW_BOARD_MARKER "jc4827w54", "dddeck-boa", FW_BOARD_MARKER ";",
                           FW_BOARD_MARKER "jc4827 w543r;", FW_BOARD_MARKER "a-name-much-too-long-to-be-a-build-of-ours;"}) {
    std::string t = tail;
    c = scan(image_with(t, 9000 - t.size()));
    TEST_ASSERT_FALSE_MESSAGE(c.found, tail);
    TEST_ASSERT_EQUAL(FwVerdict::NoStamp, fw_check_end(c, "jc4827w543r", ROOM));
  }

  // A -full.bin starts with blank flash; it is refused by its first byte, whatever else it holds.
  std::string full = image_with(FW_BOARD_MARKER "jc4827w543r;");
  full[0] = '\xFF';
  c = scan(full);
  TEST_ASSERT_EQUAL(FwVerdict::FullBin, fw_check_start(c));
  TEST_ASSERT_EQUAL(FwVerdict::FullBin, fw_check_end(c, "jc4827w543r", ROOM));
  full[0] = 'P'; // a zip, say
  c = scan(full);
  TEST_ASSERT_EQUAL(FwVerdict::NotImage, fw_check_start(c));
  TEST_ASSERT_EQUAL(FwVerdict::NotImage, fw_check_end(c, "jc4827w543r", ROOM));
  TEST_ASSERT_EQUAL(FwVerdict::Empty, fw_check_start(FwCheck()));
  TEST_ASSERT_EQUAL(FwVerdict::Empty, fw_check_end(FwCheck(), "jc4827w543r", ROOM));
  c = FwCheck();
  fw_check_feed(c, (const uint8_t *)"", 0); // an empty piece is not the start
  fw_check_feed(c, (const uint8_t *)"\xE9", 1);
  TEST_ASSERT_EQUAL(FwVerdict::Ok, fw_check_start(c));
}

// What the page says: which board the file is for and which this panel is, and for a -full.bin,
// which file to take instead.
static void test_firmware_refusal_says_why()
{
  char why[240];
  FwCheck c = scan(image_with(FW_BOARD_MARKER "jc4827w543c;"));
  fw_refusal(why, sizeof(why), FwVerdict::OtherBoard, c, "jc4827w543r");
  TEST_ASSERT_NOT_NULL(strstr(why, "is for jc4827w543c; this panel is jc4827w543r"));
  fw_refusal(why, sizeof(why), FwVerdict::FullBin, c, "jc4827w543r");
  TEST_ASSERT_NOT_NULL(strstr(why, "Pick the -app.bin"));
  TEST_ASSERT_NOT_NULL(strstr(why, "-jc4827w543r-app.bin"));
  fw_refusal(why, sizeof(why), FwVerdict::Ok, c, "jc4827w543r");
  TEST_ASSERT_EQUAL_STRING("", why);
  // The longest names there can be still fit, and every refusal says something.
  const char *longest = "a-name-as-long-as-a-build-can-b";
  TEST_ASSERT_EQUAL_UINT(sizeof(c.board) - 1, strlen(longest));
  c = scan(image_with(std::string(FW_BOARD_MARKER) + longest + ";"));
  TEST_ASSERT_EQUAL_STRING(longest, c.board);
  for (FwVerdict v : {FwVerdict::Empty, FwVerdict::FullBin, FwVerdict::NotImage, FwVerdict::TooBig, FwVerdict::NoStamp,
                      FwVerdict::OtherBoard}) {
    fw_refusal(why, sizeof(why), v, c, longest);
    TEST_ASSERT_TRUE(strlen(why) > 10 && strlen(why) < sizeof(why) - 1);
    TEST_ASSERT_NULL(strchr(why, '<')); // goes into the page as it is
  }
}

void run_setup_tests()
{
  RUN_TEST(test_settings_page_escapes_what_it_is_given);
  RUN_TEST(test_settings_page_states);
  RUN_TEST(test_firmware_check_finds_the_board);
  RUN_TEST(test_firmware_check_across_pieces);
  RUN_TEST(test_firmware_check_refuses);
  RUN_TEST(test_firmware_refusal_says_why);
}
