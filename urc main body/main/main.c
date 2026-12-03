#include <stdio.h>
#include "DRV8711.h"
#include "hal/gpio_types.h"
#include "freertos/FreeRTOS.h"
#include "esp_rom_sys.h"
#include "stdbool.h"
#include "driver/ledc.h"



#define MOTOR_PWM_DEFAULT_FREQ 500

void app_main(void)
{
    spi_bus_config_t buscfg = {
        .miso_io_num = GPIO_NUM_17,
        .mosi_io_num = GPIO_NUM_16,
        .sclk_io_num = GPIO_NUM_10,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);

    drv8711_config_t config1 = {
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
    };

    /*drv8711_config_t config2 = {
        .spi_cs_pin = GPIO_NUM_15, //change
        .step_pin = GPIO_NUM_3, //change
        .dir_pin = GPIO_NUM_11, //change
        .sleep_pin = GPIO_NUM_8,
        .fault_pin = GPIO_NUM_15,
        .reset_pin = GPIO_NUM_5,
        .spi_host = SPI2_HOST,
         .channel = LEDC_CHANNEL_0
    };*/

    drv8711_handle_t handle1;
    //drv8711_handle_t handle2;
    drv8711_init(&handle1, &config1);
    //drv8711_init(&handle2, &config2);

    printf("running task \n");


    vTaskDelay(pdMS_TO_TICKS(2000));
    drv8711_set_freq(handle1, 5000);
    vTaskDelay(pdMS_TO_TICKS(2000));
    drv8711_set_freq(handle1, 1000);
    vTaskDelay(pdMS_TO_TICKS(2000));
    drv8711_set_freq(handle1, 5000);



    printf("finish task \n");
}
