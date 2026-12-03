#include "arm_controller.h"
#include "arm_command.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void)
{
    QueueHandle_t command_queue = xQueueCreate(10, sizeof(arm_command_packet_t));

    // xTaskCreate(
    //     arm_controller_task,    // Task function
    //     "arm_controller_task",  // Name for debugging
    //     2048,                   // Stack size in BYTES (ESP-IDF specific)
    //     command_queue,          // Parameter passed to task
    //     5,                      // Priority (higher number = higher priority)
    //     NULL                    // Optional task handle
    // );
    xTaskCreate(
        arm_command_task,       // Task function
        "arm_command_task",     // Name for debugging
        2048,                   // Stack size in BYTES (ESP-IDF specific)
        command_queue,          // Parameter passed to task
        5,                      // Priority (higher number = higher priority)
        NULL                    // Optional task handle
    );
}
