/* Host shim for the update harness: tasks that run where they are started
 * (src/ota_host.c). */
#ifndef SHIM_OTA_TASK_H
#define SHIM_OTA_TASK_H
#include_next <freertos/task.h>
typedef uint8_t StackType_t;
typedef struct { TaskFunction_t fn; void *arg; void *stack; } StaticTask_t;
enum { eSetBits };
BaseType_t   xTaskCreatePinnedToCore(TaskFunction_t fn, const char *name, uint32_t stack, void *arg, int prio,
                                     TaskHandle_t *out, int core);
TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t fn, const char *name, uint32_t depth, void *arg, int prio,
                                           StackType_t *stack, StaticTask_t *tcb, int core);
BaseType_t   xTaskNotify(TaskHandle_t t, uint32_t bits, int how);
BaseType_t   xTaskNotifyWait(uint32_t clear_in, uint32_t clear_out, uint32_t *bits, TickType_t wait);
#endif
