// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The whole fix: 22 bytes of fields and a CRC-8. Pages (pagecodec.h) open with one, and follow with changes.
#pragma once
#include "fix.h"

namespace x1 {

constexpr size_t FULL_LEN = 23;

void encodeFull(const Fix &f, uint8_t out[FULL_LEN]);
// False: not a whole fix, or its CRC is wrong. `day` is not in the record: the caller sets it.
bool decodeFull(const uint8_t p[FULL_LEN], Fix &f);

} // namespace x1
