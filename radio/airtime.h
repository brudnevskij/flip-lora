#pragma once

#include <stdint.h>
#include <stdbool.h>

uint32_t lora_airtime_ms(
    uint8_t payload_size,
    uint8_t sf,
    uint32_t bandwidth_hz,
    uint8_t cr,
    uint16_t preamble_length,
    bool crc_enabled,
    bool implicit_header,
    bool ldro);
