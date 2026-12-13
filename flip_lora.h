#pragma once

#include <furi.h>

#define MAX_PAYLOAD_SIZE  255
#define RSSI_HISTORY_SIZE 100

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
    uint32_t preambles;
    uint32_t packets;
    uint32_t crc_errors;
    uint32_t header_errors;

    uint32_t tx_packets;
    uint32_t tx_timeouts;

    uint16_t last_irq;
} FlipLoRaStats;

typedef struct {
    float rssi;
    float snr;
    float signal_rssi;

    uint8_t payload_length;
    uint8_t payload[MAX_PAYLOAD_SIZE];
} FlipLoRaReceivedPacket;

typedef struct {
    float instant;
    bool valid;

    float history[RSSI_HISTORY_SIZE];

    size_t head;
    size_t count;
} FlipLoRaRssi;

typedef struct {
    FuriMutex* mutex;

    bool running;
    bool error;
    bool tx_requested;

    FlipLoRaScreen screen;
    FlipLoRaRadioState radio_state;

    FlipLoRaStats stats;
    FlipLoRaReceivedPacket received;
    FlipLoRaRssi rssi;
} FlipLoRaState;
