/**
 * @file DRV8711.h
 * @author Rishul Sharma
 * @author Cole Luba
 * @author Josalin Wang
 * @brief Header file for DRV8711 driver.
 * @version 0.2
 * 
 * @details 
 */

#pragma once

#include "esp_err.h"
#include "hal/gpio_types.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"

/**
 * @brief Configuration used to initialize a DRV8711 driver instance.
 *
 * Passed to drv8711_init(). Specifies the GPIO pins wired to the
 * DRV8711, the SPI host and LEDC channel/timer to use, and the initial
 * STEP PWM frequency.
 */
typedef struct {
    gpio_num_t spi_cs_pin;     /**< GPIO used as SPI chip-select for the DRV8711. */
    gpio_num_t step_pin;       /**< GPIO driven by LEDC as the STEP pulse output. */
    gpio_num_t dir_pin;        /**< GPIO output controlling motor direction. */
    gpio_num_t enable_pin;     /**< GPIO output wired to the DRV8711 enable line. */
    gpio_num_t fault_pin;      /**< GPIO input wired to the DRV8711 nFAULT line. */
    gpio_num_t reset_pin;      /**< GPIO output wired to the DRV8711 RESET line. */
    gpio_num_t sleep_pin;      /**< GPIO output wired to the DRV8711 nSLEEP line. */
    spi_host_device_t spi_host;/**< SPI host peripheral to attach the DRV8711 to. */
    int channel_num;           /**< LEDC channel used for the STEP PWM signal. */
    int timer_num;             /**< LEDC timer used for the STEP PWM signal. */
    uint32_t default_freq;     /**< Initial STEP PWM frequency in Hz. */
} drv8711_config_t;

/**
 * @brief Opaque handle for the DRV8711 driver.
 */
 typedef struct drv8711_t *drv8711_handle_t;

 /**
 * @brief DRV8711 register addresses.
 */
 typedef enum {
    HPSD_REG_CTRL   = 0x00,
    HPSD_REG_TORQUE = 0x01,
    HPSD_REG_OFF    = 0x02,
    HPSD_REG_BLANK  = 0x03,
    HPSD_REG_DECAY  = 0x04,
    HPSD_REG_STALL  = 0x05,
    HPSD_REG_DRIVE  = 0x06,
    HPSD_REG_STATUS = 0x07
} drv8711_reg_addr_t;

/**
 * @brief DRV8711 step modes.
 */
typedef enum {
    MICROSTEP_1   = 0b0000, // Full-step (71% current)
    MICROSTEP_2   = 0b0001, // 1/2 step
    MICROSTEP_4   = 0b0010, // 1/4 step
    MICROSTEP_8   = 0b0011, // 1/8 step
    MICROSTEP_16  = 0b0100, // 1/16 step
    MICROSTEP_32  = 0b0101, // 1/32 step
    MICROSTEP_64  = 0b0110, // 1/64 step
    MICROSTEP_128 = 0b0111, // 1/128 step
    MICROSTEP_256 = 0b1000  // 1/256 step
} drv8711_step_mode_t;

/**
 * @brief Initializes the DRV8711 driver.
 * 
 * @param handle Pointer to a handle that will be initialized.
 * @param config Pointer to a configuration structure.
 * @return esp_err_t ESP_OK on success, or an error code on failure.
 */
esp_err_t drv8711_init(drv8711_handle_t *handle,
                       const drv8711_config_t *config);

/**
 * @brief Deinitializes the DRV8711 driver.
 * 
 * @param handle Driver handle returned by drv8711_init().
 * @return esp_err_t ESP_OK on success, or an error code on failure.
 */
esp_err_t drv8711_deinit(drv8711_handle_t handle);


/**
 * @brief Sets the direction of the motor.
 * 
 * @param handle Driver handle returned by drv8711_init().
 * @param dir Direction to set (true for one direction, false for the other).
 * @return esp_err_t ESP_OK on success, or an error code on failure.
 */
esp_err_t drv8711_set_dir(drv8711_handle_t handle, bool dir);


/**
 * @brief Sets the frequency to change motor speed.
 * 
 * @param handle Driver handle returned by drv8711_init().
 * @param freq New frequncy to be set to.
 * @return esp_err_t ESP_OK on success, or an error code on failure.
 */
esp_err_t drv8711_set_freq(drv8711_handle_t handle, uint32_t freq);

/**
 * @brief Reads a 12-bit value from a DRV8711 register over SPI.
 *
 * @param handle Driver handle returned by drv8711_init().
 * @param address Register address to read (see drv8711_reg_addr_t).
 * @return uint16_t The 12-bit register value.
 */
uint16_t drv8711_read_register(drv8711_handle_t handle, uint8_t address);

/**
 * @brief Applies a fixed set of default decay/current/microstep settings
 *        and enables the driver outputs.
 *
 * @param handle Driver handle returned by drv8711_init().
 */
void drv8711_apply_default_profile(drv8711_handle_t handle);

/**
 * @brief Sets the microstepping mode.
 *
 * @param handle Driver handle returned by drv8711_init().
 * @param mode Desired microstep mode.
 */
void drv8711_set_step_mode(drv8711_handle_t handle, drv8711_step_mode_t mode);

/**
 * @brief Sets the motor current limit.
 *
 * @param handle Driver handle returned by drv8711_init().
 * @param current_ma Desired current limit in mA, clamped to 16000 mA max.
 */
void drv8711_set_current_mA(drv8711_handle_t handle, uint16_t current_ma);

/**
 * @brief Converts velocity to frequency
 *
 * @param handle Driver handle returned by drv8711_init().
 * @param v desired velocity.
 */
uint32_t drv8711_velocity_to_freq(drv8711_handle_t handle, uint32_t v);
