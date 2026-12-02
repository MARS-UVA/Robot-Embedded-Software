/**
 * @file microROS.h
 * @brief micro-ROS link between the arm ESP32-S3 and the Jetson over native USB.
 *
 * @details Topics (std_msgs/msg/Float32MultiArray, layout left empty):
 *            - MICROROS_STATE_TOPIC: published at MICROROS_STATE_PERIOD_MS with the
 *              latest values passed to microros_publish_state().
 *            - MICROROS_CMD_TOPIC:   received from the Jetson and handed to the
 *              command callback.
 *
 *          The link reconnects on its own: the ESP32 and the agent can start in any order,
 *          and unplugging/restarting the agent is recovered from.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#define MICROROS_NODE_NAME          "arm"
#define MICROROS_STATE_TOPIC        "arm/state"
#define MICROROS_CMD_TOPIC          "arm/cmd"
#define MICROROS_DOMAIN_ID          0       // must match ROS_DOMAIN_ID on the Jetson
#define MICROROS_MAX_VALUES         8       // max floats per state/cmd message
#define MICROROS_STATE_PERIOD_MS    20      // 50 Hz state publishing

#define MICROROS_TASK_STACK         16384
#define MICROROS_TASK_PRIORITY      5
#define MICROROS_TASK_CORE          1

/**
 * @brief Called from the micro-ROS task when a command arrives. Keep it short
 *        (copy the values out, e.g. into a queue); do not block.
 *
 * @param values Command values. Only valid during the call.
 * @param count  Number of values (<= MICROROS_MAX_VALUES).
 */
typedef void (*microros_cmd_cb_t)(const float *values, size_t count);

/**
 * @brief Install the USB transport and start the micro-ROS task.
 *
 * @param on_cmd Command callback, or NULL to ignore commands.
 * @return ESP_OK on success.
 */
esp_err_t microros_start(microros_cmd_cb_t on_cmd);

/**
 * @brief Set the values published on the state topic. Safe to call from any task.
 *        Values beyond MICROROS_MAX_VALUES are dropped.
 */
void microros_publish_state(const float *values, size_t count);

/**
 * @brief True while the agent on the Jetson is connected.
 */
bool microros_is_connected(void);
