#include "radio.h"
#include "../drivers/sx1262/sx1262.h"
#include "../storage/packet_logger.h"
#include <furi_hal.h>
#include <string.h>
#include "regulatory.h"
#include "airtime.h"

#define TAG "FlipLoRaRadio"

#define TCXO_VOLTAGE       0x02
#define TCXO_STARTUP_DELAY 640
#define CALIBRATE_ALL      0x7F

#define MESHTASTIC_FREQUENCY_HZ 869525000UL
#define MESHTASTIC_SYNC_WORD    0x24B4
#define MESHTASTIC_PREAMBLE     16

#define RSSI_SAMPLE_INTERVAL_MS 100

#define FLIP_LORA_TX_POWER_DBM     0
#define FLIP_LORA_TX_TIMEOUT_MS    5000U
#define FLIP_LORA_TX_BUFFER_OFFSET 0x00
#define FLIP_LORA_BANDWIDTH_HZ     250000UL
#define FLIP_LORA_SF               11U
#define FLIP_LORA_BANDWIDTH_HZ     250000UL
#define FLIP_LORA_CR               1U
#define FLIP_LORA_CRC_ENABLED      true
#define FLIP_LORA_IMPLICIT         false
#define FLIP_LORA_LDRO             false

#define FLIP_LORA_TX_MARGIN_MS 100U

static uint32_t last_rssi_tick;

static void flip_lora_push_rssi(FlipLoRaState* state, float rssi) {
    FlipLoRaRssi* history = &state->rssi;

    history->instant = rssi;
    history->valid = true;

    history->history[history->head] = rssi;

    history->head = (history->head + 1) % RSSI_HISTORY_SIZE;

    if(history->count < RSSI_HISTORY_SIZE) {
        history->count++;
    }
}

bool flip_lora_radio_configure(void) {
    uint16_t errors = 0;

    if(!sx1262_reset()) {
        FURI_LOG_E(TAG, "Reset failed");
        return false;
    }

    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        FURI_LOG_E(TAG, "STDBY_RC failed");
        return false;
    }

    if(!sx1262_set_tcxo(TCXO_VOLTAGE, TCXO_STARTUP_DELAY)) {
        FURI_LOG_E(TAG, "TCXO configuration failed");
        return false;
    }

    if(!sx1262_set_regulator_mode(SX1262_REGULATOR_DCDC)) {
        FURI_LOG_E(TAG, "Regulator configuration failed");
        return false;
    }

    if(!sx1262_clear_device_errors()) {
        FURI_LOG_E(TAG, "Clear errors failed");
        return false;
    }

    if(!sx1262_calibrate(CALIBRATE_ALL)) {
        FURI_LOG_E(TAG, "Calibration failed");
        return false;
    }

    if(!sx1262_calibrate_image(SX1262_IMAGE_863_870)) {
        FURI_LOG_E(TAG, "Image calibration failed");
        return false;
    }

    // RF switch is controlled by our fixed RXEN/TXEN
    if(!sx1262_set_dio2_as_rf_switch_ctrl(false)) {
        FURI_LOG_E(TAG, "DIO2 configuration failed");
        return false;
    }

    if(!sx1262_set_pa_config(SX1262_PA_DUTY_CYCLE_14_DBM, SX1262_PA_HP_MAX_14_DBM)) {
        FURI_LOG_E(TAG, "Failed to configure PA");
        return false;
    }

    if(!sx1262_set_tx_params(FLIP_LORA_TX_POWER_DBM, SX1262_RAMP_200_US)) {
        FURI_LOG_E(TAG, "Failed to configure TX params");
        return false;
    }

    // Meshtastic configuration.
    if(!sx1262_set_packet_type(PACKET_TYPE_LORA)) {
        FURI_LOG_E(TAG, "Packet type failed");
        return false;
    }

    if(!sx1262_set_rf_frequency(MESHTASTIC_FREQUENCY_HZ)) {
        FURI_LOG_E(TAG, "RF frequency failed");
        return false;
    }

    if(!sx1262_set_lora_modulation_params(
           SX1262_LORA_SF11, SX1262_LORA_BW_250, SX1262_LORA_CR_4_5, false)) {
        FURI_LOG_E(TAG, "Modulation params failed");
        return false;
    }

    if(!sx1262_set_lora_packet_params(
           MESHTASTIC_PREAMBLE, SX1262_LORA_HEADER_EXPLICIT, MAX_PAYLOAD_SIZE, true, false)) {
        FURI_LOG_E(TAG, "Packet params failed");
        return false;
    }

    if(!sx1262_fix_iq_polarity(false)) {
        FURI_LOG_E(TAG, "IQ workaround failed");
        return false;
    }

    if(!sx1262_set_buffer_base_address(0x00, 0x00)) {
        FURI_LOG_E(TAG, "Buffer configuration failed");
        return false;
    }

    if(!sx1262_set_lora_sync_word(MESHTASTIC_SYNC_WORD)) {
        FURI_LOG_E(TAG, "Sync word failed");
        return false;
    }

    // Verify sync word.
    uint8_t msb = 0;
    uint8_t lsb = 0;

    if(!sx1262_read_register(0x0740, &msb) || !sx1262_read_register(0x0741, &lsb)) {
        FURI_LOG_E(TAG, "Sync word read failed");
        return false;
    }

    uint16_t sync_word = ((uint16_t)msb << 8) | lsb;

    if(sync_word != MESHTASTIC_SYNC_WORD) {
        FURI_LOG_E(TAG, "Sync word mismatch");
        return false;
    }

    if(!sx1262_get_device_errors(&errors)) {
        return false;
    }

    if(errors != 0) {
        FURI_LOG_E(TAG, "Device errors: 0x%04X", (unsigned int)errors);

        return false;
    }

    // Polling IRQ configuration.
    if(!sx1262_set_dio_irq_params(
           SX1262_IRQ_ALL, SX1262_IRQ_NONE, SX1262_IRQ_NONE, SX1262_IRQ_NONE)) {
        return false;
    }

    if(!sx1262_clear_irq_status(SX1262_IRQ_ALL)) {
        return false;
    }

    FURI_LOG_I(TAG, "Radio  configured");

    return true;
}

void flip_lora_radio_handle_error(FlipLoRaState* state) {
    FURI_LOG_E(TAG, "Radio operation failed");

    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        FURI_LOG_W(TAG, "Failed to enter standby");
    }

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->radio_state = FlipLoRaRadioIdle;
    state->error = true;
    state->rssi.valid = false;

    furi_mutex_release(state->mutex);
}

bool flip_lora_radio_init(FlipLoRaState* state) {
    sx1262_init();
    regulatory_init();

    bool success = flip_lora_radio_configure();

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->radio_state = FlipLoRaRadioIdle;
    state->error = !success;
    state->rssi.valid = false;

    furi_mutex_release(state->mutex);

    if(!success) {
        flip_lora_radio_handle_error(state);
    }

    return success;
}

void flip_lora_radio_deinit(void) {
    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        FURI_LOG_W(TAG, "Standby failed");
    }

    sx1262_deinit();
}

static bool flip_lora_process_rx_irq(FlipLoRaState* state, uint16_t irq) {
    bool valid_packet = (irq & SX1262_IRQ_RX_DONE) &&
                        !(irq & (SX1262_IRQ_CRC_ERROR | SX1262_IRQ_HEADER_ERROR));

    Sx1262RxBufferStatus rx_status = {0};
    Sx1262LoraPacketStatus packet_status = {0};

    uint8_t payload[MAX_PAYLOAD_SIZE] = {0};

    if(valid_packet) {
        if(!sx1262_get_rx_buffer_status(&rx_status)) {
            return false;
        }

        if(rx_status.payload_length > 0 &&
           !sx1262_read_buffer(rx_status.start_pointer, payload, rx_status.payload_length)) {
            return false;
        }

        if(!sx1262_get_lora_packet_status(&packet_status)) {
            return false;
        }
    }

    if(!sx1262_clear_irq_status(irq)) {
        return false;
    }

    // Update shared application state.
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->stats.last_irq = irq;

    if(irq & SX1262_IRQ_PREAMBLE_DETECTED) {
        state->stats.preambles++;
    }

    if(irq & SX1262_IRQ_CRC_ERROR) {
        state->stats.crc_errors++;
    }

    if(irq & SX1262_IRQ_HEADER_ERROR) {
        state->stats.header_errors++;
    }

    if(valid_packet) {
        state->stats.packets++;

        state->received.rssi = packet_status.rssi;
        state->received.snr = packet_status.snr;
        state->received.signal_rssi = packet_status.signal_rssi;

        state->received.payload_length = rx_status.payload_length;

        memcpy(state->received.payload, payload, rx_status.payload_length);
    }

    furi_mutex_release(state->mutex);

    FURI_LOG_I(TAG, "IRQ: 0x%04X", (unsigned int)irq);

    if(irq & SX1262_IRQ_PREAMBLE_DETECTED) {
        FURI_LOG_I(TAG, "Preamble detected");
    }

    if(irq & SX1262_IRQ_HEADER_VALID) {
        FURI_LOG_I(TAG, "Header valid");
    }

    if(irq & SX1262_IRQ_CRC_ERROR) {
        FURI_LOG_W(TAG, "CRC error");
    }

    if(valid_packet) {
        FURI_LOG_I(
            TAG,
            "RX %u bytes, RSSI:%d SNR:%d",
            (unsigned int)rx_status.payload_length,
            (int)packet_status.rssi,
            (int)packet_status.snr);

        LoRaPacket packet = {
            .timestamp = furi_hal_rtc_get_timestamp(),
            .rssi = packet_status.rssi,
            .signal_rssi = packet_status.signal_rssi,
            .snr = packet_status.snr,
            .payload_size = rx_status.payload_length,
        };

        memcpy(packet.payload, payload, packet.payload_size);

        if(!packet_logger_save(&packet)) {
            FURI_LOG_E(TAG, "Failed to save packet");
        }
    }

    return true;
}

static bool flip_lora_process_tx_irq(FlipLoRaState* state, uint16_t irq) {
    if(!sx1262_clear_irq_status(irq)) {
        return false;
    }

    bool tx_done = (irq & SX1262_IRQ_TX_DONE) != 0;
    bool timeout = (irq & SX1262_IRQ_TIMEOUT) != 0;

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->stats.last_irq = irq;

    if(tx_done) {
        state->stats.tx_packets++;
    } else if(timeout) {
        state->stats.tx_timeouts++;
    }

    furi_mutex_release(state->mutex);

    if(tx_done) {
        FURI_LOG_I(TAG, "Transmission successful");
    } else if(timeout) {
        FURI_LOG_W(TAG, "Transmission timed out");
    }

    // Return to continuous reception.
    if(tx_done || timeout) {
        return flip_lora_radio_start_rx(state);
    }

    return true;
}

bool flip_lora_radio_poll(FlipLoRaState* state, bool* redraw) {
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    FlipLoRaRadioState radio_state = state->radio_state;
    bool error = state->error;

    furi_mutex_release(state->mutex);

    if(error || radio_state == FlipLoRaRadioIdle) {
        return true;
    }

    // Poll radio interrupts.
    uint16_t irq = 0;

    if(!sx1262_get_irq_status(&irq)) {
        return false;
    }

    if(irq != SX1262_IRQ_NONE) {
        bool success = false;

        switch(radio_state) {
        case FlipLoRaRadioRx:
            success = flip_lora_process_rx_irq(state, irq);
            break;

        case FlipLoRaRadioTx:
            success = flip_lora_process_tx_irq(state, irq);
            break;

        case FlipLoRaRadioIdle:
            success = sx1262_clear_irq_status(irq);
            break;
        }

        if(!success) {
            return false;
        }

        *redraw = true;
    }

    // Refresh mode after IRQ processing.
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    radio_state = state->radio_state;

    furi_mutex_release(state->mutex);

    // Sample RSSI only during reception.
    if(radio_state == FlipLoRaRadioRx) {
        uint32_t now = furi_get_tick();

        if((uint32_t)(now - last_rssi_tick) >= furi_ms_to_ticks(RSSI_SAMPLE_INTERVAL_MS)) {
            float rssi = 0;
            bool success = sx1262_get_rssi_inst(&rssi);

            furi_mutex_acquire(state->mutex, FuriWaitForever);

            if(success) {
                flip_lora_push_rssi(state, rssi);
            } else {
                state->rssi.valid = false;
            }

            furi_mutex_release(state->mutex);

            last_rssi_tick = now;
            *redraw = true;
        }
    }

    return true;
}

bool flip_lora_radio_start_rx(FlipLoRaState* state) {
    uint8_t status = 0;

    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        goto error;
    }

    if(!sx1262_set_lora_packet_params(
           MESHTASTIC_PREAMBLE, SX1262_LORA_HEADER_EXPLICIT, MAX_PAYLOAD_SIZE, true, false)) {
        goto error;
    }

    if(!sx1262_set_dio_irq_params(
           SX1262_IRQ_ALL, SX1262_IRQ_NONE, SX1262_IRQ_NONE, SX1262_IRQ_NONE)) {
        goto error;
    }

    if(!sx1262_clear_irq_status(SX1262_IRQ_ALL)) {
        goto error;
    }

    if(!sx1262_set_rx(SX1262_RX_CONTINUOUS)) {
        goto error;
    }

    if(!sx1262_get_status(&status)) {
        goto error;
    }

    if(((status >> 4) & 0x07) != 0x05) {
        FURI_LOG_E(TAG, "Radio is not in RX mode");
        goto error;
    }

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->radio_state = FlipLoRaRadioRx;
    state->error = false;
    state->rssi.valid = false;

    furi_mutex_release(state->mutex);

    last_rssi_tick = furi_get_tick();

    FURI_LOG_I(TAG, "RX started");

    return true;

error:
    flip_lora_radio_handle_error(state);
    return false;
}

bool flip_lora_radio_transmit(FlipLoRaState* state, const uint8_t* payload, size_t size) {
    if(!payload || size == 0 || size > MAX_PAYLOAD_SIZE) {
        return false;
    }

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    bool can_transmit = !state->error && (state->radio_state == FlipLoRaRadioRx ||
                                          state->radio_state == FlipLoRaRadioIdle);

    furi_mutex_release(state->mutex);

    if(!can_transmit) {
        return false;
    }

    // Calculate packet airtime.
    uint32_t airtime_ms = lora_airtime_ms(
        (uint8_t)size,
        FLIP_LORA_SF,
        FLIP_LORA_BANDWIDTH_HZ,
        FLIP_LORA_CR,
        MESHTASTIC_PREAMBLE,
        FLIP_LORA_CRC_ENABLED,
        FLIP_LORA_IMPLICIT,
        FLIP_LORA_LDRO);

    if(airtime_ms == 0) {
        return false;
    }

    uint32_t timeout_ms = airtime_ms + FLIP_LORA_TX_MARGIN_MS;

    // Check regulatory restrictions.
    if(!regulatory_can_transmit(
           MESHTASTIC_FREQUENCY_HZ, FLIP_LORA_BANDWIDTH_HZ, FLIP_LORA_TX_POWER_DBM)) {
        FURI_LOG_W(TAG, "Regulatory check failed");
        return false;
    }

    // Enter standby.
    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        goto error;
    }

    // Configure outgoing packet.
    if(!sx1262_set_lora_packet_params(
           MESHTASTIC_PREAMBLE,
           SX1262_LORA_HEADER_EXPLICIT,
           (uint8_t)size,
           FLIP_LORA_CRC_ENABLED,
           false)) {
        goto error;
    }

    // Write payload into radio memory.
    if(!sx1262_write_buffer(FLIP_LORA_TX_BUFFER_OFFSET, payload, (uint8_t)size)) {
        goto error;
    }

    // Enable TX-related interrupts.
    if(!sx1262_set_dio_irq_params(
           SX1262_IRQ_TX_DONE | SX1262_IRQ_TIMEOUT,
           SX1262_IRQ_NONE,
           SX1262_IRQ_NONE,
           SX1262_IRQ_NONE)) {
        goto error;
    }

    // Clear stale interrupts.
    if(!sx1262_clear_irq_status(SX1262_IRQ_ALL)) {
        goto error;
    }

    // Reserve transmission airtime.
    if(!regulatory_reserve_tx(MESHTASTIC_FREQUENCY_HZ, timeout_ms)) {
        goto error;
    }

    // Start transmission.
    if(!sx1262_set_tx(timeout_ms * SX1262_TIMEOUT_TICKS_PER_MS)) {
        goto error;
    }

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    state->radio_state = FlipLoRaRadioTx;
    state->rssi.valid = false;

    furi_mutex_release(state->mutex);

    FURI_LOG_I(
        TAG,
        "TX started: %u bytes, airtime: %lu ms, timeout: %lu ms",
        (unsigned int)size,
        (unsigned long)airtime_ms,
        (unsigned long)timeout_ms);

    return true;

error:
    flip_lora_radio_handle_error(state);
    return false;
}
