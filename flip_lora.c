#include <furi.h>
#include <furi_hal.h>
#include "drivers/sx1262/sx1262.h"

#define TAG "FlipLoRa"

int32_t flip_lora_app(void* p) {
    UNUSED(p);

    FURI_LOG_I(TAG, "PROGRAM STARTED");
    sx1262_init();
    FURI_LOG_I(TAG, "SX INIT");
    uint32_t start = furi_get_tick();
    bool reset = sx1262_reset();
    uint32_t end = furi_get_tick();
    FURI_LOG_I(TAG, "SX RESET \n ticks elapsed: %lu, \n reset result: %b", end - start, reset);
    sx1262_deinit();
    FURI_LOG_I(TAG, "SX DEINIT");

    return 0;
}
