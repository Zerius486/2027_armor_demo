#pragma once

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static inline unsigned long millis(void) {
    return static_cast<unsigned long>(esp_timer_get_time() / 1000ULL);
}

static inline void delay(unsigned long ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}
