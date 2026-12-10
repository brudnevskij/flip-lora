#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LORA_MAX_PAYLOAD_SIZE 255

typedef struct {
    uint32_t timestamp;
    uint8_t payload[LORA_MAX_PAYLOAD_SIZE];
    uint8_t payload_size;
    float rssi;
    float snr;
    float signal_rssi;
} LoRaPacket;

bool packet_logger_append(const char* message, size_t size);
bool packet_logger_save(const LoRaPacket* packet);
