// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "stop.h"
#include <Arduino.h>
#include <string.h>

namespace stop {
volatile uint16_t step = 0;
bool quiet = false;
namespace {
constexpr uint32_t MAGIC = 0x58315354, CODE_FROM = 0x27000, CODE_TO = 0x84000;
Record rec __attribute__((section(".noinit")));
Record before;
bool fresh = false;
TaskHandle_t loopTask = nullptr;
bool code(uint32_t v) { return (v & 1) && v >= CODE_FROM && v < CODE_TO; }
} // namespace

void begin(bool byWatchdog)
{
    quiet = byWatchdog;
    if (byWatchdog && rec.magic == MAGIC) before = rec, fresh = true;
    memset(&rec, 0, sizeof rec);
    loopTask = xTaskGetCurrentTaskHandle();
    NRF_WDT->EVENTS_TIMEOUT = 0;
    NRF_WDT->INTENSET = WDT_INTENSET_TIMEOUT_Msk;
    NVIC_SetPriority(WDT_IRQn, 2); // one the SoftDevice leaves to the program
    NVIC_EnableIRQ(WDT_IRQn);
}

bool taken(Record &r)
{
    if (!fresh) return false;
    r = before, fresh = false;
    return true;
}

extern "C" __attribute__((used)) void stopSeen(const uint32_t *frame)
{
    // 61 us, some 3900 cycles: what matters first and valid at once, the way after it, for as long as there is time.
    const TaskHandle_t now = xTaskGetCurrentTaskHandle();
    rec.pc = frame[6], rec.lr = frame[5], rec.step = step;
    rec.magic = MAGIC;
    __DSB();
    const char *n = pcTaskGetName(now);
    for (uint8_t i = 0; i < sizeof rec.task - 1 && n[i]; i++) rec.task[i] = n[i];
    rec.second = millis() / 1000;
    // The loop's stack: from its frame when it ran, else from where the scheduler left it (a TCB's first word).
    const uint32_t *sp = now == loopTask ? frame + 8 : *(const uint32_t *const *)loopTask, *const end = sp + 300;
    for (uint32_t *w = rec.way, *const full = rec.way + 28; sp < end && w < full; sp++)
        if (code(*sp)) *w++ = *sp;
    __DSB();
}
} // namespace stop

extern "C" __attribute__((naked)) void WDT_IRQHandler(void)
{
    __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n push {r4, lr}\n bl stopSeen\n pop {r4, lr}\n 1: b 1b\n"); // the reset comes
}
