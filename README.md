# FlipLoRa

An experimental LoRa communication application for Flipper Zero, built around the Semtech SX1262 radio transceiver.

FlipLoRa brings long-range, low-power wireless communication to Flipper Zero through a custom radio driver written from scratch in C, without relying on third-party LoRa libraries.

## Current Features

- Native SX1262 driver using the Flipper Zero HAL.
- SPI communication with BUSY synchronization.
- Radio initialization, calibration, and configuration.
- GPIO-controlled RX/TX RF switch.
- Continuous LoRa packet reception.
- Preamble detection, header decoding, and CRC validation.
- RSSI, SNR, and signal strength measurements.
- Live RSSI graph.
- RF self-test using the internal CC1101 transceiver.
- Persistent packet logging in JSON format.
- Native Flipper Zero graphical user interface.
- Verified interoperability with RadioLib.

## Hardware

- Flipper Zero
- Waveshare Core1262-868M (Semtech SX1262)
- 868 MHz antenna with IPEX connector
- GPIO connection wires

An ESP32-S3 Zero with an additional SX1262 module and RadioLib is used as a reference device for communication and interoperability testing.

## Wiring

The SX1262 communicates with Flipper Zero through the external SPI interface and dedicated GPIO control pins.

| SX1262 | Flipper Zero | Function |
|---|---|---|
| VCC | 3.3V | Power supply |
| GND | GND | Common ground |
| MOSI | PA7 | SPI data output |
| MISO | PA6 | SPI data input |
| SCK | PB3 | SPI clock |
| NSS | PA4 | SPI chip select |
| RESET | PC3 | Hardware reset |
| BUSY | PB2 | Radio busy indicator |
| DIO1 | PC1 | Interrupt signal |
| RXEN | PC0 | RF reception enable |
| TXEN | PB7 | RF transmission enable |
| DIO2 | Not connected | Automatic RF switch control disabled |

The module is powered using 3.3 V. An appropriate antenna must be connected before transmission.

### RF Switch Control

The external RF switch is managed directly by the driver through RXEN and TXEN GPIO pins.

| Radio Mode | RXEN | TXEN |
|---|---|---|
| Standby | LOW | LOW |
| Receive | HIGH | LOW |
| Transmit | LOW | HIGH |

Both RF paths are disabled before switching between operating modes.

Automatic DIO2 RF switch control is disabled in favour of explicit GPIO control.

## Radio Configuration

The current receiver configuration targets the Meshtastic EU868 LongFast preset.

| Parameter | Value |
|---|---|
| Frequency | 869.525 MHz |
| Bandwidth | 250 kHz |
| Spreading factor | SF11 |
| Coding rate | 4/5 |
| Sync word | 0x24B4 |
| Preamble length | 16 symbols |
| Header mode | Explicit |
| CRC | Enabled |
| IQ inversion | Disabled |
| LDRO | Disabled |
| TCXO voltage | 1.8 V |
| Reception mode | Continuous |

Full Meshtastic protocol support, including packet decoding and decryption, is planned.

## Packet Reception

Successful end-to-end communication has been verified using an ESP32-S3 running RadioLib as a reference transmitter.

Received packets are stored persistently in `packets.log` using JSON serialization.

Example received packet:

```json
{
  "ts": 1797199149,
  "len": 13,
  "rssi": -55.0,
  "snr": 6.50,
  "signal_rssi": -55.0,
  "payload": "48656C6C6F20466C6970706572"
}
```

The hexadecimal payload decodes to:

```text
Hello Flipper
```

This verifies successful packet reception, payload extraction, signal measurements, and persistent storage.

## Technology Stack

- C
- Flipper Zero SDK (Furi)
- SPI and GPIO
- uFBT
- Semtech SX1262
- RadioLib (reference testing)

## Development Progress

### Radio Driver

- [x] Initial project setup
- [x] GPIO initialization and deinitialization
- [x] SPI command interface
- [x] Hardware reset and BUSY synchronization
- [x] Register read/write operations
- [x] Radio buffer operations
- [x] TCXO configuration
- [x] Radio calibration
- [x] Frequency configuration
- [x] LoRa modulation and packet configuration
- [x] GPIO-controlled RF switch
- [x] IRQ configuration and handling
- [x] Continuous packet reception
- [x] Packet status extraction
- [ ] Power amplifier configuration
- [ ] Packet transmission
- [ ] Bidirectional communication
- [ ] AGC recovery and additional silicon errata handling

### Application

- [x] Native Flipper Zero user interface
- [x] Live RSSI monitoring
- [x] RSSI history graph
- [x] RF self-test
- [x] Packet reception statistics
- [x] Persistent packet storage
- [x] RadioLib interoperability testing
- [ ] Configurable radio parameters through UI
- [ ] Packet transmission interface
- [ ] Packet history browser
- [ ] Meshtastic packet parsing
- [ ] Meshtastic protocol compatibility
- [ ] Long-range and packet-loss testing

## Building

Install the Flipper Zero micro build tool:

```sh
pip install ufbt
```

Clone the repository:

```sh
git clone https://github.com/brudnevskij/flip-lora.git
cd flip-lora
```

Build the application:

```sh
ufbt
```

Connect Flipper Zero via USB and launch:

```sh
ufbt launch
```

Monitor application logs:

```sh
ufbt cli
```

## Motivation

This project is a practical exploration of embedded systems, radio communication, hardware interfacing, and wireless networking.

Rather than relying on an existing LoRa library, FlipLoRa implements the radio driver from scratch to explore the underlying hardware and communication principles, including:

- Radio transceiver architecture.
- SPI communication and hardware synchronization.
- RF front-end control.
- Chirp Spread Spectrum modulation.
- Packet synchronization and demodulation.
- Embedded driver design.
- Wireless networking protocols.

## Project Status

Active development.

The receiver implementation is functional and has demonstrated successful communication with an independent RadioLib-based transmitter. The next major milestone is implementing packet transmission and establishing bidirectional LoRa communication.

## References

- [Semtech SX1262](https://www.semtech.com/products/wireless-rf/lora-connect/sx1262)
- [Waveshare Core1262-868M](https://www.waveshare.com/wiki/Core1262-868M)
- [Flipper Zero Developer Documentation](https://developer.flipper.net/)
- [RadioLib](https://github.com/jgromes/RadioLib)
- [Meshtastic](https://meshtastic.org/)

## Disclaimer

This is an independent experimental project and is not affiliated with Flipper Devices, Semtech, Waveshare, or Meshtastic.

Users are responsible for complying with local radio frequency regulations, transmission power limits, and duty cycle restrictions.
