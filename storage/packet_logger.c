#include <furi.h>
#include <storage/storage.h>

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
