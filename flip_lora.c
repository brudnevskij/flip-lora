#include "storage/packet_logger.h"
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_subghz.h>
#include <furi_hal_region.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>

#include <lib/subghz/devices/cc1101_configs.h>

#include <stdio.h>
#include <string.h>

#include "drivers/sx1262/sx1262.h"

#define TAG "FlipLoRa"

#define TCXO_VOLTAGE       0x02
#define TCXO_STARTUP_DELAY 640
#define CALIBRATE_ALL      0x7F

#define MESHTASTIC_FREQUENCY_HZ 869525000UL
#define MESHTASTIC_SYNC_WORD    0x24B4
#define MESHTASTIC_PREAMBLE     16

#define MAX_PAYLOAD_SIZE    255
#define RX_POLL_INTERVAL_MS 10

#define RSSI_SAMPLE_INTERVAL_MS 100
#define RSSI_HISTORY_SIZE       100

#define RSSI_MIN_DBM (-140)
#define RSSI_MAX_DBM (-40)

#define RF_TEST_DURATION_MS  100
#define RF_TEST_COOLDOWN_MS  5000
#define RF_TEST_FREQUENCY_HZ 868350000UL

#define FLIP_LORA_TX_POWER_DBM 0

// ========================================
// APPLICATION STATE
// ========================================

typedef enum {
    FlipLoRaScreenMain,
    FlipLoRaScreenRssi,
} FlipLoRaScreen;

typedef enum {
    FlipLoRaRadioIdle,
    FlipLoRaRadioRx,
    FlipLoRaRadioTx,
} FlipLoRaRadioState;

typedef struct {
    FuriMutex* mutex;

    bool running;
    bool rx_active;
    bool error;

    FlipLoRaScreen screen;

    uint32_t preambles;
    uint32_t packets;
    uint32_t crc_errors;
    uint32_t header_errors;

    float rssi;
    float snr;
    float signal_rssi;

    uint8_t payload_length;
    uint16_t last_irq;

    uint8_t payload[MAX_PAYLOAD_SIZE];

    FlipLoRaRadioState radio_state;

    // Live RSSI.
    float instant_rssi;
    bool instant_rssi_valid;

    float rssi_history[RSSI_HISTORY_SIZE];

    size_t rssi_head;
    size_t rssi_count;

} FlipLoRaState;

// ========================================
// RSSI HISTORY
// ========================================

static void flip_lora_push_rssi(FlipLoRaState* state, float rssi) {
    state->instant_rssi = rssi;
    state->instant_rssi_valid = true;

    state->rssi_history[state->rssi_head] = rssi;

    state->rssi_head = (state->rssi_head + 1) % RSSI_HISTORY_SIZE;

    if(state->rssi_count < RSSI_HISTORY_SIZE) {
        state->rssi_count++;
    }
}

static uint8_t flip_lora_rssi_to_y(float rssi) {
    const int graph_top = 16;
    const int graph_bottom = 52;

    if(rssi < RSSI_MIN_DBM) {
        rssi = RSSI_MIN_DBM;
    }

    if(rssi > RSSI_MAX_DBM) {
        rssi = RSSI_MAX_DBM;
    }

    float normalized = (rssi - RSSI_MIN_DBM) / (RSSI_MAX_DBM - RSSI_MIN_DBM);

    return (uint8_t)(graph_bottom - normalized * (graph_bottom - graph_top));
}

// ========================================
// MAIN SCREEN
// ========================================

static void flip_lora_draw_main(Canvas* canvas, const FlipLoRaState* state) {
    char buffer[64];

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "FlipLoRa");

    canvas_set_font(canvas, FontSecondary);

    const char* status = "INIT";

    if(state->error) {
        status = "ERROR";
    } else if(state->rx_active) {
        status = "RX ON";
    }

    canvas_draw_str(canvas, 91, 10, status);

    canvas_draw_line(canvas, 0, 13, 127, 13);

    canvas_draw_str(canvas, 2, 23, "869.525 MHz | LF");

    snprintf(
        buffer,
        sizeof(buffer),
        "Pre:%lu Pkt:%lu",
        (unsigned long)state->preambles,
        (unsigned long)state->packets);

    canvas_draw_str(canvas, 2, 33, buffer);

    if(state->error) {
        snprintf(buffer, sizeof(buffer), "Radio operation failed");
    } else if(state->packets > 0) {
        snprintf(buffer, sizeof(buffer), "RSSI:%d SNR:%d", (int)state->rssi, (int)state->snr);
    } else if(state->instant_rssi_valid) {
        snprintf(buffer, sizeof(buffer), "Live RSSI: %d dBm", (int)state->instant_rssi);
    } else {
        snprintf(buffer, sizeof(buffer), "Waiting for packets...");
    }

    canvas_draw_str(canvas, 2, 43, buffer);

    snprintf(
        buffer,
        sizeof(buffer),
        "CRC:%lu IRQ:%04X",
        (unsigned long)state->crc_errors,
        (unsigned int)state->last_irq);

    canvas_draw_str(canvas, 2, 53, buffer);

    canvas_draw_line(canvas, 0, 55, 127, 55);

    canvas_draw_str(canvas, 2, 63, "BACK: Exit");

    canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "RSSI >");
}

// ========================================
// RSSI GRAPH SCREEN
// ========================================

static void flip_lora_draw_rssi(Canvas* canvas, const FlipLoRaState* state) {
    char buffer[64];

    canvas_set_font(canvas, FontSecondary);

    if(state->error) {
        snprintf(buffer, sizeof(buffer), "Radio error");
    } else if(state->instant_rssi_valid) {
        snprintf(buffer, sizeof(buffer), "RSSI: %d dBm", (int)state->instant_rssi);
    }

    canvas_draw_str(canvas, 2, 10, buffer);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    const uint8_t graph_left = 26;
    const uint8_t graph_right = 125;
    const uint8_t graph_top = 16;
    const uint8_t graph_bottom = 52;

    canvas_draw_str(canvas, 1, 21, "-40");
    canvas_draw_str(canvas, 1, 37, "-90");
    canvas_draw_str(canvas, 1, 53, "-140");

    // Axes.
    canvas_draw_line(canvas, graph_left - 1, graph_top, graph_left - 1, graph_bottom);

    canvas_draw_line(canvas, graph_left - 1, graph_bottom, graph_right, graph_bottom);

    // Reference line.
    for(uint8_t x = graph_left; x <= graph_right; x += 4) {
        canvas_draw_dot(canvas, x, 34);
    }

    // Draw circular history.
    if(state->rssi_count > 0) {
        size_t oldest =
            (state->rssi_head + RSSI_HISTORY_SIZE - state->rssi_count) % RSSI_HISTORY_SIZE;

        uint8_t start_x = graph_right + 1 - state->rssi_count;

        uint8_t previous_x = start_x;

        uint8_t previous_y = flip_lora_rssi_to_y(state->rssi_history[oldest]);

        canvas_draw_dot(canvas, previous_x, previous_y);

        for(size_t i = 1; i < state->rssi_count; i++) {
            size_t index = (oldest + i) % RSSI_HISTORY_SIZE;

            uint8_t x = start_x + i;

            uint8_t y = flip_lora_rssi_to_y(state->rssi_history[index]);

            canvas_draw_line(canvas, previous_x, previous_y, x, y);

            previous_x = x;
            previous_y = y;
        }
    }

    // Footer.
    canvas_draw_line(canvas, 0, 55, 127, 55);

    canvas_draw_str(canvas, 2, 63, "< Main");

    canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buffer);
}

// ========================================
// GUI CALLBACK
// ========================================

static void flip_lora_draw_callback(Canvas* canvas, void* context) {
    FlipLoRaState* state = context;

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    canvas_clear(canvas);

    switch(state->screen) {
    case FlipLoRaScreenMain:
        flip_lora_draw_main(canvas, state);
        break;

    case FlipLoRaScreenRssi:
        flip_lora_draw_rssi(canvas, state);
        break;
    }

    furi_mutex_release(state->mutex);
}

// ========================================
// INPUT CALLBACK
// ========================================

static void flip_lora_input_callback(InputEvent* event, void* context) {
    if(event->type != InputTypePress) {
        return;
    }

    FlipLoRaState* state = context;

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    switch(event->key) {
    case InputKeyBack:
        state->running = false;
        break;

    case InputKeyRight:
        state->screen = FlipLoRaScreenRssi;
        break;

    case InputKeyLeft:
        state->screen = FlipLoRaScreenMain;
        break;

    case InputKeyOk:
        break;

    default:
        break;
    }

    furi_mutex_release(state->mutex);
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

    state->last_irq = irq;

    if(irq & SX1262_IRQ_PREAMBLE_DETECTED) {
        state->preambles++;
    }

    if(irq & SX1262_IRQ_CRC_ERROR) {
        state->crc_errors++;
    }

    if(irq & SX1262_IRQ_HEADER_ERROR) {
        state->header_errors++;
    }

    if(valid_packet) {
        state->packets++;

        state->rssi = packet_status.rssi;
        state->snr = packet_status.snr;
        state->signal_rssi = packet_status.signal_rssi;

        state->payload_length = rx_status.payload_length;

        memcpy(state->payload, payload, rx_status.payload_length);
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

int32_t flip_lora_app(void* p) {
    UNUSED(p);

    FURI_LOG_I(TAG, "FLIPLORA STARTED");

    FlipLoRaState state = {
        .running = true,
        .screen = FlipLoRaScreenMain,
    };

    state.mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    ViewPort* view_port = view_port_alloc();

    view_port_draw_callback_set(view_port, flip_lora_draw_callback, &state);

    view_port_input_callback_set(view_port, flip_lora_input_callback, &state);

    Gui* gui = furi_record_open(RECORD_GUI);

    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    // Initialize external SX1262.
    sx1262_init();

    bool radio_ready = flip_lora_radio_init();

    furi_mutex_acquire(state.mutex, FuriWaitForever);

    state.rx_active = radio_ready;
    state.error = !radio_ready;

    furi_mutex_release(state.mutex);

    view_port_update(view_port);

    uint32_t last_rssi_tick = furi_get_tick();

    const uint32_t rssi_interval_ticks = furi_ms_to_ticks(RSSI_SAMPLE_INTERVAL_MS);

    FlipLoRaScreen previous_screen = FlipLoRaScreenMain;

    // ========================================
    // EVENT LOOP
    // ========================================

    while(true) {
        furi_mutex_acquire(state.mutex, FuriWaitForever);

        bool running = state.running;
        bool rx_active = state.rx_active;

        FlipLoRaScreen screen = state.screen;

        furi_mutex_release(state.mutex);

        if(!running) {
            break;
        }

        bool redraw = false;

        if(screen != previous_screen) {
            previous_screen = screen;
            redraw = true;
        }

        if(rx_active) {
            uint16_t irq = 0;

            bool success = sx1262_get_irq_status(&irq);

            // Process received packets first.
            if(success && irq != SX1262_IRQ_NONE) {
                success = flip_lora_process_irq(&state, irq);

                redraw = true;
            }

            // Sample live RSSI.
            uint32_t now = furi_get_tick();

            if(success && (uint32_t)(now - last_rssi_tick) >= rssi_interval_ticks) {
                float rssi = 0;

                if(sx1262_get_rssi_inst(&rssi)) {
                    furi_mutex_acquire(state.mutex, FuriWaitForever);

                    flip_lora_push_rssi(&state, rssi);

                    furi_mutex_release(state.mutex);

                    redraw = true;
                } else {
                    furi_mutex_acquire(state.mutex, FuriWaitForever);

                    state.instant_rssi_valid = false;

                    furi_mutex_release(state.mutex);

                    redraw = true;
                }

                last_rssi_tick = now;
            }

            if(!success) {
                FURI_LOG_E(TAG, "Radio operation failed");

                sx1262_set_standby(SX1262_STDBY_RC);

                furi_mutex_acquire(state.mutex, FuriWaitForever);

                state.rx_active = false;
                state.error = true;

                furi_mutex_release(state.mutex);

                redraw = true;
            }
        }

        if(redraw) {
            view_port_update(view_port);
        }

        furi_delay_ms(RX_POLL_INTERVAL_MS);
    }

    // ========================================
    // CLEANUP
    // ========================================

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
