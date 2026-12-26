#include "sim/web_pages.h"

#include <cstdio>
#include <cstring>

#include "features/setup/fw_check.h"
#include "features/setup/setup_page.h"

struct StdPage : PageText {
  std::string s;
  using PageText::operator+=;
  PageText &operator+=(const char *text) override
  {
    s += text;
    return *this;
  }
};

int run_web(const std::string &dir)
{
  static const PageChoice printers[] = {{1, "X1C"}, {2, "Workshop H2D left bench"}, {7, "A1 mini <kitchen>"}};
  struct {
    const char *file;
    PageData d;
  } pages[6];
  pages[0].file = "1-first-run";
  pages[1].file = "2-wrong-code";
  pages[1].d.msg = "That code doesn't match the one on the panel's screen.";
  pages[1].d.locked = true;
  pages[2].file = "3-server-unreachable";
  pages[2].d.msg = "Nothing answered at that address. Your previous settings are still saved.";
  pages[2].d.ticket = 42;
  pages[2].d.kind = "e";
  pages[2].d.typedCode = "abcd-efgh";
  pages[2].d.url = "http://192.168.1.50:3700";
  pages[2].d.keySaved = true;
  pages[2].d.printerId = 2;
  pages[2].d.finishAnyway = true;
  pages[3].file = "4-saved";
  pages[3].d.msg = "Saved, and Bambuddy answered. The panel is starting; you can close this page.";
  pages[3].d.kind = "ok";
  pages[3].d.done = true;
  pages[4].file = "5-settings-later";
  // A firmware file for another board, refused: fw_check.cpp's own words.
  static char refused[320];
  FwCheck other;
  snprintf(other.board, sizeof(other.board), "jc4827w543c");
  fw_refusal(refused, sizeof(refused), FwVerdict::OtherBoard, other, "jc4827w543r");
  snprintf(refused + strlen(refused), sizeof(refused) - strlen(refused), " The panel keeps running the firmware it had.");
  pages[5].file = "6-update-refused";
  pages[5].d.msg = refused;
  pages[5].d.kind = "e";
  pages[5].d.typedCode = "abcd-efgh";
  for (int i : {4, 5}) {
    pages[i].d.version = "0.1.0";
    pages[i].d.board = "jc4827w543r";
  }
  for (int i : {3, 4, 5}) {
    pages[i].d.url = "http://192.168.1.50:3700";
    pages[i].d.keySaved = true;
    pages[i].d.printerId = 2;
    pages[i].d.choices = printers;
    pages[i].d.choiceCount = 3;
    pages[i].d.printerName = printers[1].name;
  }
  for (const auto &page : pages) {
    StdPage out;
    setup_page(out, page.d);
    std::string path = dir + "/" + page.file + ".html";
    FILE *f = fopen(path.c_str(), "w");
    if (!f || fwrite(out.s.data(), 1, out.s.size(), f) != out.s.size()) {
      fprintf(stderr, "can't write %s\n", path.c_str());
      return 1;
    }
    fclose(f);
    printf("%s  %u bytes\n", path.c_str(), (unsigned)out.s.size());
  }
  return 0;
}
