// platform/esp/sg_platform/core_run.cpp - see core_run.h.
//
// APIs checked against ESP-IDF v6.0.2: xTaskCreatePinnedToCore (freertos/esp_additions/include/
// freertos/idf_additions.h:63), uxTaskPriorityGet (FreeRTOS-Kernel/include/freertos/task.h:982),
// xSemaphoreCreateBinaryStatic (semphr.h:217; configSUPPORT_STATIC_ALLOCATION 1,
// config/include/freertos/FreeRTOSConfig.h:136), vTaskDelete.
#include "core_run.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {

struct Job {
  void (*fn)(void*);
  void* arg;
  SemaphoreHandle_t done;
};

void jobTask(void* p) {
  Job* job = static_cast<Job*>(p);
  job->fn(job->arg);
  // The caller's stack frame holds *job; after this give it may return at once, so job is not
  // touched again.
  xSemaphoreGive(job->done);
  vTaskDelete(nullptr);
}

}  // namespace

bool runOnCore(int core, void (*fn)(void*), void* arg, uint32_t stack_bytes) {
  if (fn == nullptr) return false;
  StaticSemaphore_t sem_buf;
  Job job{fn, arg, xSemaphoreCreateBinaryStatic(&sem_buf)};
  if (job.done == nullptr) return false;
  const UBaseType_t prio = uxTaskPriorityGet(nullptr);
  TaskHandle_t t = nullptr;
  if (xTaskCreatePinnedToCore(jobTask, "sgcore", stack_bytes, &job, prio, &t, core) != pdPASS) {
    vSemaphoreDelete(job.done);
    return false;
  }
  (void)xSemaphoreTake(job.done, portMAX_DELAY);
  vSemaphoreDelete(job.done);
  return true;
}
