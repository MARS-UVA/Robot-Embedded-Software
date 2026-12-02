/**
 * @file DRV8711.c
 * @author Cole Luba
 * @author Rishul Sharma
 * @author Josalin Wang
 * @brief Source file for DRV8711 driver.
 * @version 0.1
 * 
 * @details
 */

#include "DRV8711.h"

#include <stdlib.h>

#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"

#define MOTOR_PWM_SPEED_MODE LEDC_LOW_SPEED_MODE


/* Full definition of the opaque type declared in DRV8711.h */
struct drv8711_t {
    gpio_num_t step_pin;
    gpio_num_t dir_pin;
    gpio_num_t fault_pin;
    gpio_num_t reset_pin;
    gpio_num_t sleep_pin;
    spi_device_handle_t spi_handle;
    ledc_channel_t channel;
};

static esp_err_t drv8711_write_register(drv8711_handle_t handle,
                                        uint8_t address,
                                        uint16_t data) 
{
    uint16_t packet = ((uint16_t)(address & 0x07) << 12) | (data & 0x0FFF);
    packet = (packet >> 8) | (packet << 8); // Swap to Big-Endian

    spi_transaction_t t = {
        .flags = 0,
        .length = 16,
        .tx_buffer = &packet,
        .rx_buffer = NULL
    };
    return spi_device_transmit(handle->spi_handle, &t);
}


uint16_t drv8711_read_register(drv8711_handle_t handle, uint8_t address){
    uint16_t packet = (1 << 15) | ((uint16_t)(address & 0x07) << 12);
    packet = (packet >> 8) | (packet << 8);

    spi_transaction_t t = {
        .flags = 0,
        .length = 16,
        .tx_buffer = &packet, 
        .rx_buffer = &packet
    };
    
    spi_device_transmit(handle->spi_handle, &t);

    packet = (packet >> 8) | (packet << 8);
    return packet & 0x0FFF;
}


esp_err_t drv8711_init(drv8711_handle_t *handle, const drv8711_config_t *config, int timer_num)
{
    if (handle == NULL || config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    drv8711_handle_t dev = calloc(1, sizeof(struct drv8711_t));
    if (dev == NULL) {
        return ESP_ERR_NO_MEM;
    }
    dev->step_pin   = config->step_pin;
    dev->dir_pin    = config->dir_pin;
    dev->fault_pin  = config->fault_pin;
    dev->reset_pin  = config->reset_pin;
    dev->sleep_pin  = config->sleep_pin;

    //all this needs to be configurable
    ledc_channel_config_t ledc_channel = {
        .gpio_num = config->step_pin,
        .speed_mode = MOTOR_PWM_SPEED_MODE,
        .channel = config->channel,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = timer_num,
        .duty = 0,
        .hpoint = 0
    };
    esp_err_t err = ledc_channel_config(&ledc_channel);
    if (err != ESP_OK) {
        goto fail;
    }

    dev->channel = timer_num; //hardcoded
    // RESET, nSLEEP, STEP and DIR are all outputs
    gpio_config_t io_conf = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << config->reset_pin) 
                      | (1ULL << config->sleep_pin)  
                      | (1ULL << config->dir_pin),
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&io_conf);
    if (err != ESP_OK) {
        goto fail;
    }

    gpio_set_level(dev->step_pin, 0);
    gpio_set_level(dev->dir_pin, 0);

    // Wake (sleep high)
    gpio_set_level(dev->sleep_pin, 1);
    vTaskDelay(pdMS_TO_TICKS(5));

    // Pulse RESET (active high)
    gpio_set_level(dev->reset_pin, 1);
    vTaskDelay(pdMS_TO_TICKS(1));
    gpio_set_level(dev->reset_pin, 0);

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 2*1000*1000,
        .mode = 0, // SPI mode 0
        .spics_io_num = config->spi_cs_pin,
        .flags = SPI_DEVICE_POSITIVE_CS,
        .queue_size = 1,
    };
   
    err = spi_bus_add_device(config->spi_host, &devcfg, &dev->spi_handle);
    if (err != ESP_OK) {
        goto fail;
    }

    err = drv8711_write_register(dev, HPSD_REG_CTRL, 0x0C11);
    if (err != ESP_OK) {
        spi_bus_remove_device(dev->spi_handle);
        goto fail;
    }

    *handle = dev;
    return ESP_OK;

fail:
    free(dev);
    *handle = NULL;
    return err;
}

esp_err_t drv8711_deinit(drv8711_handle_t handle)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = spi_bus_remove_device(handle->spi_handle);
    if (err != ESP_OK) {
        return err;
    }

    free(handle);
    return ESP_OK;
}

void drv8711_set_current_mA(drv8711_handle_t handle, uint16_t current_ma){
    if (handle == NULL){
        return;
    }
    if (current_ma > 16000) {
        current_ma = 16000; // maximum current limit 16 A
    }

    uint8_t isgain_bits = 0b11;
    uint32_t torque_bits = (384 * current_ma) / 6875; // double check this calculation

    while (torque_bits > 0xFF){
        isgain_bits--;
        torque_bits >>= 1;
    }
    
    uint16_t current_ctrl = drv8711_read_register(handle, HPSD_REG_CTRL);
    current_ctrl = (current_ctrl & 0b110011111111) | (isgain_bits << 8);
    drv8711_write_register(handle, HPSD_REG_CTRL, current_ctrl);

    uint16_t current_torque = drv8711_read_register(handle, HPSD_REG_TORQUE);
    current_torque = (current_torque & 0b111100000000) | (torque_bits & 0xFF);
    drv8711_write_register(handle, HPSD_REG_TORQUE, current_torque);
}

void drv8711_set_step_mode(drv8711_handle_t handle, drv8711_step_mode_t mode) {
    uint16_t current_ctrl = drv8711_read_register(handle, HPSD_REG_CTRL);
    current_ctrl = (current_ctrl & 0b111110000111) | (mode << 3);
    drv8711_write_register(handle, HPSD_REG_CTRL, current_ctrl);
}

void drv8711_apply_default_profile(drv8711_handle_t handle){
    drv8711_write_register(handle, HPSD_REG_OFF, 0x030);   
    drv8711_write_register(handle, HPSD_REG_BLANK, 0x080); 
    drv8711_write_register(handle, HPSD_REG_STALL, 0x040); 
    drv8711_write_register(handle, HPSD_REG_DRIVE, 0xA59); 
    
    // Fixed: calling corrected syntax targets directly
    drv8711_set_current_mA(handle, 10000);  
    drv8711_set_step_mode(handle, MICROSTEP_1);   
    
    uint16_t current_ctrl = drv8711_read_register(handle, HPSD_REG_CTRL);
    drv8711_write_register(handle, HPSD_REG_CTRL, current_ctrl | (1 << 0)); 
}

esp_err_t drv8711_step(drv8711_handle_t handle, uint32_t duty_cycle)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ledc_set_duty(MOTOR_PWM_SPEED_MODE, handle->channel, duty_cycle);
    if (err != ESP_OK) {
        return err;
    }
    // commit new duty cycle to hardware register
    return ledc_update_duty(MOTOR_PWM_SPEED_MODE, handle->channel);
}

esp_err_t drv8711_set_dir(drv8711_handle_t handle, bool dir)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_rom_delay_us(1);
    esp_err_t err = gpio_set_level(handle->dir_pin, dir);
    esp_rom_delay_us(1);
    return err;
}
