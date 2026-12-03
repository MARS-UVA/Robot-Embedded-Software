#include <stdio.h>
#include "arm_command.h"
#include "driver/uart.h"
#include "esp_check.h"

static const char *TAG = "arm_command";

static esp_err_t s_command_init()
{

    const uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = 0,
        .stop_bits = 1,
        .flow_ctrl = 0,
        .source_clk = UART_SCLK_DEFAULT,
    };

    const int uart_buffer_size_rx = (1024 * 2); // setup UART buffered RX IO with event queue
    const int uart_buffer_size_tx = (1024 * 2); // setup UART buffered TX IO with event queue


    ESP_RETURN_ON_ERROR(uart_driver_install(UART_NUM_1, uart_buffer_size_rx, uart_buffer_size_tx, 0, NULL, 0), TAG, "UART driver installation failed");
    ESP_RETURN_ON_ERROR(uart_param_config(UART_NUM_1, &uart_config), TAG, "UART param config failed");
    ESP_RETURN_ON_ERROR(uart_set_pin(UART_NUM_1, 43, 44, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE), TAG, "UART set pin failed");
    
    return ESP_OK;
}

static void s_command_read(arm_command_packet_t *packet)
{
    uint8_t rx_buffer[sizeof(arm_command_packet_t)] = {0};
    uint8_t byte;

    while (uart_read_bytes(UART_NUM_1, &byte, 1, pdMS_TO_TICKS(10)) == 1)
    {
        if (byte != 0xFF)
        {
            continue;
        }

        rx_buffer[0] = byte;
        const int length = uart_read_bytes(
            UART_NUM_1,
            &rx_buffer[1],
            sizeof(rx_buffer) - 1,
            pdMS_TO_TICKS(10)
        );

        if (length == sizeof(rx_buffer) - 1)
        {
            packet->invalid = 0;
            packet->header = rx_buffer[1];
            packet->stepper1 = rx_buffer[2];
            packet->stepper2 = rx_buffer[3];
            packet->stepper3 = rx_buffer[4];
            return;
        }
    }

    packet->invalid = 0xFF;
}

void arm_command_task(void *pvParameters)
{
    const esp_err_t init_result = s_command_init();
    if (init_result != ESP_OK)
    {
        vTaskDelete(NULL);
        return;
    }

    arm_command_packet_t pkt = {1, 0, 0, 0, 0};

    QueueHandle_t queue = (QueueHandle_t)pvParameters;
    if (queue == NULL)
    {
        vTaskDelete(NULL);
        return;
    }

    while (true)
    {
        s_command_read(&pkt);
        if (pkt.invalid == 0)
        {
            xQueueOverwrite(queue, &pkt);
            uart_write_bytes(UART_NUM_1, &pkt, sizeof(arm_command_packet_t));
            pkt.invalid = 1; // Mark invalid so packet is not reused

        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
