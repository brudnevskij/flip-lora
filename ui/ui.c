#include "ui.h"
#include "../flip_lora.h"

#include <stdio.h>

#define RSSI_MIN_DBM (-140)
#define RSSI_MAX_DBM (-40)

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

static void flip_lora_draw_main(Canvas* canvas, const FlipLoRaState* state) {
    char buffer[64];

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "FlipLoRa");

    canvas_set_font(canvas, FontSecondary);

    const char* status = "INIT";

    if(state->error) {
        status = "ERROR";
    } else {
        switch(state->radio_state) {
        case FlipLoRaRadioIdle:
            status = "IDLE";
            break;

        case FlipLoRaRadioRx:
            status = "RX";
            break;

        case FlipLoRaRadioTx:
            status = "TX";
            break;
        }
    }

    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, status);

    canvas_draw_line(canvas, 0, 13, 127, 13);

    // Radio configuration.
    canvas_draw_str(canvas, 2, 23, "869.525 MHz | LF");

    // Packet counters.
    snprintf(
        buffer,
        sizeof(buffer),
        "RX:%lu TX:%lu",
        (unsigned long)state->stats.packets,
        (unsigned long)state->stats.tx_packets);

    canvas_draw_str(canvas, 2, 33, buffer);

    // Radio status and signal measurements.
    if(state->error) {
        snprintf(buffer, sizeof(buffer), "Radio error");
    } else if(state->radio_state == FlipLoRaRadioTx) {
        snprintf(buffer, sizeof(buffer), "Transmitting...");
    } else if(state->radio_state == FlipLoRaRadioIdle) {
        snprintf(buffer, sizeof(buffer), "Radio idle");
    } else if(state->stats.packets > 0) {
        snprintf(
            buffer,
            sizeof(buffer),
            "RSSI:%d SNR:%.1f",
            (int)state->received.rssi,
            (double)state->received.snr);
    } else if(state->rssi.valid) {
        snprintf(buffer, sizeof(buffer), "Live RSSI: %d dBm", (int)state->rssi.instant);
    } else {
        snprintf(buffer, sizeof(buffer), "Measuring...");
    }

    canvas_draw_str(canvas, 2, 43, buffer);

    // Error counters and last interrupt.
    snprintf(
        buffer,
        sizeof(buffer),
        "CRC:%lu IRQ:%04X",
        (unsigned long)state->stats.crc_errors,
        (unsigned int)state->stats.last_irq);

    canvas_draw_str(canvas, 2, 53, buffer);

    // Footer.
    canvas_draw_line(canvas, 0, 55, 127, 55);

    if(state->error) {
        canvas_draw_str(canvas, 2, 63, "BACK: Exit");
    } else if(state->radio_state == FlipLoRaRadioTx) {
        canvas_draw_str(canvas, 2, 63, "Sending...");
    } else {
        canvas_draw_str(canvas, 2, 63, "OK: Send");
    }

    canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "RSSI >");
}

static void flip_lora_draw_rssi(Canvas* canvas, const FlipLoRaState* state) {
    char buffer[64];

    canvas_set_font(canvas, FontSecondary);

    if(state->error) {
        snprintf(buffer, sizeof(buffer), "Radio error");
    } else if(state->rssi.valid) {
        snprintf(buffer, sizeof(buffer), "RSSI: %d dBm", (int)state->rssi.instant);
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
    if(state->rssi.count > 0) {
        size_t oldest =
            (state->rssi.head + RSSI_HISTORY_SIZE - state->rssi.count) % RSSI_HISTORY_SIZE;

        uint8_t start_x = graph_right + 1 - state->rssi.count;

        uint8_t previous_x = start_x;

        uint8_t previous_y = flip_lora_rssi_to_y(state->rssi.history[oldest]);

        canvas_draw_dot(canvas, previous_x, previous_y);

        for(size_t i = 1; i < state->rssi.count; i++) {
            size_t index = (oldest + i) % RSSI_HISTORY_SIZE;

            uint8_t x = start_x + i;

            uint8_t y = flip_lora_rssi_to_y(state->rssi.history[index]);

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

void flip_lora_draw_callback(Canvas* canvas, void* context) {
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

void flip_lora_input_callback(InputEvent* event, void* context) {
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
        if(state->screen == FlipLoRaScreenMain && !state->error &&
           state->radio_state != FlipLoRaRadioTx) {
            state->tx_requested = true;
        }
        break;

    default:
        break;
    }

    furi_mutex_release(state->mutex);
}
