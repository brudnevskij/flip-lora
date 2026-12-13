#pragma once

#include <stdbool.h>
#include <stdint.h>

void sx1262_init(void);
void sx1262_deinit(void);

bool sx1262_reset(void);
bool sx1262_wait_busy(uint32_t timeout_ms);
bool sx1262_get_status(uint8_t* status);
bool sx1262_get_device_errors(uint16_t* errors);

bool sx1262_set_tcxo(uint8_t voltage, uint32_t delay);
bool sx1262_clear_device_errors(void);
bool sx1262_calibrate(uint8_t mask);
bool sx1262_set_dio2_as_rf_switch_ctrl(bool enable);

typedef enum {
    SX1262_REGULATOR_LDO = 0x00,
    SX1262_REGULATOR_DCDC = 0x01,
} Sx1262RegulatorMode;

bool sx1262_set_regulator_mode(Sx1262RegulatorMode mode);

typedef enum {
    SX1262_STDBY_RC = 0x00,
    SX1262_STDBY_XOSC = 0x01,
} Sx1262StandbyMode;

bool sx1262_set_standby(Sx1262StandbyMode mode);

typedef enum {
    SX1262_IMAGE_430_440 = 0x6B6F,
    SX1262_IMAGE_470_510 = 0x7581,
    SX1262_IMAGE_779_787 = 0xC1C5,
    SX1262_IMAGE_863_870 = 0xD7DB,
    SX1262_IMAGE_902_928 = 0xE1E9,
} Sx1262ImageCalibrationBand;

bool sx1262_calibrate_image(Sx1262ImageCalibrationBand band);

typedef enum {
    PACKET_TYPE_GFSK = 0x00,
    PACKET_TYPE_LORA = 0x01,
    PACKET_TYPE_FHSS = 0x03
} Sx1262PacketType;

bool sx1262_set_packet_type(Sx1262PacketType packet_type);

bool sx1262_set_rf_frequency(uint32_t frequency_hz);

typedef enum {
    SX1262_LORA_SF5 = 0x05,
    SX1262_LORA_SF6 = 0x06,
    SX1262_LORA_SF7 = 0x07,
    SX1262_LORA_SF8 = 0x08,
    SX1262_LORA_SF9 = 0x09,
    SX1262_LORA_SF10 = 0x0A,
    SX1262_LORA_SF11 = 0x0B,
    SX1262_LORA_SF12 = 0x0C,
} Sx1262LoraSpreadingFactor;

typedef enum {
    SX1262_LORA_BW_7 = 0x00,
    SX1262_LORA_BW_10 = 0x08,
    SX1262_LORA_BW_15 = 0x01,
    SX1262_LORA_BW_20 = 0x09,
    SX1262_LORA_BW_31 = 0x02,
    SX1262_LORA_BW_41 = 0x0A,
    SX1262_LORA_BW_62 = 0x03,
    SX1262_LORA_BW_125 = 0x04,
    SX1262_LORA_BW_250 = 0x05,
    SX1262_LORA_BW_500 = 0x06,
} Sx1262LoraBandwidth;

typedef enum {
    SX1262_LORA_CR_4_5 = 0x01,
    SX1262_LORA_CR_4_6 = 0x02,
    SX1262_LORA_CR_4_7 = 0x03,
    SX1262_LORA_CR_4_8 = 0x04,
} Sx1262LoraCodingRate;

bool sx1262_set_lora_modulation_params(
    Sx1262LoraSpreadingFactor sf,
    Sx1262LoraBandwidth bw,
    Sx1262LoraCodingRate cr,
    bool ldro);

typedef enum {
    SX1262_LORA_HEADER_EXPLICIT = 0x00,
    SX1262_LORA_HEADER_IMPLICIT = 0x01,
} Sx1262LoraHeaderType;

bool sx1262_set_lora_packet_params(
    uint16_t preamble_length,
    Sx1262LoraHeaderType header_type,
    uint8_t payload_length,
    bool crc_enabled,
    bool invert_iq);

bool sx1262_set_buffer_base_address(uint8_t tx_base_address, uint8_t rx_base_address);
bool sx1262_write_register(uint16_t address, uint8_t value);
bool sx1262_read_register(uint16_t address, uint8_t* value);

#define SX1262_LORA_SYNC_WORD_PRIVATE    0x1424
#define SX1262_LORA_SYNC_WORD_PUBLIC     0x3444
#define SX1262_LORA_SYNC_WORD_MESHTASTIC 0x24B4

bool sx1262_set_lora_sync_word(uint16_t sync_word);

typedef enum {
    SX1262_IRQ_NONE = 0x0000,
    SX1262_IRQ_TX_DONE = 0x0001,
    SX1262_IRQ_RX_DONE = 0x0002,
    SX1262_IRQ_PREAMBLE_DETECTED = 0x0004,
    SX1262_IRQ_SYNC_WORD_VALID = 0x0008,
    SX1262_IRQ_HEADER_VALID = 0x0010,
    SX1262_IRQ_HEADER_ERROR = 0x0020,
    SX1262_IRQ_CRC_ERROR = 0x0040,
    SX1262_IRQ_CAD_DONE = 0x0080,
    SX1262_IRQ_CAD_DETECTED = 0x0100,
    SX1262_IRQ_TIMEOUT = 0x0200,
    SX1262_IRQ_ALL = 0x03FF,
} Sx1262Irq;

#define SX1262_RX_SINGLE            0x000000UL
#define SX1262_RX_CONTINUOUS        0xFFFFFFUL
#define SX1262_TIMEOUT_TICKS_PER_MS 64UL

bool sx1262_fix_iq_polarity(bool invert_iq);

bool sx1262_set_dio_irq_params(
    uint16_t irq_mask,
    uint16_t dio1_mask,
    uint16_t dio2_mask,
    uint16_t dio3_mask);

bool sx1262_get_irq_status(uint16_t* irq_status);
bool sx1262_clear_irq_status(uint16_t irq_mask);

bool sx1262_set_rx(uint32_t timeout);
typedef struct {
    uint8_t payload_length;
    uint8_t start_pointer;
} Sx1262RxBufferStatus;

bool sx1262_get_rx_buffer_status(Sx1262RxBufferStatus* status);
bool sx1262_read_buffer(uint8_t offset, uint8_t* data, uint8_t length);

typedef struct {
    float rssi;
    float snr;
    float signal_rssi;
} Sx1262LoraPacketStatus;

bool sx1262_get_lora_packet_status(Sx1262LoraPacketStatus* status);

bool sx1262_get_rssi_inst(float* rssi);

#define SX1262_PA_DUTY_CYCLE_14_DBM 0x02
#define SX1262_PA_HP_MAX_14_DBM     0x02
#define SX1262_PA_DEVICE_SEL        0x00
#define SX1262_PA_LUT               0x01

bool sx1262_set_pa_config(uint8_t pa_duty_cycle, uint8_t hp_max);

typedef enum {
    SX1262_RAMP_10_US = 0x00,
    SX1262_RAMP_20_US = 0x01,
    SX1262_RAMP_40_US = 0x02,
    SX1262_RAMP_80_US = 0x03,
    SX1262_RAMP_200_US = 0x04,
    SX1262_RAMP_800_US = 0x05,
    SX1262_RAMP_1700_US = 0x06,
    SX1262_RAMP_3400_US = 0x07,
} Sx1262RampTime;

bool sx1262_set_tx_params(int8_t power, Sx1262RampTime ramp_time);

bool sx1262_set_tx(uint32_t timeout);

bool sx1262_write_buffer(uint8_t offset, const uint8_t* data, uint8_t length);
