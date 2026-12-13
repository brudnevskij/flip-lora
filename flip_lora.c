#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>

#include "flip_lora.h"
#include "ui/ui.h"
#include "radio/radio.h"

#define TAG                    "FlipLoRa"
#define RADIO_POLL_INTERVAL_MS 10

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

    // Initialize radio and start reception.
    if(flip_lora_radio_init(&state)) {
        flip_lora_radio_start_rx(&state);
    }

    view_port_update(view_port);

    FlipLoRaScreen previous_screen = FlipLoRaScreenMain;

    // Event loop.
    while(true) {
        furi_mutex_acquire(state.mutex, FuriWaitForever);

        bool running = state.running;
        bool tx_requested = state.tx_requested;
        FlipLoRaScreen screen = state.screen;

        state.tx_requested = false;

        furi_mutex_release(state.mutex);

        if(!running) {
            break;
        }

        bool redraw = screen != previous_screen;
        previous_screen = screen;

        if(!flip_lora_radio_poll(&state, &redraw)) {
            flip_lora_radio_handle_error(&state);
            redraw = true;
        }

        // Process transmission request.
        if(tx_requested) {
            const uint8_t payload[] = "Hello from Flipper!";

            if(!flip_lora_radio_transmit(&state, payload, sizeof(payload) - 1)) {
                FURI_LOG_W(TAG, "TX request failed");
            }

            redraw = true;
        }

        if(redraw) {
            view_port_update(view_port);
        }

        furi_delay_ms(RADIO_POLL_INTERVAL_MS);
    }

    // Cleanup.
    flip_lora_radio_deinit();

    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);

    furi_record_close(RECORD_GUI);
    furi_mutex_free(state.mutex);

    FURI_LOG_I(TAG, "FLIPLORA CLOSED");

    return 0;
}
