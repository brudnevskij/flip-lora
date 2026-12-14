#include "mt_header.h"

static uint32_t read_u32_le(const uint8_t* p) {
    return ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

bool mt_header_parse(const uint8_t* raw, size_t len, MtHeader* out) {
    if(len < MT_HEADER_LEN) {
        return false;
    }

    out->to = read_u32_le(raw);
    out->from = read_u32_le(&raw[4]);
    out->id = read_u32_le(&raw[8]);

    uint8_t flags = raw[12];
    out->hop_limit = flags & 0x07;
    out->want_ack = flags & 0x08;
    out->via_mqtt = flags & 0x10;
    out->hop_start = (flags >> 5);

    out->channel_hash = raw[13];
    out->next_hop = raw[14];
    out->relay_node = raw[15];
    return true;
}
