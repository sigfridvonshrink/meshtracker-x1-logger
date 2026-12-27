// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The core's USB "power ready" step, made safe. The TinyUSB port waits without end for the USBD's READY
// flag and clears it; Bluefruit.begin() calls it, and so does the SoftDevice's event task, for the same event. When the
// second comes to it after the first has cleared the flag, it stands there until the watchdog. Every call comes through here instead (the linker's
// --wrap, platformio.ini): the real one is let in only when it will not wait, with no other task between the look and the
// call, and after 100 ms without the flag what it was to bring about is seen to here.
#include "usbready.h"
#include <Arduino.h>
#include <nrf_sdm.h>
#include <nrf_soc.h>

extern "C" void __real_tusb_hal_nrf_power_event(uint32_t event);

volatile uint16_t usbReadyGivenUp = 0;

static bool softDevice()
{
    uint8_t on = 0;
    sd_softdevice_is_enabled(&on);
    return on;
}

static bool clockRuns()
{
    if (softDevice()) {
        uint32_t on = 0;
        sd_clock_hfclk_is_running(&on);
        return on;
    }
    return (NRF_CLOCK->HFCLKSTAT & (CLOCK_HFCLKSTAT_STATE_Msk | CLOCK_HFCLKSTAT_SRC_Msk)) == (CLOCK_HFCLKSTAT_STATE_Msk | CLOCK_HFCLKSTAT_SRC_Msk);
}

extern "C" void __wrap_tusb_hal_nrf_power_event(uint32_t event)
{
    constexpr uint32_t READY = 2; // NRFX_POWER_USB_EVT_READY
    if (event != READY) return __real_tusb_hal_nrf_power_event(event);
    const bool task = !__get_IPSR() && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING;
    for (int ms = 0; ms < 100; ms++) {
        if (task) vTaskSuspendAll();
        const bool at_once = (NRF_USBD->USBPULLUP && clockRuns()) || (NRF_USBD->EVENTCAUSE & USBD_EVENTCAUSE_READY_Msk);
        if (at_once) __real_tusb_hal_nrf_power_event(event);
        if (task) xTaskResumeAll();
        if (at_once) return;
        if (task) delay(1);
        else delayMicroseconds(1000);
    }
    usbReadyGivenUp = usbReadyGivenUp + 1;
    if (!NRF_USBD->ENABLE) return; // unplugged meanwhile
    if (softDevice() && !clockRuns()) sd_clock_hfclk_request();
    NRF_USBD->USBPULLUP = 1;
}
