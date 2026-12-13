#pragma once

#include <stdbool.h>
#include <stdint.h>

void regulatory_init(void);

bool regulatory_can_transmit(uint32_t frequency_hz, uint32_t bandwidth_hz, int8_t power_dbm);

bool regulatory_reserve_tx(uint32_t frequency_hz, uint32_t max_airtime_ms);

uint32_t regulatory_get_remaining_ms(void);
