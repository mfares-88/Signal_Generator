# Cycle 15 diff refuter: isr-timing (saved by orchestrator)

Result: no findings.
1. onAlarm source identical to onAlarm.base.src; listing of current ELF identical to onAlarm.base.dis and to cycle14 G9b ELF (47 lines); member offsets visible in listing unchanged (17,20,24,28,30,31,32,36,48).
2. nm -S both ELFs: onAlarm 403754d0/0x7a; dedic_gpio_bundle_write 4037a250/0x1b, esp_timer_get_time 40377920/0x16, gptimer_default_isr 4037a408/0x84 unchanged, IRAM; gGenInstance .bss 0xd8 both; new s_log file-scope pointer in DRAM (3fcaeb40), not a member.
3. Every genLog call is in begin() before _initialized or after leave() (lines 474, 591, 619 after leave at 471, 588, 616); none between enter/leave; GenLog.cpp: 128-B stack buffer, one sink->write, no heap.
4. objdump call order old vs new: setRpm→setRpmR enter,__udivdi3,programPeriod,leave (threshold movi 0x2e3 = 739 still present; refusal increments _reject_count, no timer touch); start/stop/apply same order (Print::printf→genLog after leave); programPeriod/armTimer sizes 0xd2/0xeb unchanged (not byte-compared).
5. Sweep.cpp vs SweepCompression.cpp: 2 lines (comment, include).
Out-of-lens note (races, unverified): main.cpp:557 SetRpm now calls publishState() (state mutex, portMAX_DELAY) between setRpmR and sweepSetBaseRpm — widens a pre-existing window where the sweep task can apply a target from the old base RPM.
Hardware-deferred: edge timing/jitter (PicoScope).
