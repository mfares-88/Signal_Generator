// boards/waveshare_p4_10in/p4_bench.h - the board's bench task (bench image only, D18).
#pragma once

// Creates task sgbench (core 0, priority 1, 4,096 B). False: not created.
bool p4BenchStart();
