  // ---- Restore last applied pattern from NVS ----
  gCfg.rpm = s_settings.rpm;
  const PatternRef* p = nullptr;
  if (s_settings.pattern_key[0] != '\0') {
    p = PatternLibrary::findByKey(s_settings.pattern_key);
  }
  if (!p) {
    p = PatternLibrary::builtinByIndex(0);
  }
  if (p && applyChecked(*p, gCfg.rpm)) {
    gActivePattern = p;
    if (p->name_key) {
      strncpy(s_settings.pattern_key, p->name_key, sizeof(s_settings.pattern_key) - 1);
      s_settings.pattern_key[sizeof(s_settings.pattern_key) - 1] = '\0';
    }
    // Locate the index for UI sync (linear search; 64 entries max).
    const int bidx = builtinIndexOf(p);
    if (bidx >= 0) {
      gPatternIdx = (uint8_t)bidx;
    }
    // Table record, state, saved list (plan 16 §6.6 item 3); the UI is told
    // when the list or its active row changed (item 4).
    if (publishActive()) ui_update_saved();
  } else {
    // The saved list is published once at boot either way (item 4).
    if (publishSaved()) ui_update_saved();
    ui_show_error("Restore pattern failed");
  }

  // ---- Restore sweep from NVS ----
  {
    SweepConfig sc{};
    sc.low_rpm        = s_settings.sweep_low_rpm;
    sc.high_rpm       = s_settings.sweep_high_rpm;
    sc.mode           = (SweepMode)s_settings.sweep_mode;
    sc.interval_us    = s_settings.sweep_interval_us;
    sc.waypoints      = nullptr;
    sc.waypoint_count = 0;
    sweepSet(sc);
  }

  // ---- Restore invert mask + start ----
  gGen.setInverted(s_settings.invert_mask);
  gInverted = ((s_settings.invert_mask & 0x01u) != 0);

  const GenError startErr = gGen.startR();   // this call's reason (plan 15 D15)
  // The engine's own flag, not the call result (cycle 14, rev 2). This is
  // setup()'s one write of gRunning.
  gRunning = gGen.isRunning();
  if (startErr != GenError::OK) {
    Serial.printf("[boot] start failed: %s\n", genErrorString(startErr));
  }
  // setup()'s last commit of the state, before the serial CLI starts (plan 15 I8).
  publishState();

  // ---- Serial CLI ----
