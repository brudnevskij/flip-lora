#include "../meshtastic/mt_header.h"
#include "test.h"

/* Every field distinct, so a swapped or misaligned field cannot pass. */
static const uint8_t vec[MT_HEADER_LEN] = {
    0x78, 0x56, 0x34, 0x12, /* to   = 0x12345678 */
    0xEF, 0xBE, 0xAD, 0xDE, /* from = 0xDEADBEEF */
    0x01, 0x02, 0x03, 0x84, /* id   = 0x84030201 (top bit set) */
    0x7B,                   /* flags: hop_start=3, via_mqtt=1, want_ack=1, hop_limit=3 */
    0x08,                   /* channel hash (LongFast default) */
    0xA1,                   /* next_hop */
    0xB2,                   /* relay_node */
};

static void test_fields(void) {
    MtHeader h;
    CHECK(mt_header_parse(vec, sizeof(vec), &h));
    CHECK(h.to == 0x12345678u);
    CHECK(h.from == 0xDEADBEEFu);
    CHECK(h.id == 0x84030201u);
    CHECK(h.hop_limit == 3);
    CHECK(h.want_ack == true);
    CHECK(h.via_mqtt == true);
    CHECK(h.hop_start == 3);
    CHECK(h.channel_hash == 0x08);
    CHECK(h.next_hop == 0xA1);
    CHECK(h.relay_node == 0xB2);
}

static void test_flags_exhaustive(void) {
    uint8_t buf[MT_HEADER_LEN] = {0};
    for(unsigned f = 0; f < 256; f++) {
        buf[12] = (uint8_t)f;
        MtHeader h;
        CHECK(mt_header_parse(buf, sizeof(buf), &h));
        CHECK(h.hop_limit == (f & 0x07));
        CHECK(h.want_ack == ((f & 0x08) != 0));
        CHECK(h.via_mqtt == ((f & 0x10) != 0));
        CHECK(h.hop_start == (f >> 5));
    }
}

static void test_broadcast(void) {
    uint8_t buf[MT_HEADER_LEN] = {0xFF, 0xFF, 0xFF, 0xFF};
    MtHeader h;
    CHECK(mt_header_parse(buf, sizeof(buf), &h));
    CHECK(h.to == MT_BROADCAST);
}

static void test_too_short(void) {
    MtHeader h;
    CHECK(!mt_header_parse(vec, MT_HEADER_LEN - 1, &h));
    CHECK(!mt_header_parse(vec, 0, &h));
}

int main(void) {
    test_fields();
    test_flags_exhaustive();
    test_broadcast();
    test_too_short();
    TEST_SUMMARY();
}
