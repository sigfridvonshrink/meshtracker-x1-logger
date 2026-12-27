// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The flash as the logger sees it: 4 KB sectors, 256-byte pages, NOR rules (programming only clears bits).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace x1 {

constexpr uint32_t SECTOR = 4096;
constexpr uint32_t PAGE = 256;
constexpr uint32_t FLASH_SECTORS = 2048; // 8 MB

struct Flash {
    virtual ~Flash() {}
    virtual bool read(uint32_t addr, void *out, size_t n) = 0;
    // Must not cross a page. Returns false when what it reads back is not what was written.
    virtual bool program(uint32_t addr, const void *in, size_t n) = 0;
    virtual bool erase(uint32_t addr) = 0; // one sector
};

} // namespace x1
