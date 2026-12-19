// test/reference/frozen16/shim/freertos/FreeRTOS.h - host stand-in (cycle 16 frozen harness).
#pragma once
#include <stdint.h>
typedef int      BaseType_t;
typedef unsigned UBaseType_t;
typedef uint32_t TickType_t;
#define pdTRUE  1
#define pdFALSE 0
#define pdPASS  1
UBaseType_t uxTaskGetStackHighWaterMark(void* task);   // scripted value (world16.cpp)
