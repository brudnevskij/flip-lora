#include "regulatory.h"

#include <furi.h>

#define TAG "Regulatory"

#define REGULATORY_MAX_TX_POWER_DBM 0

#define REGULATORY_MAX_AIRTIME_MS   5000U
#define REGULATORY_TIMING_MARGIN_MS 1000U

#define REGULATORY_STARTUP_COOLDOWN_MS 600000U

typedef struct {
    uint32_t min_frequency_hz;
    uint32_t max_frequency_hz;
    uint8_t duty_cycle_percent;
} RegulatoryBand;

static const RegulatoryBand bands[] = {
    {
        .min_frequency_hz = 868000000UL,
        .max_frequency_hz = 868600000UL,
        .duty_cycle_percent = 1,
    },
    {
        .min_frequency_hz = 869400000UL,
        .max_frequency_hz = 869650000UL,
        .duty_cycle_percent = 10,
    },
};

static uint32_t last_tx_tick;
static uint32_t cooldown_ticks;
static bool initialized;

static const RegulatoryBand* regulatory_find_band(uint32_t frequency_hz, uint32_t bandwidth_hz) {
    uint64_t half_bw = ((uint64_t)bandwidth_hz + 1U) / 2U;

    if(frequency_hz < half_bw) {
        return NULL;
    }

    uint64_t lower = frequency_hz - half_bw;
    uint64_t upper = frequency_hz + half_bw;

    for(size_t i = 0; i < COUNT_OF(bands); i++) {
        if(lower >= bands[i].min_frequency_hz && upper <= bands[i].max_frequency_hz) {
            return &bands[i];
        }
    }

    return NULL;
}

void regulatory_init(void) {
    last_tx_tick = furi_get_tick();

    cooldown_ticks = furi_ms_to_ticks(REGULATORY_STARTUP_COOLDOWN_MS);

    initialized = true;
}

bool regulatory_can_transmit(uint32_t frequency_hz, uint32_t bandwidth_hz, int8_t power_dbm) {
    if(!initialized || bandwidth_hz == 0) {
        return false;
    }

    if(!regulatory_find_band(frequency_hz, bandwidth_hz)) {
        FURI_LOG_W(TAG, "Frequency or bandwidth rejected");
        return false;
    }

    if(power_dbm > REGULATORY_MAX_TX_POWER_DBM) {
        FURI_LOG_W(TAG, "TX power rejected");
        return false;
    }

    if(regulatory_get_remaining_ms() > 0) {
        FURI_LOG_W(TAG, "Duty cycle cooldown active");
        return false;
    }

    return true;
}

bool regulatory_reserve_tx(uint32_t frequency_hz, uint32_t max_airtime_ms) {
    if(!initialized || max_airtime_ms == 0 || max_airtime_ms > REGULATORY_MAX_AIRTIME_MS ||
       regulatory_get_remaining_ms() > 0) {
        return false;
    }

    const RegulatoryBand* band = regulatory_find_band(frequency_hz, 0);

    if(!band) {
        return false;
    }

    uint32_t reserved_ms = max_airtime_ms + REGULATORY_TIMING_MARGIN_MS;

    uint32_t cooldown_ms = (reserved_ms * 100U) / band->duty_cycle_percent;

    last_tx_tick = furi_get_tick();
    cooldown_ticks = furi_ms_to_ticks(cooldown_ms);

    FURI_LOG_I(TAG, "TX cooldown: %lu ms", (unsigned long)cooldown_ms);

    return true;
}

uint32_t regulatory_get_remaining_ms(void) {
    if(!initialized) {
        return UINT32_MAX;
    }

    uint32_t elapsed = furi_get_tick() - last_tx_tick;

    if(elapsed >= cooldown_ticks) {
        // Prevent an expired cooldown becoming active after tick wrap.
        cooldown_ticks = 0;
        return 0;
    }

    uint32_t remaining = cooldown_ticks - elapsed;

    return (uint32_t)(((uint64_t)remaining * 1000U + furi_kernel_get_tick_frequency() - 1U) /
                      furi_kernel_get_tick_frequency());
}
