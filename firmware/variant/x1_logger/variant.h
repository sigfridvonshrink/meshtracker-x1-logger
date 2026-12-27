// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// SenseCAP MeshTracker X1, as a GPS logger. Pins from meshtastic/firmware and MeshCore (docs/hardware.md).
#pragma once
#define VARIANT_MCK (64000000ul)
#define USE_LFXO
#include "WVariant.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PINS_COUNT (48)
#define NUM_DIGITAL_PINS (48)
#define NUM_ANALOG_INPUTS (6)
#define NUM_ANALOG_OUTPUTS (0)

#define P1(n) (32 + (n))

#define PIN_LED_R 3
#define PIN_LED_G 24
#define PIN_LED_B 28
#define LED_BUILTIN PIN_LED_G
#define LED_BLUE -1 // the core must not blink any light by itself
#define LED_STATE_ON 1

#define PIN_BUTTON1 6 // high when pressed
#define PIN_BUZZER 25

#define PIN_SENSORS_EN P1(7)
#define PIN_BAT_ADC_EN P1(6)
#define PIN_RTC_EN 9
#define PIN_HAPTIC_EN P1(5)
#define PIN_BAT 2       // half the battery's voltage
#define PIN_CHARGING P1(3) // low while charging

#define PIN_GPS_EN P1(11)
#define PIN_GPS_RESET 8 // high resets
#define PIN_GPS_VRTC P1(13)
#define PIN_GPS_SLEEP 30
#define PIN_GPS_WAKE 29

#define PIN_RADIO_SCK 11
#define PIN_RADIO_MOSI P1(9)
#define PIN_RADIO_MISO P1(8)
#define PIN_RADIO_NSS 12
#define PIN_RADIO_RESET P1(10) // low resets
#define PIN_RADIO_BUSY 7

#define PIN_FLASH_EN 15
#define PIN_FLASH_CS 20
#define PIN_FLASH_WP 23
#define PIN_FLASH_HOLD P1(0)

// the core's SPI is the flash, read and written over one data line each way
#define SPI_INTERFACES_COUNT 1
#define PIN_SPI_SCK 19
#define PIN_SPI_MOSI 21
#define PIN_SPI_MISO 22

#define PIN_SERIAL1_RX 14
#define PIN_SERIAL1_TX 13

#define WIRE_INTERFACES_COUNT 1
#define PIN_WIRE_SDA P1(15)
#define PIN_WIRE_SCL P1(14)

#define ADC_RESOLUTION 14

#ifdef __cplusplus
}
#endif
