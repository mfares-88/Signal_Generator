// PickerModel.cpp - the cycle-16 picker rules (category rule, fzf-lite scorer, ranking) as data.
// Moved from lib/ui_lvgl/screens_base/screen_home.cpp at fc6ca9f; test_ui_picker compares it with
// that text (test/reference/frozen17/home_picker.inc) for every filter it tries.
#include "PickerModel.h"

#include <ctype.h>
#include <limits.h>
#include <string.h>

namespace ui {

namespace {

inline char ciLower(char c) { return (char)tolower((unsigned char)c); }

bool ciSubstr(const char* hay, const char* needle) {
  if (!hay || !needle) return false;
  if (!*needle) return true;
  const size_t nlen = strlen(needle);
  for (const char* p = hay; *p; ++p) {
    size_t i = 0;
    for (; i < nlen; ++i) {
      const char a = ciLower(p[i]);
      const char b = ciLower(needle[i]);
      if (!a || a != b) break;
    }
    if (i == nlen) return true;
  }
  return false;
}

// After a separator, or on a digit<->alpha transition.
inline bool isWordBoundary(char prev, char c) {
  if (prev == '_' || prev == '-' || prev == ' ') return true;
  const bool prev_d = isdigit((unsigned char)prev) != 0;
  const bool cur_d  = isdigit((unsigned char)c) != 0;
  const bool prev_a = isalpha((unsigned char)prev) != 0;
  const bool cur_a  = isalpha((unsigned char)c) != 0;
  return (prev_d && cur_a) || (prev_a && cur_d);
}

// Case-insensitive subsequence walk of `needle` over `hay`; INT_MIN when it is not a subsequence.
int scoreOne(const char* hay, const char* needle) {
  if (!hay) return INT_MIN;
  if (!needle || !*needle) return 0;
  int score = 0;
  bool prev_matched = false;
  size_t ni = 0;
  char prev_c = '\0';
  for (size_t hi = 0; hay[hi]; ++hi) {
    const char hc = ciLower(hay[hi]);
    const char nc = ciLower(needle[ni]);
    if (hc == nc) {
      score += 4;                                           // match
      if (prev_matched) score += 8;                         // consecutive
      if (hi == 0) score += 12;                             // start of string
      else if (isWordBoundary(prev_c, hay[hi])) score += 10;  // word boundary
      prev_matched = true;
      if (!needle[++ni]) return score;
    } else {
      if (!prev_matched) score -= 1;                        // gap, only between hits
      prev_matched = false;
    }
    prev_c = hay[hi];
  }
  return INT_MIN;
}

int s_score[kPickRowsMax];   // scores of the section being built (static: the frame limit is 512 B)

}  // namespace

int pickScore(const char* label, const char* alt, const char* filter) {
  if (!filter || !*filter) return 0;
  int best = INT_MIN;
  const int a = scoreOne(label, filter);
  const int b = scoreOne(alt, filter);
  if (a > best) best = a;
  if (b > best) best = b;
  if (best == INT_MIN) return INT_MIN;
  if (ciSubstr(label, filter) || ciSubstr(alt, filter)) best += 100;
  return best;
}

uint8_t pickBuiltinSection(const char* key, uint8_t channel_mask) {
  if (!key) return 4;
  if (strncmp(key, "dizzy_", 6) == 0) return 1;
  if (channel_mask & 0x06) return 3;
  if (channel_mask == 0x01 && strstr(key, "_minus_") != nullptr) return 2;
  return 4;
}

void pickBuild(PickModel* m, const PickItem* items, size_t n, const char* const* section_titles,
               uint8_t section_count, const char* filter) {
  m->count = 0;
  if (!items) return;
  const bool has_filter = filter && *filter;
  size_t count = 0;
  for (uint8_t s = 0; s < section_count; ++s) {
    if (count + 2 > kPickRowsMax) break;                     // no room for a header and one row
    const size_t start = count;
    size_t pos = start + 1;                                  // rows follow the header slot
    for (size_t i = 0; i < n && pos < kPickRowsMax; ++i) {
      const PickItem& it = items[i];
      if (it.section != s || !it.label) continue;
      const int score = pickScore(it.label, it.alt, filter);
      if (score == INT_MIN) continue;
      s_score[pos] = score;
      m->rows[pos] = PickRow{it.kind, s, it.index, it.label};
      ++pos;
    }
    if (pos == start + 1) continue;                          // no match: no header
    if (has_filter) {                                        // stable insertion sort, highest first
      for (size_t a = start + 2; a < pos; ++a) {
        const PickRow row = m->rows[a];
        const int sc = s_score[a];
        size_t b = a;
        while (b > start + 1 && s_score[b - 1] < sc) {
          m->rows[b] = m->rows[b - 1];
          s_score[b] = s_score[b - 1];
          --b;
        }
        m->rows[b] = row;
        s_score[b] = sc;
      }
    }
    m->rows[start] = PickRow{RowKind::Header, s, -1, section_titles ? section_titles[s] : ""};
    count = pos;
  }
  m->count = (uint16_t)count;
}

int pickFind(const PickModel* m, RowKind kind, int16_t index) {
  if (!m) return -1;
  for (uint16_t r = 0; r < m->count; ++r)
    if (m->rows[r].kind == kind && m->rows[r].index == index) return r;
  return -1;
}

int pickNextSelectable(const PickModel* m, int row) {
  if (!m) return -1;
  for (int r = row < 0 ? 0 : row; r < (int)m->count; ++r)
    if (m->rows[r].kind != RowKind::Header) return r;
  return -1;
}

size_t pickOptions(const PickModel* m, const char* const* section_titles, char* dst, size_t cap) {
  if (!dst || cap == 0) return 0;
  dst[0] = '\0';
  if (!m) return 0;
  size_t off = 0, rows = 0;
  for (uint16_t r = 0; r < m->count; ++r) {
    const PickRow& row = m->rows[r];
    const bool header = row.kind == RowKind::Header;
    const char* text = header && section_titles ? section_titles[row.section] : row.label;
    if (!text) text = "";
    const size_t tl = strlen(text);
    const size_t need = (r > 0 ? 1 : 0) + tl + (header ? 6 : 0);   // '\n', text, "-- " and " --"
    if (off + need >= cap) break;                                  // whole rows only, NUL kept
    if (r > 0) dst[off++] = '\n';
    if (header) { memcpy(dst + off, "-- ", 3); off += 3; }
    memcpy(dst + off, text, tl);
    off += tl;
    if (header) { memcpy(dst + off, " --", 3); off += 3; }
    dst[off] = '\0';
    ++rows;
  }
  return rows;
}

const char* pickActiveName(const char* stored_active, const char* saved_active, const char* builtin_label) {
  if (stored_active && *stored_active) return stored_active;
  if (saved_active && *saved_active) return saved_active;
  if (builtin_label && *builtin_label) return builtin_label;
  return "";
}

}  // namespace ui
