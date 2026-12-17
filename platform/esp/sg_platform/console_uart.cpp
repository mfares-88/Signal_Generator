// platform/esp/sg_platform/console_uart.cpp - see console_uart.h.
//
// APIs checked against ESP-IDF v6.0.2 components/esp_driver_uart/include/driver/uart.h:
// uart_driver_install (:118; the driver adds ESP_INTR_FLAG_IRAM itself when
// CONFIG_UART_ISR_IN_IRAM is set, uart.c:1999-2002), uart_wait_tx_done (:519), uart_write_bytes
// (:554), uart_read_bytes (:590), uart_get_buffered_data_len (:626); uart_vfs_dev_use_driver
// (driver/uart_vfs.h:80). CONFIG_ESP_CONSOLE_UART_NUM: esp_stdio/Kconfig:87.
#include "console_uart.h"

#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "freertos/FreeRTOS.h"
#include "sdkconfig.h"

namespace {

constexpr uart_port_t kPort = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
constexpr int kRxRing = 4096;
constexpr int kTxRing = 4096;
constexpr uint32_t kFlushMs = 200;
constexpr int kEventQueueLen = 0;   // no event queue
constexpr int kIntrFlags = 0;       // the driver adds ESP_INTR_FLAG_IRAM itself (UART_ISR_IN_IRAM)

// Written once by consoleInstall() (on core 0, while the main task waits in runOnCore), read after.
volatile bool s_ready = false;

}  // namespace

bool consoleInstall() {
  if (uart_driver_install(kPort, kRxRing, kTxRing, kEventQueueLen, nullptr, kIntrFlags) != ESP_OK) return false;
  uart_vfs_dev_use_driver(CONFIG_ESP_CONSOLE_UART_NUM);
  s_ready = true;
  return true;
}

bool consoleReady() { return s_ready; }

void consoleWrite(const void* bytes, size_t n) {
  if (!s_ready || bytes == nullptr || n == 0) return;
  (void)uart_write_bytes(kPort, bytes, n);
}

void consoleFlush() {
  if (!s_ready) return;
  (void)uart_wait_tx_done(kPort, pdMS_TO_TICKS(kFlushMs));
}

size_t consoleAvailable() {
  if (!s_ready) return 0;
  size_t n = 0;
  if (uart_get_buffered_data_len(kPort, &n) != ESP_OK) return 0;
  return n;
}

size_t consoleRead(uint8_t* out, size_t n, uint32_t wait_ms) {
  if (!s_ready || out == nullptr || n == 0) return 0;
  const int got = uart_read_bytes(kPort, out, static_cast<uint32_t>(n), pdMS_TO_TICKS(wait_ms));
  return got > 0 ? static_cast<size_t>(got) : 0;
}
