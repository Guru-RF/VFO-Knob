/* Host shim for the icom harness: and a task with its stack in internal RAM. */
#ifndef SHIM_ICOM_TASK_H
#define SHIM_ICOM_TASK_H
#include_next "freertos/task.h"
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *name, uint32_t stack, void *arg,
                                   int prio, TaskHandle_t *out, int core);
#endif
