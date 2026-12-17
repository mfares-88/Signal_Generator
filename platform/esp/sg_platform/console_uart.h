// platform/esp/sg_platform/console_uart.h - the console UART (plan 21 §6.4, D13).
//
// UART0 through the board's USB-UART bridge, at CONFIG_ESP_CONSOLE_UART_BAUDRATE (921,600). The
// driver keeps 4,096 B RX and TX rings; with CONFIG_UART_ISR_IN_IRAM its interrupt runs during
// flash writes. There is no flow control (the CH343 link has none; the S3's USB CDC back-pressures
// instead), so the receive bound is the RX ring: 4,096 B, which a host fills in about 44 ms at
// 921,600 baud (92,160 B/s). The one reader is the main task (serial CLI); it does not read while it
// waits in app_bus::call for the manager task, which can be busy with an NVS or LittleFS write
// (a profile put, a settings commit) for longer than that, nor during ui_task_handler (up to 20 ms
// for the port lock). Bytes beyond the ring are dropped. So a host must send one command (one
// line, at most 256 B) and wait for its reply before the next; pipelining is not supported.
// Every function is task context only.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Driver set-up: uart_driver_install on the console UART, then the VFS on the driver. Run it on
// core 0 (platformBegin does), so the UART interrupt is allocated there. False: not installed.
bool consoleInstall();
// True after a successful consoleInstall().
bool consoleReady();
// Copies into the TX ring and returns; waits only while the ring is full. Nothing is written
// before consoleInstall() succeeded.
void consoleWrite(const void* bytes, size_t n);
// Waits until the TX ring and FIFO are empty, at most 200 ms.
void consoleFlush();
// Bytes waiting in the RX ring.
size_t consoleAvailable();
// Reads up to n bytes; waits at most wait_ms for the first one. Returns the count (0: none).
size_t consoleRead(uint8_t* out, size_t n, uint32_t wait_ms);
