# Scout: generator RPM path, GPTimer API, stall detection facts (Cycle 14)
Source: scout agent, read-only. Line numbers at commit 6c16d3d. graphify not installed (PEP 668).

## TableCkpGenerator (lib/ckp_gen)
- Decls: setRpm .h:94, onAlarm .h:120 (IRAM_ATTR), reprogramAlarm .h:126.
- State: _table/_slot_count/_table_degrees .h:141-147 (non-volatile). volatile _edge_counter .h:150, _invert_mask, _reverse, _cycle_start_us, _cycle_duration_us .h:150-154. _running .h:163 (non-volatile, not read by ISR). Period not stored; lives only in the alarm register.
- apply .cpp:297-355: validate :302-319; stop only if _running :323-326; memcpy to DRAM :330; publish table :332-339; reset counter/timing :340-342; reprogramAlarm :344; set_raw_count(0)+gptimer_start :349-352.
- setRpm .cpp:361-371: reads _table/_slot_count unguarded; calls reprogramAlarm; no stop.
- reprogramAlarm .cpp:373-395: ticks = slot_period::ticksPerSlot :381; gptimer_set_alarm_action reload 0, auto-reload :386-390; comment :379 "task context only".
- start .cpp:416-443 (set_raw_count(0), start, _running=true); stop .cpp:445-468 (stop, _running=false, bundle low :463-465).
- ISR onAlarm .cpp:501-527: _table[e]^_invert_mask :508; bundle write :512; reverse :515-516; forward wrap :517-522 publishes cycle timing via esp_timer_get_time; stores _edge_counter :524. ISR never reads the period.
- Locks: none in lib/ckp_gen. cfgLock (SweepCompression.cpp:348-351) guards sweep config only, released before setRpm. setRpm (sweep task, prio 2 core 1) vs apply/start/stop (managerTask prio 3 core 1): no mutual exclusion; _slot_count/_table_degrees can be read torn during apply.

## Callers
- main.cpp apply :247, :260 (rollback), :315, :429, :469, :773 — managerTask (prio 3, core 1, :757).
- main.cpp setRpm :292 (MSG_SET_RPM). start/stop :336, :347, boot start :816.
- SweepCompression.cpp:387 setRpm — sweepCompTask (prio 2, core 1, :416-421), 1 ms loop (:340-344).
- captureLoopbackTick from managerTask every 100 ms (main.cpp:279, :594).

## Vendored IDF GPTimer (esp32s3/include/esp_driver_gptimer/include/driver/gptimer.h)
- gptimer_set_raw_count :82 (doc :70-81) ISR-allowed :71; active timer restarts from new value :70.
- gptimer_get_raw_count :100 ISR-safe :89.
- gptimer_set_alarm_action :189 (doc :172-188) ISR-safe :174.
- gptimer_alarm_config_t :165-171: alarm_count u64, reload_count u64 (auto-reload only), flags.auto_reload_on_alarm.
- gptimer_register_event_callbacks :160, before enable; callbacks in ISR context; CACHE_SAFE needs IRAM (:138).
- gptimer_start :240 / gptimer_stop :257 ISR-safe.
- sdkconfig (esp32s3): CONFIG_GPTIMER_CTRL_FUNC_IN_IRAM not set (:1777); CONFIG_GPTIMER_ISR_CACHE_SAFE not set (:1778); CONFIG_GPTIMER_OBJ_CACHE_SAFE=y (:1779); CONFIG_ESP_INTR_IN_IRAM=y (:2084). Arduino precompiled libs: Kconfig cannot be changed from the PlatformIO Arduino build without a custom libs build.
- timer_ll.h:213-223 timer_ll_set_alarm_value; only :217 "fires when counter reaches the value". Behaviour of alarm < current count: NOT documented, unverified.

## Stall detection facts
- CaptureRecorder (GPIO 18 input, CHANGE ISR, armed only during CAPTURE): not a stall detector as-is.
- Generator publishes _cycle_start_us/_cycle_duration_us on each forward wrap (.cpp:517-522); a task can compare age of getCycleStartUs() against expected cycle duration with no new ISR work. Note getCycleStartUs() currently has compression as its only consumer — KEEP it for the stall detector.

## Not verified
- ESP_INTR_FLAG_IRAM on the gptimer ISR; alarm-below-count behaviour; esp_timer_get_time ISR safety.
