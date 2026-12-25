#pragma once

#include "FreeRTOS.h"

typedef void* QueueHandle_t;

// Ana döngünün okuduğu tek kuyruk ölçüm kuyruğudur. Testte ölçümler fake.measurements dizisinden gelir.
BaseType_t xQueueReceive(QueueHandle_t queue, void* item, TickType_t waitTicks);
