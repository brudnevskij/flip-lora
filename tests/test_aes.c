#include "../crypto/aes.h"
#include "test.h"

static void test_key_expansion_128(void) {
    uint8_t key[16], exp_last[16];
    hex_to_bytes("2b7e151628aed2a6abf7158809cf4f3c", key, sizeof key);
    hex_to_bytes("d014f9a8c9ee2589e13f0cc8b6630ca6", exp_last, sizeof exp_last);

    AesContext ctx;
    CHECK(aes_init(&ctx, key, 16));
    CHECK(ctx.rounds == 10);
    CHECK_BYTES("round key 10", &ctx.round_keys[160], exp_last, 16);
}

static void test_bad_key_len(void) {
    AesContext ctx;
    uint8_t key[24] = {0};
    CHECK(!aes_init(&ctx, key, 24));
}

int main(void) {
    test_key_expansion_128();
    test_bad_key_len();
    TEST_SUMMARY();
}
