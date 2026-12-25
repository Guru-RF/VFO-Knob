/* Host shim for the icom harness: a queue of fixed-size items, nobody waiting
 * on it -- the client only polls (icom_host.c). */
#ifndef SHIM_ICOM_QUEUE_H
#define SHIM_ICOM_QUEUE_H
#include "freertos/FreeRTOS.h"
typedef struct icom_queue *QueueHandle_t;
QueueHandle_t xQueueCreate(unsigned n, unsigned item);
BaseType_t    xQueueSend(QueueHandle_t q, const void *item, TickType_t wait);
BaseType_t    xQueueReceive(QueueHandle_t q, void *item, TickType_t wait);
BaseType_t    xQueueReset(QueueHandle_t q);
#endif
