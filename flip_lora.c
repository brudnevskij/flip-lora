#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <string.h>
#include "drivers/sx1262/sx1262.h"
#include "ui/ui.h"
#include "storage/packet_logger.h"
#include <flip_lora.h>

#define TAG "FlipLoRa"

#define TCXO_VOLTAGE       0x02
#define TCXO_STARTUP_DELAY 640
#define CALIBRATE_ALL      0x7F

#define MESHTASTIC_FREQUENCY_HZ 869525000UL
#define MESHTASTIC_SYNC_WORD    0x24B4
#define MESHTASTIC_PREAMBLE     16

#define MAX_PAYLOAD_SIZE       255
#define RADIO_POLL_INTERVAL_MS 10

#define RSSI_SAMPLE_INTERVAL_MS 100
#define RSSI_HISTORY_SIZE       100

#define RSSI_MIN_DBM (-140)
#define RSSI_MAX_DBM (-40)

#define FLIP_LORA_TX_POWER_DBM 0

// ========================================
// RSSI HISTORY
// ========================================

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

// ========================================
// SX1262 INITIALIZATION
// ========================================

static bool flip_lora_radio_init(void) {
    uint8_t status = 0;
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
    // wiring. DIO2 is not needed for this RX-only setup.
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

    if(!sx1262_set_rx(SX1262_RX_CONTINUOUS)) {
        return false;
    }

    if(!sx1262_get_status(&status)) {
        return false;
    }

    if(((status >> 4) & 0x07) != 0x05) {
        FURI_LOG_E(TAG, "Radio is not in RX mode");
        return false;
    }

    FURI_LOG_I(TAG, "MESHTASTIC RX STARTED");

    return true;
}

// ========================================
// PACKET RECEPTION
// ========================================

static bool flip_lora_process_irq(FlipLoRaState* state, uint16_t irq) {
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

// ========================================
// MAIN APPLICATION
// ========================================
static bool flip_lora_radio_poll(FlipLoRaState* state, uint32_t* last_rssi_tick, bool* redraw) {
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
        if(!flip_lora_process_irq(state, irq)) {
            return false;
        }

        *redraw = true;
    }

    // Refresh mode after IRQ processing.
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    radio_state = state->radio_state;

    furi_mutex_release(state->mutex);

    // RSSI sampling is only applicable during RX.
    if(radio_state == FlipLoRaRadioRx) {
        uint32_t now = furi_get_tick();

        if((uint32_t)(now - *last_rssi_tick) >= furi_ms_to_ticks(RSSI_SAMPLE_INTERVAL_MS)) {
            float rssi = 0;

            bool success = sx1262_get_rssi_inst(&rssi);

            furi_mutex_acquire(state->mutex, FuriWaitForever);

            if(success) {
                flip_lora_push_rssi(state, rssi);
            } else {
                state->rssi.valid = false;
            }

            furi_mutex_release(state->mutex);

            *last_rssi_tick = now;
            *redraw = true;
        }
    }

    return true;
}

static void flip_lora_radio_handle_error(FlipLoRaState* state) {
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

int32_t flip_lora_app(void* p) {
    UNUSED(p);

    FURI_LOG_I(TAG, "FLIPLORA STARTED");

    FlipLoRaState state = {
        .running = true,
        .screen = FlipLoRaScreenMain,
        .radio_state = FlipLoRaRadioIdle,
    };

    state.mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    // Initialize GUI.
    ViewPort* view_port = view_port_alloc();

    view_port_draw_callback_set(view_port, flip_lora_draw_callback, &state);

    view_port_input_callback_set(view_port, flip_lora_input_callback, &state);

    Gui* gui = furi_record_open(RECORD_GUI);

    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    // Initialize radio.
    sx1262_init();

    bool radio_ready = flip_lora_radio_init();

    furi_mutex_acquire(state.mutex, FuriWaitForever);

    state.radio_state = radio_ready ? FlipLoRaRadioRx : FlipLoRaRadioIdle;

    state.error = !radio_ready;

    furi_mutex_release(state.mutex);

    view_port_update(view_port);

    uint32_t last_rssi_tick = furi_get_tick();

    FlipLoRaScreen previous_screen = FlipLoRaScreenMain;

    // Event loop.
    while(true) {
        furi_mutex_acquire(state.mutex, FuriWaitForever);

        bool running = state.running;
        FlipLoRaScreen screen = state.screen;

        furi_mutex_release(state.mutex);

        if(!running) {
            break;
        }

        bool redraw = screen != previous_screen;
        previous_screen = screen;

        if(!flip_lora_radio_poll(&state, &last_rssi_tick, &redraw)) {
            flip_lora_radio_handle_error(&state);
            redraw = true;
        }

        if(redraw) {
            view_port_update(view_port);
        }

        furi_delay_ms(RADIO_POLL_INTERVAL_MS);
    }

    // Cleanup.
    if(!sx1262_set_standby(SX1262_STDBY_RC)) {
        FURI_LOG_W(TAG, "Standby failed");
    }

    sx1262_deinit();

    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);

    furi_record_close(RECORD_GUI);
    furi_mutex_free(state.mutex);

    FURI_LOG_I(TAG, "FLIPLORA CLOSED");

    return 0;
}
