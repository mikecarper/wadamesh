// SPDX-License-Identifier: GPL-3.0-or-later
// Alert words: words or phrases that make a channel message count like an
// @mention (its badge, sound, glance and the Mentions list). As MeshCore Open
// TAK's AlertWordsService, on the standalone only: nothing goes over the air.
//
// A word matches whole, any capitals: "ice" matches "ICE," but not "nice" or
// "icecream". A phrase matches as written, words in order, any run of spaces
// between them. Letters, digits and '_' on either side stop a match; so do
// letters in other scripts. Capitals fold for ASCII, Latin-1, Greek and
// Cyrillic.
//
// A list is its words joined by '\n' in a caller's buffer. Header-only, so
// test/test_alert_words.cpp runs this same code on the host.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace alertwords {

constexpr int kMaxLen = 40;        // bytes in one word or phrase
constexpr int kMaxGlobal = 16;     // words for every channel
constexpr int kMaxChannel = 8;     // words of one channel's own
constexpr size_t kListCap = (size_t)kMaxGlobal * (kMaxLen + 1) + 1;   // fits either list

// ---- UTF-8 ----------------------------------------------------------------
// The code point at s (advancing *len bytes); a stray byte reads as itself.
inline uint32_t decode(const char* s, int* len) {
  const uint8_t c = (uint8_t)s[0];
  if (c < 0x80) { *len = 1; return c; }
  int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
  uint32_t cp = n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : n == 4 ? (c & 0x07) : c;
  for (int i = 1; i < n; i++) {
    const uint8_t d = (uint8_t)s[i];
    if ((d & 0xC0) != 0x80) { *len = 1; return c; }
    cp = (cp << 6) | (d & 0x3F);
  }
  *len = n;
  return cp;
}
// The start of the code point before p (p > begin).
inline const char* prevStart(const char* begin, const char* p) {
  const char* q = p - 1;
  while (q > begin && ((uint8_t)*q & 0xC0) == 0x80 && p - q < 4) --q;
  return q;
}

inline bool isSpace(uint32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Part of a word: what may not stand beside a match. ASCII letters, digits and
// '_'; past ASCII, letters of any script, but not punctuation, symbols, arrows,
// box drawing, private-use icons or emoji.
inline bool isWordChar(uint32_t c) {
  if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
  if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA;
  if (c == 0xD7 || c == 0xF7) return false;
  if (c >= 0x2000 && c <= 0x2BFF) return false;   // punctuation, symbols, arrows, shapes, dingbats
  if (c >= 0x3000 && c <= 0x303F) return false;   // CJK punctuation
  if (c >= 0xE000 && c <= 0xF8FF) return false;   // private use (icon fonts)
  if (c >= 0xFE00 && c <= 0xFE0F) return false;   // variation selectors
  if (c >= 0xFE30 && c <= 0xFE4F) return false;
  if (c >= 0xFF00 && c <= 0xFF0F) return false;   // fullwidth punctuation
  if (c >= 0xFF1A && c <= 0xFF20) return false;
  if (c >= 0x1F000) return false;                 // emoji and the rest
  return true;
}

inline uint32_t fold(uint32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;      // Latin-1
  if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) return c + 32;   // Greek
  if (c >= 0x410 && c <= 0x42F) return c + 32;                 // Cyrillic
  if (c >= 0x400 && c <= 0x40F) return c + 80;
  return c;
}

// ---- lists ------------------------------------------------------------------
// [word] trimmed, inner runs of spaces made one, cut to kMaxLen bytes (on a
// character boundary) and trimmed again. Returns its length (0: nothing left).
inline size_t normalize(const char* in, char* out, size_t cap) {
  if (!out || cap == 0) return 0;
  size_t n = 0;
  bool space = false;
  const size_t lim = cap - 1 < (size_t)kMaxLen ? cap - 1 : (size_t)kMaxLen;
  for (const char* p = in ? in : ""; *p;) {
    int l;
    const uint32_t c = decode(p, &l);
    if (isSpace(c)) { space = n > 0; p += l; continue; }
    if (space) {
      if (n + 1 > lim) break;
      out[n++] = ' ';
      space = false;
    }
    if (n + (size_t)l > lim) break;
    memcpy(out + n, p, (size_t)l);
    n += (size_t)l;
    p += l;
  }
  while (n > 0 && out[n - 1] == ' ') --n;
  out[n] = '\0';
  return n;
}

inline int count(const char* list) {
  if (!list || !*list) return 0;
  int n = 1;
  for (const char* p = list; *p; ++p) n += *p == '\n';
  return n;
}

// Word [i] of [list] into out. False past the end.
inline bool wordAt(const char* list, int i, char* out, size_t cap) {
  if (!list || !*list || i < 0 || !out || !cap) return false;
  const char* p = list;
  for (int k = 0; k < i; ++k) {
    p = strchr(p, '\n');
    if (!p) return false;
    ++p;
  }
  const char* e = strchr(p, '\n');
  size_t n = e ? (size_t)(e - p) : strlen(p);
  if (n >= cap) n = cap - 1;
  memcpy(out, p, n);
  out[n] = '\0';
  return true;
}

// Whether [a] and [b] are the same word, any capitals.
inline bool sameWord(const char* a, const char* b) {
  while (*a && *b) {
    int la, lb;
    if (fold(decode(a, &la)) != fold(decode(b, &lb))) return false;
    a += la;
    b += lb;
  }
  return *a == *b;
}

inline int find(const char* list, const char* word) {
  char w[kMaxLen + 1];
  for (int i = 0; wordAt(list, i, w, sizeof w); ++i)
    if (sameWord(w, word)) return i;
  return -1;
}

// Adds [word] (normalized) to [list] (cap bytes). False when it is empty,
// already there, or the list holds [max] words or has no room.
inline bool add(char* list, size_t cap, const char* word, int max) {
  char w[kMaxLen + 1];
  const size_t wl = normalize(word, w, sizeof w);
  if (!wl || count(list) >= max || find(list, w) >= 0) return false;
  const size_t l = strlen(list);
  const size_t need = l + (l ? 1 : 0) + wl + 1;
  if (need > cap) return false;
  if (l) list[l] = '\n';
  memcpy(list + l + (l ? 1 : 0), w, wl + 1);
  return true;
}

// Removes [word] (any capitals). False when it wasn't there.
inline bool remove(char* list, const char* word) {
  const int i = find(list, word);
  if (i < 0) return false;
  char* p = list;
  for (int k = 0; k < i; ++k) p = strchr(p, '\n') + 1;
  char* e = strchr(p, '\n');
  if (e) {
    memmove(p, e + 1, strlen(e + 1) + 1);
  } else if (p > list) {
    p[-1] = '\0';   // the last word: its '\n' goes with it
  } else {
    *p = '\0';
  }
  return true;
}

// ---- matching ---------------------------------------------------------------
// Bytes of [text] from [t] that [word] matches whole, or 0. Spaces in a phrase
// match any run of spaces.
inline size_t matchAt(const char* text, const char* t, const char* word) {
  if (t > text) {
    const char* pv = prevStart(text, t);
    int l;
    if (isWordChar(decode(pv, &l))) return 0;
  }
  const char* p = t;
  for (const char* w = word; *w;) {
    int lw, lt;
    const uint32_t cw = decode(w, &lw);
    if (cw == ' ') {
      if (!*p || !isSpace(decode(p, &lt))) return 0;
      while (*p && isSpace(decode(p, &lt))) p += lt;
      w += lw;
      continue;
    }
    if (!*p) return 0;
    if (fold(decode(p, &lt)) != fold(cw)) return 0;
    p += lt;
    w += lw;
  }
  if (*p) {
    int l;
    if (isWordChar(decode(p, &l))) return 0;
  }
  return (size_t)(p - t);
}

// The first alert word in [text], from [own] then [global] (either may be
// null): at the earliest place one matches, the longest there. Its list
// spelling goes to [found] (may be null). False when none.
inline bool match(const char* text, const char* own, const char* global, char* found = nullptr,
                  size_t found_cap = 0) {
  if (!text || !*text) return false;
  if ((!own || !*own) && (!global || !*global)) return false;
  char w[kMaxLen + 1];
  for (const char* t = text; *t;) {
    int best_len = 0;
    const char* lists[2] = {own, global};
    for (const char* list : lists) {
      if (!list || !*list) continue;
      for (int i = 0; wordAt(list, i, w, sizeof w); ++i) {
        const int wl = (int)strlen(w);
        if (wl <= best_len || !matchAt(text, t, w)) continue;
        best_len = wl;
        if (found && found_cap) {
          strncpy(found, w, found_cap - 1);
          found[found_cap - 1] = '\0';
        }
      }
    }
    if (best_len) return true;
    int l;
    decode(t, &l);
    t += l;
  }
  return false;
}

}  // namespace alertwords
