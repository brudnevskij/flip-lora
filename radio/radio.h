#pragma once

#include "../flip_lora.h"

bool flip_lora_radio_init(void);

bool flip_lora_radio_start_rx(FlipLoRaState* state);

bool flip_lora_radio_transmit(FlipLoRaState* state, const uint8_t* payload, size_t size);

bool flip_lora_radio_process_irq(FlipLoRaState* state, uint16_t irq);

bool flip_lora_radio_poll(FlipLoRaState* state, bool* redraw);

void flip_lora_radio_deinit(void);
