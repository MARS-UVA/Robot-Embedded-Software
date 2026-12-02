/**
 * @file microROS.c
 * @brief micro-ROS node for the arm: publishes state, receives commands, survives agent restarts.
 */

#include "microROS.h"
#include "microROS_transport.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <rcl/rcl.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <std_msgs/msg/float32_multi_array.h>

static const char *TAG = "microROS";

#define PING_TIMEOUT_MS         100
#define PING_ATTEMPTS           1
#define WAIT_AGENT_PERIOD_MS    500
#define CHECK_AGENT_PERIOD_MS   1000
#define SPIN_TIMEOUT_MS         10
#define EXECUTOR_HANDLES        2   // state timer + cmd subscription

#define RET_IF_ERR(fn)                                                      \
    do {                                                                    \
        rcl_ret_t rc_ = (fn);                                               \
        if (rc_ != RCL_RET_OK) {                                            \
            ESP_LOGE(TAG, "%s failed (%d) at line %d", #fn, (int)rc_, __LINE__); \
            return false;                                                   \
        }                                                                   \
    } while (0)

// Teardown on a lost agent is best-effort: rcl marks fini calls warn_unused_result,
// and a plain (void) cast does not silence that in GCC.
#define IGNORE_RC(fn)               \
    do {                            \
        rcl_ret_t rc_ = (fn);       \
        (void)rc_;                  \
    } while (0)

typedef enum {
    AGENT_WAITING,
    AGENT_AVAILABLE,
    AGENT_CONNECTED,
    AGENT_DISCONNECTED,
} agent_state_t;

// Shared with other tasks
static microros_cmd_cb_t s_on_cmd;
static SemaphoreHandle_t s_state_mutex;
static float s_pending_state[MICROROS_MAX_VALUES];
static size_t s_pending_count;
static volatile bool s_connected;
static TaskHandle_t s_task;

// Owned by the micro-ROS task
static rcl_allocator_t s_allocator;
static rclc_support_t s_support;
static rcl_node_t s_node;
static rcl_publisher_t s_state_pub;
static rcl_subscription_t s_cmd_sub;
static rcl_timer_t s_state_timer;
static rclc_executor_t s_executor;

// Statically allocated message buffers (micro-ROS does not allocate for incoming data)
static std_msgs__msg__Float32MultiArray s_state_msg;
static std_msgs__msg__Float32MultiArray s_cmd_msg;
static float s_state_buf[MICROROS_MAX_VALUES];
static float s_cmd_buf[MICROROS_MAX_VALUES];

static void s_init_msg(std_msgs__msg__Float32MultiArray *msg, float *buf)
{
    memset(msg, 0, sizeof(*msg));
    msg->data.data = buf;
    msg->data.size = 0;
    msg->data.capacity = MICROROS_MAX_VALUES;
    // layout.dim has no capacity: senders must leave layout empty.
}

static void s_state_timer_cb(rcl_timer_t *timer, int64_t last_call_time)
{
    (void)last_call_time;
    if (timer == NULL) {
        return;
    }

    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    size_t count = s_pending_count;
    memcpy(s_state_buf, s_pending_state, count * sizeof(float));
    xSemaphoreGive(s_state_mutex);

    if (count == 0) {
        return; // nothing reported yet
    }

    s_state_msg.data.size = count;
    rcl_ret_t rc = rcl_publish(&s_state_pub, &s_state_msg, NULL);
    if (rc != RCL_RET_OK) {
        ESP_LOGW(TAG, "publish failed (%d)", (int)rc);
    }
}

static void s_cmd_cb(const void *msgin)
{
    const std_msgs__msg__Float32MultiArray *msg = msgin;
    if (s_on_cmd != NULL) {
        s_on_cmd(msg->data.data, msg->data.size);
    }
}

static void s_zero_entities(void)
{
    memset(&s_support, 0, sizeof(s_support));
    s_node = rcl_get_zero_initialized_node();
    s_state_pub = rcl_get_zero_initialized_publisher();
    s_cmd_sub = rcl_get_zero_initialized_subscription();
    s_state_timer = rcl_get_zero_initialized_timer();
    s_executor = rclc_executor_get_zero_initialized_executor();
}

static bool s_create_entities(void)
{
    s_zero_entities();
    s_allocator = rcl_get_default_allocator();

    rcl_init_options_t init_options = rcl_get_zero_initialized_init_options();
    RET_IF_ERR(rcl_init_options_init(&init_options, s_allocator));
    RET_IF_ERR(rcl_init_options_set_domain_id(&init_options, MICROROS_DOMAIN_ID));
    rcl_ret_t rc = rclc_support_init_with_options(&s_support, 0, NULL, &init_options, &s_allocator);
    IGNORE_RC(rcl_init_options_fini(&init_options)); // rcl_init keeps its own copy
    RET_IF_ERR(rc);

    RET_IF_ERR(rclc_node_init_default(&s_node, MICROROS_NODE_NAME, "", &s_support));

    // State is high-rate telemetry: drop rather than retransmit stale samples.
    RET_IF_ERR(rclc_publisher_init_best_effort(
        &s_state_pub, &s_node,
        ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Float32MultiArray),
        MICROROS_STATE_TOPIC));

    // Commands must arrive: reliable.
    RET_IF_ERR(rclc_subscription_init_default(
        &s_cmd_sub, &s_node,
        ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Float32MultiArray),
        MICROROS_CMD_TOPIC));

    RET_IF_ERR(rclc_timer_init_default2(
        &s_state_timer, &s_support,
        RCL_MS_TO_NS(MICROROS_STATE_PERIOD_MS),
        s_state_timer_cb, true));

    RET_IF_ERR(rclc_executor_init(&s_executor, &s_support.context, EXECUTOR_HANDLES, &s_allocator));
    RET_IF_ERR(rclc_executor_add_timer(&s_executor, &s_state_timer));
    RET_IF_ERR(rclc_executor_add_subscription(&s_executor, &s_cmd_sub, &s_cmd_msg, s_cmd_cb, ON_NEW_DATA));

    return true;
}

static void s_destroy_entities(void)
{
    // The agent is usually gone at this point: don't wait for it to ack each deletion.
    rmw_context_t *rmw_context = rcl_context_get_rmw_context(&s_support.context);
    if (rmw_context != NULL) {
        (void)rmw_uros_set_context_entity_destroy_session_timeout(rmw_context, 0);
    }

    IGNORE_RC(rclc_executor_fini(&s_executor));
    IGNORE_RC(rcl_timer_fini(&s_state_timer));
    IGNORE_RC(rcl_subscription_fini(&s_cmd_sub, &s_node));
    IGNORE_RC(rcl_publisher_fini(&s_state_pub, &s_node));
    IGNORE_RC(rcl_node_fini(&s_node));
    IGNORE_RC(rclc_support_fini(&s_support));
}

static void s_microros_task(void *arg)
{
    (void)arg;
    agent_state_t state = AGENT_WAITING;
    TickType_t last_check = 0;

    while (true) {
        switch (state) {
        case AGENT_WAITING:
            if (rmw_uros_ping_agent(PING_TIMEOUT_MS, PING_ATTEMPTS) == RMW_RET_OK) {
                state = AGENT_AVAILABLE;
            } else {
                vTaskDelay(pdMS_TO_TICKS(WAIT_AGENT_PERIOD_MS));
            }
            break;

        case AGENT_AVAILABLE:
            if (s_create_entities()) {
                ESP_LOGI(TAG, "connected to agent");
                s_connected = true;
                last_check = xTaskGetTickCount();
                state = AGENT_CONNECTED;
            } else {
                s_destroy_entities();
                state = AGENT_WAITING;
            }
            break;

        case AGENT_CONNECTED:
            if (xTaskGetTickCount() - last_check >= pdMS_TO_TICKS(CHECK_AGENT_PERIOD_MS)) {
                last_check = xTaskGetTickCount();
                if (rmw_uros_ping_agent(PING_TIMEOUT_MS, PING_ATTEMPTS) != RMW_RET_OK) {
                    state = AGENT_DISCONNECTED;
                    break;
                }
            }
            (void)rclc_executor_spin_some(&s_executor, RCL_MS_TO_NS(SPIN_TIMEOUT_MS));
            vTaskDelay(1); // always yield so the idle task / watchdog on this core run
            break;

        case AGENT_DISCONNECTED:
            ESP_LOGW(TAG, "agent lost, reconnecting");
            s_connected = false;
            s_destroy_entities();
            state = AGENT_WAITING;
            break;
        }
    }
}

esp_err_t microros_start(microros_cmd_cb_t on_cmd)
{
    if (s_task != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    s_state_mutex = xSemaphoreCreateMutex();
    if (s_state_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_on_cmd = on_cmd;
    s_init_msg(&s_state_msg, s_state_buf);
    s_init_msg(&s_cmd_msg, s_cmd_buf);

    rmw_ret_t rc = rmw_uros_set_custom_transport(
        true, // framed: USB-Serial-JTAG is a byte stream
        NULL,
        microros_usb_open,
        microros_usb_close,
        microros_usb_write,
        microros_usb_read);
    if (rc != RMW_RET_OK) {
        ESP_LOGE(TAG, "failed to set custom transport (%d)", (int)rc);
        return ESP_FAIL;
    }

    BaseType_t ok = xTaskCreatePinnedToCore(
        s_microros_task, "microros",
        MICROROS_TASK_STACK, NULL,
        MICROROS_TASK_PRIORITY, &s_task,
        MICROROS_TASK_CORE);

    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void microros_publish_state(const float *values, size_t count)
{
    if (s_state_mutex == NULL || values == NULL) {
        return;
    }
    if (count > MICROROS_MAX_VALUES) {
        count = MICROROS_MAX_VALUES;
    }

    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    memcpy(s_pending_state, values, count * sizeof(float));
    s_pending_count = count;
    xSemaphoreGive(s_state_mutex);
}

bool microros_is_connected(void)
{
    return s_connected;
}
