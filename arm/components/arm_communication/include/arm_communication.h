/**
 * @file arm_command.h
 * @brief Header file for arm_command.c
 */

#pragma once

#include <stdint.h>

typedef struct __attribute__((packed))
{
    uint8_t invalid;
    uint8_t header;

    int8_t stepper1;
    int8_t stepper2;
    int8_t stepper3;

} arm_command_packet_t;

void arm_communication_task(void *pvParameters);
