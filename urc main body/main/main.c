#include <stdio.h>
#include "DRV8711.h"
#include "hal/gpio_types.h"
#include "freertos/FreeRTOS.h"
#include "esp_rom_sys.h"
#include "stdbool.h"
#include "driver/ledc.h"

#define MOTOR_PWM_SPEED_MODE   LEDC_LOW_SPEED_MODE
#define MOTOR_PWM_TIMER        LEDC_TIMER_0 //make variable
#define MOTOR_PWM_DUTY_RES     LEDC_TIMER_8_BIT      // 0 to 255 range to match your uint8_t duty
#define MOTOR_PWM_FREQ         5000    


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

    drv8711_config_t config = {
        .spi_cs_pin = GPIO_NUM_9,
        .step_pin = GPIO_NUM_12,
        .dir_pin = GPIO_NUM_11,
        .sleep_pin = GPIO_NUM_8,
        .fault_pin = GPIO_NUM_15,
        .reset_pin = GPIO_NUM_5,
        .spi_host = SPI2_HOST,
         .channel = LEDC_CHANNEL_0
    };

    ledc_timer_config_t ledc_timer = {
        .speed_mode       = MOTOR_PWM_SPEED_MODE,
        .timer_num        = MOTOR_PWM_TIMER,
        .duty_resolution  = MOTOR_PWM_DUTY_RES, // 0-255 range
        .freq_hz          = MOTOR_PWM_FREQ,             // 5 kHz frequency
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));
    drv8711_handle_t handle;
    drv8711_init(&handle, &config);
    //drv8711_apply_default_profile(handle);

    printf("ctrl register: %X\n", drv8711_read_register(handle, HPSD_REG_CTRL));
    printf("torque register: %X\n", drv8711_read_register(handle, HPSD_REG_TORQUE));
    printf("blank register: %X\n", drv8711_read_register(handle, HPSD_REG_BLANK));
    printf("stall register: %X\n", drv8711_read_register(handle, HPSD_REG_STALL));
    printf("running task \n");

    drv8711_step(handle, 150);


    printf("finish task \n");
}
