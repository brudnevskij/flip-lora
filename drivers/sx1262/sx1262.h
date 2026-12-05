#pragma once

#include <stdbool.h>
#include <stdint.h>

void sx1262_init(void);
void sx1262_deinit(void);

bool sx1262_reset(void);
bool sx1262_wait_busy(uint32_t timeout_ms);
bool sx1262_get_status(uint8_t* status);
bool sx1262_get_device_errors(uint16_t* errors);

bool sx1262_set_tcxo(uint8_t voltage, uint32_t delay);
bool sx1262_clear_device_errors(void);
bool sx1262_calibrate(uint8_t mask);
