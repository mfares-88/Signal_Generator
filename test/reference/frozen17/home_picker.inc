static const char* category_for_pattern(const PatternRef* p) {
  if (!p || !p->name_key) return "Other";
  if (strncmp(p->name_key, "dizzy_", 6) == 0) return "Distributor";
  if (p->channel_mask & 0x06) return "Crank+Cam";
  if (p->channel_mask == 0x01) {
    // Heuristic: missing-tooth wheels have name keys containing "_minus_"
    // (e.g. sixty_minus_two, thirty_six_minus_one) or numeric "X_minus_Y".
    if (strstr(p->name_key, "_minus_") != nullptr) return "Missing-tooth";
    return "Angular OEM";
  }
  return "Angular OEM";
}

// ---- Fuzzy search (R3) ----
//
// fzf-lite subsequence scorer. `name_matches_filter` is kept as a thin
// wrapper so the two existing call sites in the dropdown rebuild are
// unchanged; the rebuild itself uses fuzzy_score() to rank rows.

static inline char ci_lower(char c) {
  return (char)tolower((unsigned char)c);
}

// Case-insensitive substring test — lifted from the old matcher loop so we
// don't depend on the non-portable strcasestr.
static bool ci_substr(const char* hay, const char* needle) {
  if (!hay || !needle) return false;
  if (!*needle) return true;
  const size_t nlen = strlen(needle);
  for (const char* p = hay; *p; ++p) {
    size_t i = 0;
    for (; i < nlen; ++i) {
      char a = ci_lower(p[i]);
      char b = ci_lower(needle[i]);
      if (!a || a != b) break;
    }
    if (i == nlen) return true;
  }
  return false;
}

// True if `c` begins a "word" relative to the preceding char `prev`:
// after a separator, or on a digit<->alpha transition.
static inline bool is_word_boundary(char prev, char c) {
  if (prev == '_' || prev == '-' || prev == ' ') return true;
  const bool prev_d = isdigit((unsigned char)prev) != 0;
  const bool cur_d  = isdigit((unsigned char)c) != 0;
  const bool prev_a = isalpha((unsigned char)prev) != 0;
  const bool cur_a  = isalpha((unsigned char)c) != 0;
  if (prev_d && cur_a) return true;
  if (prev_a && cur_d) return true;
  return false;
}

// Case-insensitive subsequence walk of `needle` over `hay`. Returns INT_MIN
// when `needle` is not a subsequence; otherwise a positive-ish score that
// rewards consecutive / word-boundary / start-of-string matches and
// penalises gaps. Allocation-free, O(|hay|).
static int fuzzy_score_one(const char* hay, const char* needle) {
  if (!hay) return INT_MIN;
  if (!needle || !*needle) return 0;

  int score = 0;
  bool prev_matched = false;   // was the previous hay char a match?
  size_t ni = 0;               // index into needle
  const char* h = hay;
  char prev_c = '\0';

  for (size_t hi = 0; h[hi]; ++hi) {
    char hc = ci_lower(h[hi]);
    char nc = ci_lower(needle[ni]);
    if (hc == nc) {
      score += 4;                                  // MATCH
      if (prev_matched) score += 8;                // CONSECUTIVE
      if (hi == 0) score += 12;                     // START-OF-STRING
      else if (is_word_boundary(prev_c, h[hi])) score += 10;  // WORD-BOUNDARY
      prev_matched = true;
      if (!needle[++ni]) return score;             // consumed whole needle
    } else {
      if (prev_matched == false) score -= 1;       // GAP (only between hits)
      prev_matched = false;
    }
    prev_c = h[hi];
  }
  return INT_MIN;  // needle not fully consumed → not a subsequence
}

// Best score over the friendly name and the raw key, with a strong bonus
// when either contains the filter as a contiguous (case-insensitive)
// substring so exact hits rank above scattered subsequences.
static int fuzzy_score(const PatternRef* p, const char* friendly,
                       const char* filter) {
  if (!filter || !*filter) return 0;
  const char* key = p ? p->name_key : nullptr;
  int best = INT_MIN;
  const int sf = fuzzy_score_one(friendly, filter);
  const int sk = fuzzy_score_one(key, filter);
  if (sf > best) best = sf;
  if (sk > best) best = sk;
  if (best == INT_MIN) return INT_MIN;
  if (ci_substr(friendly, filter) || ci_substr(key, filter)) best += 100;
  return best;
}

static bool name_matches_filter(const char* friendly, const char* key,
                                 const char* filter) {
  if (!filter || !*filter) return true;
  // Wrapper over the scorer so existing call sites stay unchanged: a row
  // matches iff the filter is a (fuzzy) subsequence of name or key.
  PatternRef tmp{};
  tmp.name_key = key;
  return fuzzy_score(&tmp, friendly, filter) > INT_MIN;
}

// One scored dropdown candidate. Kept tiny + plain-old-data so the working
// array below can live in .bss (see note on the static array).
struct Cand {
  int16_t     idx;    // builtin index (>= 0) or saved row (-2 - k); never a header
  int         score;  // fuzzy_score(); 0 when no filter is active
  const char* label;  // friendly name (or raw key) — .rodata, or s_saved for SAVED rows
};

static void rebuild_pattern_dropdown_options(const char* filter) {
  if (!dd_patterns) return;
  // Build options string in 4 category-ordered passes, ranking rows within
  // each category by fuzzy score when a filter is active.
  static char opts[4096];
  size_t off = 0;
  s_pattern_dd_entry_count = 0;

  // Scratch candidate buffer for the current category. STATIC on purpose:
  // ~136 * 16 B ≈ 2.2 KB belongs in .bss, NOT on the 8 KB loopTask stack
  // that LVGL event dispatch already burdens.
  static Cand cands[UI_PATTERN_DD_CAP];

  const char* cats[] = { "SAVED", "Distributor", "Missing-tooth", "Crank+Cam", "Angular OEM" };
  const size_t n = PatternLibrary::builtinCount();
  const bool has_filter = (filter && *filter);

  for (int ci = 0; ci < 5; ++ci) {
    // Collect (and score) every matching pattern in this category.
    int cand_count = 0;
    if (ci == 0) {
      // SAVED rows first, so the capacity cuts never remove them. Row label =
      // the key; the filter applies to keys.
      for (int k = 0; k < (int)s_saved.count && k < (int)app::kSavedMax; ++k) {
        const char* key = s_saved.entry[k].key;
        const int score = fuzzy_score(nullptr, key, filter);
        if (score == INT_MIN) continue;
        if (cand_count >= UI_PATTERN_DD_CAP) break;
        cands[cand_count].idx   = (int16_t)(-2 - k);
        cands[cand_count].score = score;
        cands[cand_count].label = key;
        ++cand_count;
      }
    }
    for (size_t i = 0; ci > 0 && i < n; ++i) {
      const PatternRef* p = PatternLibrary::builtinByIndex(i);
      if (!p) continue;
      if (strcmp(category_for_pattern(p), cats[ci]) != 0) continue;
      const char* friendly = PatternLibrary::friendlyName(p->name_key);
      const char* label = friendly ? friendly : p->name_key;
      if (!label) continue;
      const int score = fuzzy_score(p, friendly, filter);  // 0 when no filter
      if (score == INT_MIN) continue;                       // not a match
      if (cand_count >= UI_PATTERN_DD_CAP) break;
      cands[cand_count].idx   = (int16_t)i;
      cands[cand_count].score = score;
      cands[cand_count].label = label;
      ++cand_count;
    }
    if (cand_count == 0) continue;

    // When filtering, insertion-sort descending by score (stable: equal
    // scores keep library order). With no filter, all scores are 0 so the
    // list stays in its current, stable library order — skip the sort.
    if (has_filter) {
      for (int a = 1; a < cand_count; ++a) {
        const Cand key = cands[a];
        int b = a - 1;
        while (b >= 0 && cands[b].score < key.score) {
          cands[b + 1] = cands[b];
          --b;
        }
        cands[b + 1] = key;
      }
    }

    // Header row (maps to -1). Preserve the existing capacity guard.
    if (s_pattern_dd_entry_count >= UI_PATTERN_DD_CAP) break;
    if (off > 0 && off + 1 < sizeof(opts)) opts[off++] = '\n';
    {
      const char* hdr_prefix = "-- ";
      const char* hdr_suffix = " --";
      const size_t need = strlen(hdr_prefix) + strlen(cats[ci]) + strlen(hdr_suffix);
      if (off + need + 1 >= sizeof(opts)) break;
      memcpy(opts + off, hdr_prefix, strlen(hdr_prefix)); off += strlen(hdr_prefix);
      memcpy(opts + off, cats[ci], strlen(cats[ci]));    off += strlen(cats[ci]);
      memcpy(opts + off, hdr_suffix, strlen(hdr_suffix)); off += strlen(hdr_suffix);
    }
    s_pattern_dd_to_builtin[s_pattern_dd_entry_count++] = -1;

    // Emit labels and the builtin map in the SAME (ranked) order.
    for (int k = 0; k < cand_count; ++k) {
      if (s_pattern_dd_entry_count >= UI_PATTERN_DD_CAP) break;
      const char* label = cands[k].label;
      const size_t lab_len = strlen(label);
      if (off + 1 + lab_len + 1 >= sizeof(opts)) break;
      opts[off++] = '\n';
      memcpy(opts + off, label, lab_len);
      off += lab_len;
      s_pattern_dd_to_builtin[s_pattern_dd_entry_count++] = cands[k].idx;
    }
  }
  if (off < sizeof(opts)) opts[off] = '\0';
  else opts[sizeof(opts) - 1] = '\0';

  lv_dropdown_set_options(dd_patterns, opts);
}

