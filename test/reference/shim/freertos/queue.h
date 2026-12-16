// test/reference/shim/freertos/queue.h - host stand-in (cycle 15 reference harness).
// xQueueSend is defined in test/reference/ref_world.cpp: it records the message and applies the
// scripted queue faults.
#pragma once
#include "freertos/FreeRTOS.h"

typedef void* QueueHandle_t;

BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t ticks);
