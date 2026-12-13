#include "airtime.h"

uint32_t lora_airtime_ms(
    uint8_t payload_size,
    uint8_t sf,
    uint32_t bandwidth_hz,
    uint8_t cr,
    uint16_t preamble_length,
    bool crc_enabled,
    bool implicit_header,
    bool ldro) {
    if(sf < 7 || sf > 12 || bandwidth_hz == 0 || cr < 1 || cr > 4) {
        return 0;
    }

    int32_t numerator =
        8 * payload_size - 4 * sf + 28 + (crc_enabled ? 16 : 0) - (implicit_header ? 20 : 0);

    uint32_t denominator = 4U * (sf - (ldro ? 2U : 0U));

    uint32_t payload_symbols = 8;

    if(numerator > 0) {
        uint32_t blocks = ((uint32_t)numerator + denominator - 1) / denominator;

        payload_symbols += blocks * (cr + 4U);
    }

    // Work in quarter-symbols to avoid floating-point arithmetic.
    uint32_t quarter_symbols = 4U * preamble_length + 17U + 4U * payload_symbols;

    uint64_t airtime_numerator = (uint64_t)quarter_symbols * (1UL << sf) * 1000U;

    uint64_t airtime_denominator = 4ULL * bandwidth_hz;

    // Round upwards to avoid underestimating airtime.
    return (uint32_t)((airtime_numerator + airtime_denominator - 1) / airtime_denominator);
}
