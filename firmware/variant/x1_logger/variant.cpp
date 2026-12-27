// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "variant.h"
#include "nrf.h"
#include "wiring_constants.h"
#include "wiring_digital.h"

const uint32_t g_ADigitalPinMap[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
                                     24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47};

static void out(uint32_t pin, uint32_t level)
{
    digitalWrite(pin, level);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, level);
}

// Everything off but what the logger needs to look around; main.cpp switches the rest.
void initVariant()
{
    out(PIN_LED_R, LOW);
    out(PIN_LED_G, LOW);
    out(PIN_LED_B, LOW);
    out(PIN_BUZZER, LOW);
    out(PIN_HAPTIC_EN, LOW);
    out(PIN_RTC_EN, LOW);
    out(PIN_BAT_ADC_EN, LOW);
    out(PIN_SENSORS_EN, HIGH);
    out(PIN_GPS_EN, LOW);
    out(PIN_GPS_VRTC, HIGH); // the receiver's clock and memory, kept from the switch-off before (spec/firmware.md RUL-off_what_stays_powered, CON-off_receiver_keeps)
    out(PIN_GPS_RESET, LOW);
    out(PIN_GPS_SLEEP, HIGH); // as the switch-off leaves it, and as Meshtastic keeps it
    out(PIN_GPS_WAKE, LOW);
    out(PIN_FLASH_CS, HIGH);
    out(PIN_FLASH_WP, HIGH);
    out(PIN_FLASH_HOLD, HIGH);
    out(PIN_FLASH_EN, HIGH);
    pinMode(PIN_BUTTON1, INPUT_PULLDOWN);
    pinMode(PIN_CHARGING, INPUT_PULLUP);
}
