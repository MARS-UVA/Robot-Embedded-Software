#include "arm_controller.h"
#include "drv8711.h"
#include "arm_communication.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "driver/spi_master.h"
#include "freertos/queue.h"
#include <stdbool.h>
#include "esp_log.h"

#define MOTOR_PWM_DEFAULT_FREQ 500
#define NUM_NEMA 3

static esp_err_t s_init_motors(drv8711_handle_t motors[]) 
{
    spi_bus_config_t buscfg = {
        .miso_io_num = GPIO_NUM_17,
        .mosi_io_num = GPIO_NUM_7,
        .sclk_io_num = GPIO_NUM_10,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };

    drv8711_config_t config[NUM_NEMA] = {
        {
            .spi_cs_pin = GPIO_NUM_9,
            .step_pin = GPIO_NUM_12,
            .dir_pin = GPIO_NUM_11,
            .sleep_pin = GPIO_NUM_8,
            .fault_pin = GPIO_NUM_15,
            .reset_pin = GPIO_NUM_5,
            .spi_host = SPI2_HOST,
            .channel_num = 0,
            .timer_num = 0,
            .default_freq = MOTOR_PWM_DEFAULT_FREQ,
        }, 
        {
            .spi_cs_pin = GPIO_NUM_36,
            .step_pin = GPIO_NUM_35,
            .dir_pin = GPIO_NUM_16,
            .sleep_pin = GPIO_NUM_8,
            .fault_pin = GPIO_NUM_15,
            .reset_pin = GPIO_NUM_5,
            .spi_host = SPI2_HOST,
            .channel_num = 1,
            .timer_num = 1,
            .default_freq = MOTOR_PWM_DEFAULT_FREQ,
        }, 
        {
            .spi_cs_pin = GPIO_NUM_39,
            .step_pin = GPIO_NUM_38,
            .dir_pin = GPIO_NUM_37,
            .sleep_pin = GPIO_NUM_8,
            .fault_pin = GPIO_NUM_15,
            .reset_pin = GPIO_NUM_5,
            .spi_host = SPI2_HOST,
            .channel_num = 2,
            .timer_num = 2,
            .default_freq = MOTOR_PWM_DEFAULT_FREQ,
        }
    };

    spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    
    for (size_t i = 0; i < NUM_NEMA; i++) {
        drv8711_init(&motors[i], &config[i]);
        drv8711_set_current_mA(motors[i], 2000);
    }


    return ESP_OK;

}

void arm_controller_task(void *pvParameters)
{
    QueueHandle_t queue = (QueueHandle_t)pvParameters;
    
    drv8711_handle_t motors[NUM_NEMA] = {0};
    s_init_motors(motors);

    arm_command_packet_t packet;
    
    while (true) {
        if (xQueueReceive(queue, &packet, pdMS_TO_TICKS(100))) {
            ESP_LOGI("arm", "invalid=%u header=0x%02X s1=%d s2=%d s3=%d",
            packet.invalid, packet.header,
            packet.stepper1, packet.stepper2, packet.stepper3);
            drv8711_set_velocity(motors[0], packet.stepper1);
            drv8711_set_velocity(motors[1], packet.stepper2);
            drv8711_set_velocity(motors[2], packet.stepper3);
        } else {
            for (int i = 0; i < 3; i++) {
                drv8711_set_velocity(motors[i], 0);
            }
        }
    }
}
