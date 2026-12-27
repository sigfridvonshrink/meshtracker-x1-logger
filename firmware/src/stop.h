// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Where the program stood when the watchdog restarted the X1. The watchdog's interrupt comes two
// ticks of its clock before the reset, 61 us: time to note the step the loop last passed, the task that ran, where, and the places
// in the program that lie on the loop's stack, the way it came. In RAM the start does not clear; the next start puts it in a file.
#pragma once
#include <stdint.h>

namespace stop {
struct Record {
    uint32_t magic, second, pc, lr;
    uint16_t step;
    char task[10];
    uint32_t way[28]; // 0: no more
};
extern volatile uint16_t step; // the loop's, STEP(n)
void begin(bool byWatchdog);   // first thing of a start, in the loop's task; then the interrupt is on
extern bool quiet;              // this start follows a stop: Bluetooth stays off, so that it comes up and can tell (push.cpp)
bool taken(Record &r);         // the restart before this start's, once
} // namespace stop
#define STEP(n) (stop::step = (n))
