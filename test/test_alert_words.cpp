// SPDX-License-Identifier: GPL-3.0-or-later
// Alert words (ui-touch/AlertWords.h): MeshCore Open TAK's matching rules.
// Build: g++ -std=c++17 -Wall -Wextra -I src -o /tmp/test_alert_words test/test_alert_words.cpp
#include "ui-touch/AlertWords.h"

#include <cstdio>
#include <cstring>

using namespace alertwords;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static bool hit(const char* text, const char* words, const char* expect = nullptr) {
  char f[kMaxLen + 1] = "";
  const bool m = match(text, words, nullptr, f, sizeof f);
  if (m && expect && strcmp(f, expect) != 0) {
    std::printf("  matched \"%s\", expected \"%s\" in \"%s\"\n", f, expect, text);
    return false;
  }
  return m;
}

static void testWholeWords() {
  // The app's own examples: "ice" matches "ICE" and "Ice," but not "nice" or "icecream".
  CHECK(hit("ICE sighting downtown", "ice", "ice"));
  CHECK(hit("Saw Ice, near the park", "ice"));
  CHECK(!hit("that was nice", "ice"));
  CHECK(!hit("icecream truck", "ice"));
  CHECK(!hit("ice_cream", "ice"));
  CHECK(!hit("ice2", "ice"));
  CHECK(hit("(ice)", "ice"));
  CHECK(hit("ice", "ice"));
  CHECK(hit("#ice!", "ice"));
  CHECK(hit("ice\xE2\x80\x94now", "ice"));                // em dash beside it
  CHECK(hit("\xF0\x9F\x9A\xA8ice\xF0\x9F\x9A\xA8", "ice"));   // emoji beside it
  CHECK(!hit("caf\xC3\xA9ice", "ice"));                     // a letter (é) beside it
  CHECK(!hit("", "ice"));
  CHECK(!hit("ice", ""));
}

static void testPhrases() {
  CHECK(hit("Road closed at 5th", "road closed", "road closed"));
  CHECK(hit("ROAD   CLOSED", "road closed"));
  CHECK(hit("road\nclosed", "road closed"));
  CHECK(!hit("roadclosed", "road closed"));
  CHECK(!hit("road closedown", "road closed"));
  // The earliest place; there, the longest.
  CHECK(hit("fire alarm now", "fire\nfire alarm", "fire alarm"));
  CHECK(hit("alarm then fire alarm", "fire alarm\nalarm", "alarm"));
}

static void testCase() {
  CHECK(hit("\xC3\x89T\xC3\x89 is here", "\xC3\xA9t\xC3\xA9"));            // ÉTÉ / été
  CHECK(hit("\xD0\x9C\xD0\x98\xD0\xA0", "\xD0\xBC\xD0\xB8\xD1\x80"));      // МИР / мир
  CHECK(hit("\xCE\x9B\xCE\x91\xCE\x9F\xCE\xA3", "\xCE\xBB\xCE\xB1\xCE\xBF\xCF\x83"));   // ΛΑΟΣ / λαοσ
  CHECK(sameWord("Ice", "ICE") && !sameWord("ice", "ices"));
}

static void testGlobalAndOwn() {
  char f[kMaxLen + 1];
  CHECK(match("check the repeater", nullptr, "repeater", f, sizeof f) && !strcmp(f, "repeater"));
  CHECK(match("check the repeater", "check", "repeater", f, sizeof f) && !strcmp(f, "check"));
  CHECK(!match("nothing here", "foo", "bar"));
  CHECK(!match("anything", nullptr, nullptr));
}

static void testLists() {
  char list[kListCap] = "";
  CHECK(add(list, sizeof list, "  Ice  ", kMaxChannel) && !strcmp(list, "Ice"));
  CHECK(!add(list, sizeof list, "ICE", kMaxChannel));          // already there, any capitals
  CHECK(!add(list, sizeof list, "   ", kMaxChannel));          // empty
  CHECK(add(list, sizeof list, "road \t  closed", kMaxChannel) && !strcmp(list, "Ice\nroad closed"));
  CHECK(count(list) == 2);
  char w[kMaxLen + 1];
  CHECK(wordAt(list, 1, w, sizeof w) && !strcmp(w, "road closed"));
  CHECK(!wordAt(list, 2, w, sizeof w));
  for (int i = 0; i < 10; ++i) {
    char x[8];
    snprintf(x, sizeof x, "w%d", i);
    add(list, sizeof list, x, kMaxChannel);
  }
  CHECK(count(list) == kMaxChannel);                            // full
  CHECK(!add(list, sizeof list, "more", kMaxChannel));
  CHECK(remove(list, "ROAD CLOSED") && count(list) == kMaxChannel - 1 && find(list, "road closed") < 0);
  CHECK(remove(list, "Ice") && find(list, "w0") == 0);          // the first
  char last[kMaxLen + 1];
  wordAt(list, count(list) - 1, last, sizeof last);
  CHECK(remove(list, last) && list[strlen(list) - 1] != '\n');  // the last
  CHECK(!remove(list, "absent"));
  while (count(list)) { wordAt(list, 0, w, sizeof w); remove(list, w); }
  CHECK(list[0] == '\0');

  // Long words are cut to kMaxLen bytes, on a character boundary.
  char n[64];
  CHECK(normalize("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz", n, sizeof n) == (size_t)kMaxLen);
  char u[64] = "";
  for (int i = 0; i < 25; ++i) strcat(u, "\xC3\xA9");   // 50 bytes of é
  const size_t ul = normalize(u, n, sizeof n);
  CHECK(ul == 40 && ((unsigned char)n[ul - 1] & 0xC0) == 0x80);
}

int main() {
  testWholeWords();
  testPhrases();
  testCase();
  testGlobalAndOwn();
  testLists();
  if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
  std::printf("alert words: all passed\n");
  return 0;
}
