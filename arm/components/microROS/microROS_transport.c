/**
 * @file microROS_transport.c
 * @brief micro-ROS custom transport over the ESP32-S3 native USB port (USB-Serial-JTAG).
 *
 * @details The XRCE-DDS client is configured with framing enabled, so this layer only
 *          moves raw bytes. Nothing else may write to USB-Serial-JTAG (the console is
 *          moved to UART0 in sdkconfig.defaults), otherwise frames get corrupted.
 */

#include "microROS_transport.h"

#include "driver/usb_serial_jtag.h"
#include "freertos/FreeRTOS.h"

#define USB_TX_BUF_SIZE     2048
#define USB_RX_BUF_SIZE     2048
#define USB_WRITE_TIMEOUT   pdMS_TO_TICKS(100)

bool microros_usb_open(struct uxrCustomTransport *transport)
{
    (void)transport;

    if (usb_serial_jtag_is_driver_installed()) {
        return true;
    }

    usb_serial_jtag_driver_config_t config = {
        .tx_buffer_size = USB_TX_BUF_SIZE,
        .rx_buffer_size = USB_RX_BUF_SIZE,
    };

    return usb_serial_jtag_driver_install(&config) == ESP_OK;
}

bool microros_usb_close(struct uxrCustomTransport *transport)
{
    (void)transport;
    // Keep the driver installed so a reconnect can reopen instantly.
    return true;
}

size_t microros_usb_write(struct uxrCustomTransport *transport, const uint8_t *buf, size_t len, uint8_t *err)
{
    (void)transport;

    int written = usb_serial_jtag_write_bytes(buf, len, USB_WRITE_TIMEOUT);
    if (written < 0) {
        *err = 1;
        return 0;
    }
    return (size_t)written;
}

size_t microros_usb_read(struct uxrCustomTransport *transport, uint8_t *buf, size_t len, int timeout, uint8_t *err)
{
    (void)transport;

    int read = usb_serial_jtag_read_bytes(buf, len, pdMS_TO_TICKS(timeout));
    if (read < 0) {
        *err = 1;
        return 0;
    }
    return (size_t)read;
}
