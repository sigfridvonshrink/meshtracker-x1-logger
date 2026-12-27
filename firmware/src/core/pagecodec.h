// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The page (record version 5): fixes through one coder that runs on from page to page.
//
// byte 0: how many fixes (1..254; FF a page never written); then the coder's bytes; the last 2 bytes a CRC-16 of
// everything before, never FFFF. The coder is a binary range coder with adaptive probabilities (as LZMA's): each fix
// opens with one bit — a whole fix (the 22 bytes of encodeFull without their CRC), or the changes since the second
// before, field by field: whether it changed, its sign, its size class, its top bits, each with a probability that
// follows what came before. The position is predicted from the last two while moving, from the last one standing.
//
// What the coder has learnt (Chain) is kept from one page to the next within a sector, and only a sector's first page
// starts afresh, with a whole fix (spec/firmware.md RUL-coder_afresh_each_sector, RUL-whole_fix_then_changes): so a page is read only after the ones before it in its
// sector. Each page ends its own run of coder bytes, and the page in RAM is a whole, readable page after every fix but
// for its CRC: a restart of the controller writes it as it is (tracklog.h).
#pragma once
#include "fix.h"

namespace x1 {

constexpr size_t PAGE_FIELDS = 9; // lat lon alt speed course hdop sats err pres
constexpr uint8_t PAGE_MAX_FIXES = 254;

// What is carried from page to page: the probabilities, and the last two fixes.
struct Chain {
    static constexpr int SIZES = 34;                         // a change's size class: its top bit, 2^0..2^33
    static constexpr size_t PER_FIELD = 2 + 1 + SIZES + 3 * SIZES; // changed (by: did the last one), sign, class, top two bits
    static constexpr size_t PROBS = 1 + PAGE_FIELDS * PER_FIELD;
    uint16_t p[PROBS] = {};          // of a 0 bit, in 4096ths; p[0]: a whole fix follows
    uint8_t still[PAGE_FIELDS] = {}; // the field's last change was none
    Fix last, prev;
    bool hasLast = false, hasPrev = false;
    void reset();
};

class PageWriter
{
  public:
    // `buf` holds the page as it grows: `len` bytes, the CRC included. `fresh`: nothing carried over (a sector's first
    // page); else the page goes on from the one before, which this same writer built.
    void begin(uint8_t *buf, size_t len, bool fresh = true);
    // False: the fix does not fit; the page and what was learnt are left as they were.
    bool add(const Fix &f);
    uint8_t count() const { return buf_ ? buf_[0] == 0xFF ? 0 : buf_[0] : 0; }
    void seal(); // writes the CRC; the page is then ready for the flash
    static void sealPage(uint8_t *buf, size_t len);

  private:
    struct Enc {
        uint64_t low = 0;
        uint32_t range = 0xFFFFFFFF, pending = 1; // pending: bytes held back for a carry (the cache and its FFs)
        uint8_t cache = 0;
        bool first = true, over = false; // first: the opening byte, always 0, is not written
        size_t pos = 1;                  // the next byte's place in the page
    };
    void out(Enc &e, uint8_t b);
    void shiftOut(Enc &e);
    void codeBit(Enc &e, uint16_t index, int b);
    void plainBits(Enc &e, uint64_t v, int n);
    void value(Enc &e, size_t field, int64_t r);
    size_t finish(Enc e); // the coder's last bytes written after what is there; returns where they end
    uint8_t *buf_ = nullptr;
    size_t len_ = 0, top_ = 0; // top_: the furthest byte written in this page
    Enc enc_;
    Chain chain_;
    struct {
        uint16_t index, old;
    } undo_[1 + PAGE_FIELDS * (4 + Chain::SIZES)];
    size_t undoN_ = 0;
};

class PageReader
{
  public:
    // False: a page never written, or one whose CRC is wrong. `fresh` as the writer's; a page that goes on from the
    // one before is given to the reader that read that one, to its end.
    bool begin(const uint8_t *buf, size_t len, bool fresh = true);
    static bool whole(const uint8_t *buf, size_t len); // written, and its CRC right: then byte 0 is how many fixes it holds
    bool next(Fix &f); // `day` is not in the page: the caller sets it
    uint8_t count() const { return count_; }
    bool broken() const { return bad_; } // it did not read to its end: what goes on from it cannot be read either

  private:
    uint8_t byte();
    int codeBit(uint16_t index);
    uint64_t plainBits(int n);
    bool value(size_t field, int64_t &r);
    const uint8_t *buf_ = nullptr;
    size_t len_ = 0, pos_ = 0;
    uint32_t range_ = 0, code_ = 0;
    uint8_t count_ = 0, done_ = 0;
    bool bad_ = false;
    Chain chain_;
};

} // namespace x1
