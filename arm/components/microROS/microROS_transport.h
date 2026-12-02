#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uxr/client/transport.h>

bool microros_usb_open(struct uxrCustomTransport *transport);
bool microros_usb_close(struct uxrCustomTransport *transport);
size_t microros_usb_write(struct uxrCustomTransport *transport, const uint8_t *buf, size_t len, uint8_t *err);
size_t microros_usb_read(struct uxrCustomTransport *transport, uint8_t *buf, size_t len, int timeout, uint8_t *err);
