#include "sx1262.h"
#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#define TAG "SX1262"

#define RESET_TIMEOUT_MS                100
#define RESET_PULSE_US                  100
#define BUSY_POLL_INTERVAL_US           10
#define SPI_TIMEOUT_MS                  100
#define TCXO_STARTUP_DELAY              0x000280
// voltage for 1.7 volts
#define TCXO_VOLTAGE                    0x01
#define SX1262_CALIBRATE_ALL            0x7F
#define CALIBRATION_TIMEOUT_MS          100
#define SX1262_BUSY_GUARD_DELAY_US      10
#define SX1262_XTAL_FREQ_HZ             32000000ULL
#define SX1262_PLL_SHIFT                25
#define SX1262_REG_LORA_SYNC_WORD_MSB   0x0740
#define SX1262_REG_LORA_SYNC_WORD_LSB   0x0741
#define SX1262_REG_IQ_POLARITY          0x0736
#define SX1262_IQ_POLARITY_MASK         (1U << 2)
#define SX1262_MAX_PAYLOAD_SIZE         255
#define SX1262_READ_BUFFER_HEADER_SIZE  3
#define SX1262_TX_POWER_MIN_DBM         (-9)
#define SX1262_TX_POWER_MAX_DBM         22
#define SX1262_TX_TIMEOUT_MAX           0xFFFFFFU
#define SX1262_WRITE_BUFFER_HEADER_SIZE 2

// SPI cmds
#define SX1262_CMD_GET_DEVICE_ERRORS          0x17
#define SX1262_CMD_SET_DIO3_AS_TCXO_CTRL      0x97
#define SX1262_CMD_GET_STATUS                 0xC0
#define SX1262_CMD_CLEAR_DEVICE_ERRORS        0x07
#define SX1262_CMD_CALIBRATE                  0x89
#define SX1262_CMD_SET_STANDBY                0x80
#define SX1262_CMD_SET_DIO2_AS_RF_SWITCH_CTRL 0x9D
#define SX1262_CMD_SET_REGULATOR_MODE         0x96
#define SX1262_CMD_CALIBRATE_IMAGE            0x98
#define SX1262_CMD_SET_PACKET_TYPE            0x8A
#define SX1262_CMD_SET_RF_FREQUENCY           0x86
#define SX1262_CMD_SET_MODULATION_PARAMS      0x8B
#define SX1262_CMD_SET_BUFFER_BASE_ADDRESS    0x8F
#define SX1262_CMD_WRITE_REGISTER             0x0D
#define SX1262_CMD_READ_REGISTER              0x1D
#define SX1262_CMD_SET_DIO_IRQ_PARAMS         0x08
#define SX1262_CMD_GET_IRQ_STATUS             0x12
#define SX1262_CMD_SET_RX                     0x82
#define SX1262_CMD_CLEAR_IRQ_STATUS           0x02
#define SX1262_CMD_GET_RX_BUFFER_STATUS       0x13
#define SX1262_CMD_READ_BUFFER                0x1E
#define SX1262_CMD_GET_PACKET_STATUS          0x14
#define SX1262_CMD_GET_RSSI_INST              0x15
#define SX1262_CMD_SET_PA_CONFIG              0x95
#define SX1262_CMD_SET_TX_PARAMS              0x8E
#define SX1262_CMD_SET_TX                     0x83
#define SX1262_CMD_WRITE_BUFFER               0x0E
#define SX1262_CMD_SET_PACKET_PARAMS          0x8C

static const GpioPin* const reset_pin = &gpio_ext_pc3;
static const GpioPin* const busy_pin = &gpio_ext_pb2;
static const GpioPin* const rxen_pin = &gpio_ext_pc0;
static const GpioPin* const txen_pin = &gpio_usart_rx;

static const FuriHalSpiBusHandle* const spi_bus_handle = &furi_hal_spi_bus_handle_external;

typedef enum {
    SX1262_RF_SWITCH_OFF,
    SX1262_RF_SWITCH_RX,
    SX1262_RF_SWITCH_TX,
} Sx1262RfSwitchMode;

static void sx1262_set_rf_switch(Sx1262RfSwitchMode mode) {
    // Disable both paths before switching.
    furi_hal_gpio_write(rxen_pin, false);
    furi_hal_gpio_write(txen_pin, false);

    switch(mode) {
    case SX1262_RF_SWITCH_RX:
        furi_hal_gpio_write(rxen_pin, true);
        break;

    case SX1262_RF_SWITCH_TX:
        furi_hal_gpio_write(txen_pin, true);
        break;

    case SX1262_RF_SWITCH_OFF:
        break;
    }
}

void sx1262_init(void) {
    furi_hal_gpio_write(reset_pin, true);

    furi_hal_gpio_init(reset_pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);

    furi_hal_gpio_init(busy_pin, GpioModeInput, GpioPullNo, GpioSpeedLow);

    // Preload output levels.
    furi_hal_gpio_write(rxen_pin, false);
    furi_hal_gpio_write(txen_pin, false);

    furi_hal_gpio_init(rxen_pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);

    furi_hal_gpio_init(txen_pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);

    sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);

    furi_hal_spi_bus_handle_init(spi_bus_handle);
}

void sx1262_deinit(void) {
    sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);

    furi_hal_gpio_init(rxen_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);

    furi_hal_gpio_init(txen_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);

    furi_hal_gpio_init(busy_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);

    furi_hal_gpio_init(reset_pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);

    furi_hal_spi_bus_handle_deinit(spi_bus_handle);
}

bool sx1262_reset(void) {
    sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);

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

static bool sx1262_transfer(
    const uint8_t* const tx_buffer,
    uint8_t* const rx_buffer,
    uint32_t timeout_ms,
    size_t size) {
    // Ensure the radio is ready to accept a command.
    if(!sx1262_wait_busy(timeout_ms)) {
        return false;
    }

    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_external);

    bool success = furi_hal_spi_bus_trx(
        &furi_hal_spi_bus_handle_external, tx_buffer, rx_buffer, size, timeout_ms);

    furi_hal_spi_release(&furi_hal_spi_bus_handle_external);

    if(!success) {
        return false;
    }

    // Allow the radio to assert BUSY after NSS goes HIGH.
    furi_delay_us(SX1262_BUSY_GUARD_DELAY_US);

    // Wait until internal command processing completes.
    return sx1262_wait_busy(timeout_ms);
}

bool sx1262_get_status(uint8_t* status) {
    if(status == NULL) {
        return false;
    }

    const uint8_t tx_buffer[2] = {SX1262_CMD_GET_STATUS, 0x00};
    uint8_t rx_buffer[2] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }
    *status = rx_buffer[1];

    return true;
}

bool sx1262_get_device_errors(uint16_t* errors) {
    if(errors == NULL) {
        return false;
    }

    const uint8_t tx_buffer[4] = {SX1262_CMD_GET_DEVICE_ERRORS, 0x00, 0x00, 0x00};

    uint8_t rx_buffer[4] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    *errors = ((uint16_t)rx_buffer[2] << 8) | rx_buffer[3];

    return true;
}

bool sx1262_set_tcxo(uint8_t voltage, uint32_t delay) {
    if(voltage > 0x07 || delay > 0xFFFFFF) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_DIO3_AS_TCXO_CTRL,
        voltage,
        (uint8_t)(delay >> 16),
        (uint8_t)(delay >> 8),
        (uint8_t)delay,
    };

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_clear_device_errors(void) {
    const uint8_t tx_buffer[] = {SX1262_CMD_CLEAR_DEVICE_ERRORS, 0x00, 0x00};
    uint8_t rx_buffer[sizeof(tx_buffer)] = {0x00};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_calibrate(uint8_t mask) {
    if(mask & 0x80) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_CALIBRATE,
        mask,
    };

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_standby(Sx1262StandbyMode mode) {
    if(mode != SX1262_STDBY_RC && mode != SX1262_STDBY_XOSC) {
        return false;
    }

    const uint8_t tx_buffer[] = {SX1262_CMD_SET_STANDBY, (uint8_t)mode};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);

    return true;
}

bool sx1262_set_dio2_as_rf_switch_ctrl(bool enable) {
    const uint8_t tx_buffer[] = {SX1262_CMD_SET_DIO2_AS_RF_SWITCH_CTRL, enable ? 0x01 : 0x00};
    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_regulator_mode(Sx1262RegulatorMode mode) {
    const uint8_t tx_buffer[] = {SX1262_CMD_SET_REGULATOR_MODE, mode};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_calibrate_image(Sx1262ImageCalibrationBand band) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_CALIBRATE_IMAGE, (uint8_t)(band >> 8), (uint8_t)(band & 0xFF)};
    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_packet_type(Sx1262PacketType packet_type) {
    const uint8_t tx_buffer[] = {SX1262_CMD_SET_PACKET_TYPE, packet_type};
    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_rf_frequency(uint32_t frequency_hz) {
    const uint32_t rf_word =
        (uint32_t)(((uint64_t)frequency_hz << SX1262_PLL_SHIFT) / SX1262_XTAL_FREQ_HZ);

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_RF_FREQUENCY,
        (uint8_t)(rf_word >> 24),
        (uint8_t)(rf_word >> 16),
        (uint8_t)(rf_word >> 8),
        (uint8_t)rf_word};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_lora_modulation_params(
    Sx1262LoraSpreadingFactor sf,
    Sx1262LoraBandwidth bw,
    Sx1262LoraCodingRate cr,
    bool ldro) {
    const uint8_t tx_buffer[] = {SX1262_CMD_SET_MODULATION_PARAMS, sf, bw, cr, ldro ? 0x01 : 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_lora_packet_params(
    uint16_t preamble_length,
    Sx1262LoraHeaderType header_type,
    uint8_t payload_length,
    bool crc_enabled,
    bool invert_iq) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_PACKET_PARAMS,
        (uint8_t)(preamble_length >> 8),
        (uint8_t)(preamble_length & 0xFF),
        header_type,
        payload_length,
        crc_enabled ? 0x01 : 0x00,
        invert_iq ? 0x01 : 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_buffer_base_address(uint8_t tx_base_address, uint8_t rx_base_address) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_BUFFER_BASE_ADDRESS, tx_base_address, rx_base_address};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_write_register(uint16_t address, uint8_t value) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_WRITE_REGISTER, (uint8_t)(address >> 8), (uint8_t)(address & 0xFF), value};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_read_register(uint16_t address, uint8_t* value) {
    if(!value) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_READ_REGISTER, (uint8_t)(address >> 8), (uint8_t)(address & 0xFF), 0x00, 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    *value = rx_buffer[4];

    return true;
}

bool sx1262_set_lora_sync_word(uint16_t sync_word) {
    if(!sx1262_write_register(SX1262_REG_LORA_SYNC_WORD_MSB, (uint8_t)(sync_word >> 8))) {
        return false;
    }

    return sx1262_write_register(SX1262_REG_LORA_SYNC_WORD_LSB, (uint8_t)(sync_word & 0xFF));
}

bool sx1262_fix_iq_polarity(bool invert_iq) {
    uint8_t value = 0;

    if(!sx1262_read_register(SX1262_REG_IQ_POLARITY, &value)) {
        return false;
    }

    if(invert_iq) {
        value &= ~SX1262_IQ_POLARITY_MASK;
    } else {
        value |= SX1262_IQ_POLARITY_MASK;
    }

    return sx1262_write_register(SX1262_REG_IQ_POLARITY, value);
}

bool sx1262_set_dio_irq_params(
    uint16_t irq_mask,
    uint16_t dio1_mask,
    uint16_t dio2_mask,
    uint16_t dio3_mask) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_DIO_IRQ_PARAMS,
        (uint8_t)(irq_mask >> 8),
        (uint8_t)irq_mask,
        (uint8_t)(dio1_mask >> 8),
        (uint8_t)dio1_mask,
        (uint8_t)(dio2_mask >> 8),
        (uint8_t)dio2_mask,
        (uint8_t)(dio3_mask >> 8),
        (uint8_t)dio3_mask};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_get_irq_status(uint16_t* irq_status) {
    if(!irq_status) {
        return false;
    }

    const uint8_t tx_buffer[] = {SX1262_CMD_GET_IRQ_STATUS, 0x00, 0x00, 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    *irq_status = ((uint16_t)rx_buffer[2] << 8) | rx_buffer[3];

    return true;
}

bool sx1262_clear_irq_status(uint16_t irq_mask) {
    const uint8_t tx_buffer[] = {
        SX1262_CMD_CLEAR_IRQ_STATUS, (uint8_t)(irq_mask >> 8), (uint8_t)irq_mask};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_rx(uint32_t timeout) {
    if(timeout > 0xFFFFFF) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_RX, (uint8_t)(timeout >> 16), (uint8_t)(timeout >> 8), (uint8_t)timeout};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    sx1262_set_rf_switch(SX1262_RF_SWITCH_RX);

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);
        return false;
    }

    return true;
}

bool sx1262_get_rx_buffer_status(Sx1262RxBufferStatus* status) {
    if(!status) {
        return false;
    }

    const uint8_t tx_buffer[] = {SX1262_CMD_GET_RX_BUFFER_STATUS, 0x00, 0x00, 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    status->payload_length = rx_buffer[2];
    status->start_pointer = rx_buffer[3];

    return true;
}

bool sx1262_read_buffer(uint8_t offset, uint8_t* data, uint8_t length) {
    if(!data || length == 0) {
        return false;
    }

    uint8_t tx_buffer[SX1262_MAX_PAYLOAD_SIZE + SX1262_READ_BUFFER_HEADER_SIZE] = {0};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    tx_buffer[0] = SX1262_CMD_READ_BUFFER;
    tx_buffer[1] = offset;

    size_t transfer_size = length + SX1262_READ_BUFFER_HEADER_SIZE;

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, transfer_size)) {
        return false;
    }

    memcpy(data, rx_buffer + SX1262_READ_BUFFER_HEADER_SIZE, length);

    return true;
}

bool sx1262_get_lora_packet_status(Sx1262LoraPacketStatus* status) {
    if(!status) {
        return false;
    }

    const uint8_t tx_buffer[] = {SX1262_CMD_GET_PACKET_STATUS, 0x00, 0x00, 0x00, 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    status->rssi = -(float)rx_buffer[2] / 2.0f;
    status->snr = (float)(int8_t)rx_buffer[3] / 4.0f;
    status->signal_rssi = -(float)rx_buffer[4] / 2.0f;

    return true;
}

bool sx1262_get_rssi_inst(float* rssi) {
    if(!rssi) {
        return false;
    }

    const uint8_t tx_buffer[] = {SX1262_CMD_GET_RSSI_INST, 0x00, 0x00};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        return false;
    }

    *rssi = -(float)rx_buffer[2] / 2.0f;

    return true;
}

bool sx1262_set_pa_config(uint8_t pa_duty_cycle, uint8_t hp_max) {
    if(pa_duty_cycle > 0x04 || hp_max > 0x07) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_PA_CONFIG, pa_duty_cycle, hp_max, SX1262_PA_DEVICE_SEL, SX1262_PA_LUT};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_tx_params(int8_t power, Sx1262RampTime ramp_time) {
    if(power < SX1262_TX_POWER_MIN_DBM || power > SX1262_TX_POWER_MAX_DBM) {
        return false;
    }

    if(ramp_time > SX1262_RAMP_3400_US) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_TX_PARAMS,
        (uint8_t)power,
        (uint8_t)ramp_time,
    };

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer));
}

bool sx1262_set_tx(uint32_t timeout) {
    if(timeout > SX1262_TX_TIMEOUT_MAX) {
        return false;
    }

    const uint8_t tx_buffer[] = {
        SX1262_CMD_SET_TX,
        (uint8_t)(timeout >> 16),
        (uint8_t)(timeout >> 8),
        (uint8_t)timeout,
    };

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    sx1262_set_rf_switch(SX1262_RF_SWITCH_TX);

    if(!sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, sizeof(tx_buffer))) {
        sx1262_set_rf_switch(SX1262_RF_SWITCH_OFF);
        return false;
    }

    return true;
}

bool sx1262_write_buffer(uint8_t offset, const uint8_t* data, uint8_t length) {
    if(!data || length == 0) {
        return false;
    }

    uint8_t tx_buffer[SX1262_MAX_PAYLOAD_SIZE + SX1262_WRITE_BUFFER_HEADER_SIZE] = {0};

    uint8_t rx_buffer[sizeof(tx_buffer)] = {0};

    tx_buffer[0] = SX1262_CMD_WRITE_BUFFER;
    tx_buffer[1] = offset;

    memcpy(tx_buffer + SX1262_WRITE_BUFFER_HEADER_SIZE, data, length);

    size_t transfer_size = length + SX1262_WRITE_BUFFER_HEADER_SIZE;

    return sx1262_transfer(tx_buffer, rx_buffer, SPI_TIMEOUT_MS, transfer_size);
}
