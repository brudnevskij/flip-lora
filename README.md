# FlipLoRa

An experimental LoRa communication application for Flipper Zero, built around the Semtech SX1262 radio transceiver.

The project aims to bring long-range, low-power wireless communication to Flipper Zero through a custom radio driver written from scratch in C.

## Project Goals

- Implement a custom SX1262 driver.
- Establish communication with the transceiver over SPI.
- Support LoRa packet transmission and reception.
- Explore long-range wireless communication.
- Investigate Meshtastic protocol compatibility.
- Build a native Flipper Zero user interface.

## Hardware

- Flipper Zero
- SX1262 LoRa module
- Compatible LoRa antenna
- GPIO connection wires

## Technology Stack

- C
- Flipper Zero SDK (Furi)
- SPI and GPIO
- uFBT
- Semtech SX1262

## Development Progress

- [x] Initial project setup
- [x] GPIO initialization and deinitialization
- [ ] SX1262 SPI command interface
- [ ] Radio configuration
- [ ] Packet transmission
- [ ] Packet reception
- [ ] Flipper Zero user interface
- [ ] Meshtastic compatibility

## Building

Install the Flipper Zero micro build tool:

```sh
pip install ufbt
```

Build the application:

```sh
ufbt
```

Connect Flipper Zero via USB and launch:

```sh
ufbt launch
```

## Motivation

This project is a practical exploration of embedded systems, radio communication, hardware interfacing, and wireless networking.

Rather than relying on an existing LoRa library, the project focuses on implementing the radio driver from scratch to better understand the underlying hardware and communication protocols.

## Project Status

Work in progress. The project is currently in the early stages of hardware driver development.

## Disclaimer

This is an independent experimental project and is not affiliated with Flipper Devices, Semtech, or Meshtastic. Users are responsible for complying with local radio frequency regulations.
