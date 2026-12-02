#include "arm_controller.h"
#include "microROS.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

// Bring-up loopback: echo every arm/cmd back on arm/state so the USB link can be
// verified from the Jetson. Replace with arm_controller integration.
static void on_cmd(const float *values, size_t count)
{
    ESP_LOGI(TAG, "cmd received (%u values)", (unsigned)count);
    microros_publish_state(values, count);
}

void app_main(void)
{
    ESP_ERROR_CHECK(microros_start(on_cmd));

    xTaskCreate(
        arm_controller_task,    // Task function
        "arm_controller_task",  // Name for debugging
        2048,                   // Stack size in BYTES (ESP-IDF specific)
        NULL,                   // Parameter passed to task
        5,                      // Priority (higher number = higher priority)
        NULL                    // Optional task handle
    );
}
