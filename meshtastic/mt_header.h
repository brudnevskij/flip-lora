#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_HEADER_LEN 16
#define MT_BROADCAST  0xFFFFFFFFu

/* Flag bits, mirroring PACKET_FLAGS_* in Meshtastic's RadioInterface.h */
#define MT_FLAG_HOP_LIMIT_MASK  0x07u
#define MT_FLAG_WANT_ACK_MASK   0x08u
#define MT_FLAG_VIA_MQTT_MASK   0x10u
#define MT_FLAG_HOP_START_MASK  0xE0u
#define MT_FLAG_HOP_START_SHIFT 5

typedef struct {
    uint32_t to;
    uint32_t from;
    uint32_t id;
    uint8_t hop_limit;
    uint8_t hop_start;
    bool want_ack;
    bool via_mqtt;
    uint8_t channel_hash;
    uint8_t next_hop;
    uint8_t relay_node;
} MtHeader;

bool mt_header_parse(const uint8_t* raw, size_t len, MtHeader* out);
