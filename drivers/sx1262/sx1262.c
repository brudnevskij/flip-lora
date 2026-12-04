#include "sx1262.h"

#include <furi.h>
#include <furi_hal.h>

#define TAG "SX1262"

#define RESET_TIMEOUT_MS      100
#define RESET_PULSE_US        100
#define BUSY_POLL_INTERVAL_US 10

static const GpioPin* const reset_pin = &gpio_ext_pc3;
static const GpioPin* const busy_pin = &gpio_ext_pb2;
//static const GpioPin* const dio1_pin = &gpio_ext_pc1;

static const FuriHalSpiBusHandle* const spi_bus_handle = &furi_hal_spi_bus_handle_external;

void sx1262_init(void) {
    // writing to reset_pin while using
    furi_hal_gpio_write(reset_pin, true);
    furi_hal_gpio_init(reset_pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(busy_pin, GpioModeInput, GpioPullNo, GpioSpeedLow);
    furi_hal_spi_bus_handle_init(spi_bus_handle);
}

void sx1262_deinit(void) {
    furi_hal_gpio_init(busy_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(reset_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_spi_bus_handle_deinit(spi_bus_handle);
}

bool sx1262_reset(void) {
    furi_hal_gpio_write(reset_pin, false);
    furi_delay_us(RESET_PULSE_US);
    furi_hal_gpio_write(reset_pin, true);

    return sx1262_wait_busy(RESET_TIMEOUT_MS);
}

bool sx1262_wait_busy(uint32_t timeout_ms) {
    uint32_t timeout_ticks = furi_ms_to_ticks(timeout_ms);
    uint32_t start = furi_get_tick();
    do {
        if(!furi_hal_gpio_read(busy_pin)) {
            return true;
        }
        furi_delay_us(BUSY_POLL_INTERVAL_US);
    } while(furi_get_tick() - start < timeout_ticks);

    return false;
}
