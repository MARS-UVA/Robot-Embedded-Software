/**
 * @file DRV8711.c
 * @author Rishul Sharma
 * @author Cole Luba
 * @author Josalin Wang
 * @brief Source file for DRV8711 driver.
 * @version 0.2
 * 
 * @details
 */

#include "drv8711.h"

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
#define MOTOR_PWM_DUTY_RESOLUTION LEDC_TIMER_10_BIT
#define MOTOR_PWM_HALF_DUTY (1U << (MOTOR_PWM_DUTY_RESOLUTION - 1))


static const char *TAG = "NEMA";

/* Full definition of the opaque type declared in DRV8711.h */
struct drv8711_t {
    gpio_num_t step_pin;      // STEP pin, driven by LEDC as a PWM output
    gpio_num_t dir_pin;       // DIR pin, plain GPIO output
    gpio_num_t fault_pin;     // nFAULT pin, GPIO input
    gpio_num_t reset_pin;     // RESET pin, GPIO output
    gpio_num_t sleep_pin;     // nSLEEP pin, GPIO output
    spi_device_handle_t spi_handle; // SPI device used for register access
    int channel_num;          // LEDC channel driving STEP
    int timer_num;            // LEDC timer driving STEP
};

// Writes a 12-bit value to a DRV8711 register over SPI.
// Packs address (3 bits) + data (12 bits) into a 16-bit word, byte-swaps
// it to big-endian, and sends it.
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


// Reads a 12-bit value from a DRV8711 register over SPI.
// Sends a read-request packet (R/W bit set) and captures the response in
// the same buffer (full-duplex transfer), then un-swaps and masks it down
// to 12 bits. Note: return value of spi_device_transmit is not checked here,
// so a failed transfer silently returns stale/garbage data.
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


// Allocates and initializes a DRV8711 driver instance:
//  - configures the LEDC timer/channel used to PWM the STEP pin
//  - configures RESET/nSLEEP/DIR as GPIO outputs
//  - wakes the chip and pulses RESET
//  - adds the DRV8711 as an SPI device and writes an initial CTRL value
// On any failure, frees what was allocated and sets *handle to NULL.
esp_err_t drv8711_init(drv8711_handle_t *handle, const drv8711_config_t *config)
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

    // Ten bits allow the low STEP frequencies needed for slow motor movement.
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .timer_num        = config->timer_num,
        .duty_resolution  = MOTOR_PWM_DUTY_RESOLUTION,
        .freq_hz          = config->default_freq,             // default
        .clk_cfg          = LEDC_AUTO_CLK
    };
    esp_err_t err = ledc_timer_config(&ledc_timer);
    if (err != ESP_OK) {
        goto fail;
    }
    // LEDC channel tied to the STEP pin
    ledc_channel_config_t ledc_channel = {
        .gpio_num = config->step_pin,
        .speed_mode = MOTOR_PWM_SPEED_MODE,
        .channel = config->channel_num,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = config->timer_num,
        .duty = 0,
        .hpoint = 0
    };
    err = ledc_channel_config(&ledc_channel);
    if (err != ESP_OK) {
        goto fail;
    }

    dev->channel_num = config->channel_num;
    dev->timer_num = config->timer_num;  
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

    // 2 MHz, SPI mode 0, CS pin from config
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

    // initial CTRL register value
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

// Removes the SPI device from the bus and frees the handle.
// Note: on error from spi_bus_remove_device, the handle is NOT freed here,
// so the caller still owns it in that case.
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

// Sets the motor current limit by computing TORQUE and ISGAIN (CTRL[9:8])
// from a target mA value, picking the largest ISGAIN for which the TORQUE
// value still fits in 8 bits (halving and dropping ISGAIN each time it
// doesn't). Reads CTRL/TORQUE first so only the relevant bits are changed.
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

// Sets the microstepping mode (CTRL bits [6:3]), preserving the rest of
// the CTRL register.
void drv8711_set_step_mode(drv8711_handle_t handle, drv8711_step_mode_t mode) {
    uint16_t current_ctrl = drv8711_read_register(handle, HPSD_REG_CTRL);
    current_ctrl = (current_ctrl & 0b111110000111) | (mode << 3);
    drv8711_write_register(handle, HPSD_REG_CTRL, current_ctrl);
}

// Applies a fixed set of "known good" defaults: OFF/BLANK/STALL/DRIVE
// registers, 10 A current limit, full-step mode, then enables the driver
// outputs (CTRL bit 0).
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


// handle errors
// Ramps STEP in 50 Hz increments, then sets the exact requested frequency.
static esp_err_t s_set_freq(drv8711_handle_t handle, uint32_t freq) {
    if (handle == NULL || freq == 0 || freq > 25000) {
        return ESP_ERR_INVALID_ARG;
    }
    uint32_t curFreq = ledc_get_freq(LEDC_LOW_SPEED_MODE, handle->timer_num);
    if (curFreq == 0) {
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Frequency: %d", freq);
    while (curFreq != freq) {
        uint32_t nextFreq;
        if (curFreq > freq) {
            nextFreq = curFreq - freq > 50 ? curFreq - 50 : freq;
        } else {
            nextFreq = freq - curFreq > 50 ? curFreq + 50 : freq;
        }
        if (ledc_set_freq(LEDC_LOW_SPEED_MODE, handle->timer_num, nextFreq) == 0) {
            return ESP_FAIL;
        }
        curFreq = nextFreq;
        if (curFreq != freq) {
            esp_rom_delay_us(500);
        }
    }

    return ESP_OK;
}

// Converts velocity in radians/s to frequency (max 250kHz).
// Returns a uint32_t
uint32_t s_velocity_to_freq(drv8711_handle_t handle, uint32_t v){
    if (handle == NULL){
        return 0;
    }
    // desired motor speed 'v' (rotations/minute)
    // v is passed in as radians/second, so convert into rotations/min
    v *= 9.5493;
    // full motor step angle = 1.8 deg
    // microstepping level 'n' = microsteps/step
    uint16_t current_ctrl = drv8711_read_register(handle, HPSD_REG_CTRL);
    uint16_t n = 1 << ((current_ctrl >> 3) & 0x0F); // extract microstep setting (bits 3-6 of CTRl)
    uint32_t freq = (v * 360 * n) / (60 * 1.8);
    // max frequency of drv8711 is 250 kHz
    if (freq > 250000){
        freq = 240000; 
    }
    return freq;
}

// Sets the DIR pin level, with a 1 us settling delay before and after.
esp_err_t s_set_dir(drv8711_handle_t handle, bool dir)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_rom_delay_us(1);
    esp_err_t err = gpio_set_level(handle->dir_pin, dir);
    esp_rom_delay_us(1);
    return err;
}

static esp_err_t s_set_step_duty(drv8711_handle_t handle, uint32_t duty)
{
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, handle->channel_num, duty);
    return err == ESP_OK ? ledc_update_duty(LEDC_LOW_SPEED_MODE, handle->channel_num) : err;
}

esp_err_t drv8711_set_velocity(drv8711_handle_t handle, int32_t velocity)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err;
    ESP_LOGI(TAG, "Velocity: %d", velocity);
    if (velocity > 0) {
        err = s_set_dir(handle, true);
        if (err != ESP_OK) return err;
        err = s_set_freq(handle, s_velocity_to_freq(handle, (uint32_t)velocity));
        if (err != ESP_OK) return err;
        return s_set_step_duty(handle, MOTOR_PWM_HALF_DUTY);
    } else if (velocity < 0) {
        err = s_set_dir(handle, false);
        if (err != ESP_OK) return err;
        err = s_set_freq(handle, s_velocity_to_freq(handle, (uint32_t)(-(int64_t)velocity)));
        if (err != ESP_OK) return err;
        return s_set_step_duty(handle, MOTOR_PWM_HALF_DUTY);
    } else {
        return s_set_step_duty(handle, 0);
    }
}
