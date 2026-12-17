static void on_wave_tick(lv_timer_t* t) {
  LV_UNUSED(t);
  if (!canvas_wave) return;
  // Single render path (E-wave-8): input cbs (zoom/pan/pause) set s_wave_dirty.
  // When paused the image is static, so only redraw on an explicit dirty;
  // when running the cursor advances every tick, so always redraw and clear
  // the flag. Bounded cost either way (w cols x 3 lanes, all clamped).
  if (s_wave_paused && !s_wave_dirty) return;
  s_wave_dirty = false;
  lv_draw_buf_t* db = lv_canvas_get_draw_buf(canvas_wave);
  if (!db || !db->data) return;
  const WaveSrc p = wave_source();
  if (!p.table || p.slot_count == 0) return;

  const int w = (int)db->header.w;
  const int h = (int)db->header.h;
  if (w <= 0 || h <= 0) return;
  if (db->header.cf != LV_COLOR_FORMAT_NATIVE) return;  // RGB565 only

  // Pre-pack colors once (lv_color_to_u16 takes an lv_color_t struct, so the
  // hex literals must go through lv_color_hex first).
  const uint16_t bg_c = lv_color_to_u16(lv_color_hex(0x0B1020));
  const uint16_t lane_c[3] = {
    lv_color_to_u16(lv_color_hex(0x00E5FF)),
    lv_color_to_u16(lv_color_hex(0xFFB020)),
    lv_color_to_u16(lv_color_hex(0x7CFFB0)),
  };
  const uint16_t cursor_c = lv_color_to_u16(lv_color_hex(0xFF4060));
  const uint8_t lane_bits[3] = { 0x01, 0x02, 0x04 };

  wave_clear(db, bg_c);

  const int lane_h = h / 3;
  // Clamp slot_count to the DSL cap (4096). slot_count is uint16_t so it can
  // legally exceed the cap; the int64_t products below are sized for the cap.
  int slot_count = (int)p.slot_count;
  if (slot_count > 4096) slot_count = 4096;
  if (slot_count <= 0) { lv_obj_invalidate(canvas_wave); return; }

  // Unified column->slot map (E-wave-3). All slot-space math in 1/256-slot
  // fixed point; int64_t guards slot_count*256*256 and x*visible products
  // (ESP32 int==long==32-bit). At zoom=256 (1.0x) visible==slot_count<<8 so
  // the full wheel fills the full width for all 3 lanes (Ref5a).
  const int zoom = (s_wave_zoom_x256 >= 256 ? s_wave_zoom_x256 : 256);
  const long long full     = (long long)slot_count << 8;       // total span, x256
  long long visible        = (long long)slot_count * 256 * 256 / zoom;  // x256
  if (visible < 1) visible = 1;
  if (visible > full) visible = full;
  long long left = s_wave_panL_x256;
  const long long max_left = full - visible;
  if (left < 0) left = 0;
  if (left > max_left) left = max_left;
  if (visible >= full) left = 0;
  // Persist the clamped pan so input cbs and the cursor share one window.
  s_wave_panL_x256 = (long)left;

  for (int lane = 0; lane < 3; ++lane) {
    if (!(s_wave_lane_mask & lane_bits[lane])) continue;
    const uint16_t c = lane_c[lane];
    const int y_lo = lane * lane_h + lane_h - 4;   // logic LOW row
    const int y_hi = lane * lane_h + 4;            // logic HIGH row
    int prev_y = y_lo;

    for (int x = 0; x < w; ++x) {
      // Map this column to a slot range [s0..s1] via the unified window.
      int s0 = (int)((left + (long long)x       * visible / w) >> 8);
      int s1 = (int)((left + (long long)(x + 1) * visible / w) >> 8) - 1;
      if (s1 < s0) s1 = s0;
      if (s0 < 0) s0 = 0;
      if (s0 >= slot_count) break;
      if (s1 >= slot_count) s1 = slot_count - 1;

      // Envelope over the slot range: any HIGH / any LOW.
      bool any_hi = false, any_lo = false;
      for (int s = s0; s <= s1; ++s) {
        if (p.table[s] & lane_bits[lane]) any_hi = true;
        else any_lo = true;
        if (any_hi && any_lo) break;
      }
      const int y = any_hi ? y_hi : y_lo;

      // 2 px vertical edge on level change.
      if (x > 0 && y != prev_y) {
        wave_vfill(db, x,     prev_y, y, c);
        wave_vfill(db, x + 1, prev_y, y, c);
      }
      // 2 px horizontal level for this column.
      wave_hfill(db, y,     x, x, c);
      wave_hfill(db, y + 1, x, x, c);
      // Sub-pixel toggling within the range: draw the full envelope.
      if (any_hi && any_lo) {
        wave_vfill(db, x, y_hi, y_lo, c);
      }
      prev_y = y;
    }
  }

  // Cursor — 1 px, through the same window (E-wave-4). When paused it sticks at
  // the frozen slot; lanes are always static-from-table.
  const uint16_t cur = s_wave_paused ? s_wave_frozen_cursor : wave_edge();
  if (cur < slot_count) {
    const long long cur_x256 = (long long)cur << 8;
    if (cur_x256 >= left && cur_x256 < left + visible) {
      int cx = (int)(((cur_x256 - left) * w) / visible);
      if (cx < 0) cx = 0;
      if (cx > w - 1) cx = w - 1;
      wave_vfill(db, cx, 0, h - 1, cursor_c);
    }
  }

  lv_obj_invalidate(canvas_wave);
}
