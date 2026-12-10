#include <furi.h>
#include <storage/storage.h>
#include <storage/packet_logger.h>
#include <furi_hal.h>
#include <inttypes.h>

#define DATA_PATH APP_DATA_PATH("packets.log")
#define TAG       "PacketLogger"

bool packet_logger_append(const char* message, size_t size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    bool success = false;

    if(storage_file_open(file, DATA_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        size_t bytes_written = storage_file_write(file, message, size);

        success = bytes_written == size;

        if(!success) {
            FURI_LOG_E(TAG, "Incomplete write: %zu/%zu", bytes_written, size);
        }
    } else {
        FURI_LOG_E(TAG, "Open failed: %s", storage_file_get_error_desc(file));
    }

    if(!storage_file_close(file)) {
        success = false;
    }

    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    return success;
}

bool packet_logger_save(const LoRaPacket* packet) {
    if(!packet) {
        return false;
    }

    FuriString* output = furi_string_alloc();

    furi_string_printf(
        output,
        "{\"ts\":%" PRIu32 ","
        "\"len\":%u,"
        "\"rssi\":%.1f,"
        "\"snr\":%.2f,"
        "\"signal_rssi\":%.1f,"
        "\"payload\":\"",
        packet->timestamp,
        (unsigned)packet->payload_size,
        (double)packet->rssi,
        (double)packet->snr,
        (double)packet->signal_rssi);

    for(size_t i = 0; i < packet->payload_size; i++) {
        furi_string_cat_printf(output, "%02X", (unsigned)packet->payload[i]);
    }

    furi_string_cat_str(output, "\"}\n");

    bool success = packet_logger_append(furi_string_get_cstr(output), furi_string_size(output));

    furi_string_free(output);

    return success;
}
