#pragma once
#include "FreeRTOS.h"
struct TaskStatus_t {TaskHandle_t xHandle{};const char *pcTaskName{};UBaseType_t xTaskNumber{};UBaseType_t usStackHighWaterMark{};};
UBaseType_t uxTaskGetNumberOfTasks(); UBaseType_t uxTaskGetSystemState(TaskStatus_t*,UBaseType_t,void*); TaskHandle_t xTaskGetCurrentTaskHandle();
