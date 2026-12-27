// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "flashepo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace x1 {

static constexpr uint32_t REC = 72;
static constexpr uint32_t ANSWER_MS = 1500; // a query unanswered for so long is sent again, twice at most
static constexpr uint32_t ACK_MS = 1000;       // measured with no erase first: a record within 118 ms
static constexpr uint32_t START_ACK_MS = 15000; // measured 20 ms; the margin costs nothing
static constexpr uint32_t END_ACK_MS = 3000;    // measured 119 ms
static constexpr char LETTER[4] = {'G', 'R', 'E', 'C'};

// Only an acknowledgement is taken out. Its opening bytes, 0x04 0x24, are a stray 0x04 followed by the '$' of a
// sentence just as well (0x24 is '$'), so whatever was held back and turns out not to be one is given to the NMEA.
size_t BinIn::feed(uint8_t c, uint8_t *text)
{
    if (n_ == 0) {
        if (c != 0x04) return text[0] = c, 1; // never in NMEA text
        head_[0] = c, n_ = 1;
        return 0;
    }
    if (n_ == 1 && c != 0x24) { // a lone 0x04: not a message
        bad++, lone++;
        if (c == 0x04) return 0; // this one may open the real message (the receiver's stray byte before an answer)
        n_ = 0;
        return text[0] = c, 1;
    }
    if (n_ < 6) {
        head_[n_++] = c;
        if (n_ > 2) sum_ = n_ == 3 ? c : sum_ ^ c;
        const bool notAck = n_ == 4 && (head_[2] | head_[3] << 8) != EPO_ACK;
        if (n_ == 6) len_ = head_[4] | head_[5] << 8;
        // Not an acknowledgement, or longer than one can be (5 bytes): the bytes behind the 0x04 are the NMEA's.
        if (notAck || (n_ == 6 && len_ > MAX_PAYLOAD)) {
            const size_t k = n_ - 1;
            memcpy(text, head_ + 1, k);
            bad++, notAck ? lone++ : tooLong++;
            n_ = 0;
            return k;
        }
        if (n_ == 6) memcpy(last, head_, 6), lastN = 6;
        return 0;
    }
    const size_t at = n_++; // the byte's place in the message
    if (lastN < sizeof last) last[lastN++] = c;
    if (at < 6 + len_) sum_ ^= c;
    else if (at == 6 + len_ && c != sum_) n_ = 0, bad++, badSum++;
    else if (at == 7 + len_ && c != 0xAA) n_ = 0, bad++, badTail++;
    else if (at == 8 + len_) {
        n_ = 0;
        if (c != 0x44) return bad++, badTail++, 0;
        frames++;
        ackedId = last[6] | last[7] << 8, ackLen = (uint8_t)len_, ackLast = 5 + len_ < sizeof last ? last[5 + len_] : 0;
        if (len_ >= 2) acks++; // Quectel's note gives the payload as 4 bytes; this receiver sends 5 (the id, 00 00, 00)
    }
    return 0;
}

void BinIn::reset() { n_ = 0, len_ = 0, sum_ = 0; }

size_t epoMessage(uint16_t id, const uint8_t *payload, size_t n, uint8_t *out)
{
    out[0] = 0x04, out[1] = 0x24;
    out[2] = (uint8_t)id, out[3] = (uint8_t)(id >> 8);
    out[4] = (uint8_t)n, out[5] = (uint8_t)(n >> 8);
    memcpy(out + 6, payload, n);
    uint8_t x = 0;
    for (size_t i = 2; i < 6 + n; i++) x ^= out[i];
    out[6 + n] = x, out[7 + n] = 0xAA, out[8 + n] = 0x44;
    return n + 9;
}

bool FlashEpo::due(uint32_t ourFirst, uint16_t ourSets, uint32_t rxFirst, uint16_t rxSets)
{
    if (!ourFirst || !ourSets) return false;
    if (!rxSets || !rxFirst) return true;
    if (ourFirst >= rxFirst + 24) return true;
    return ourFirst >= rxFirst && rxSets < ourSets;
}

static size_t kindOf(uint8_t sys) { return sys == 0 || sys == 1 ? 0 : sys == 2 ? 1 : 2; }
static uint32_t hourOf(const uint8_t *r) { return r[0] | r[1] << 8 | (uint32_t)r[2] << 16; }

// A file's first set and its number of sets, from its records (Galileo's and BDS's first record is the ionosphere's).
static void span(const EpoSlots &slots, size_t kind, uint32_t &first, uint16_t &sets)
{
    first = 0, sets = 0;
    const EpoFile &f = slots.held(kind);
    const uint32_t at = kind ? REC : 0;
    uint8_t a[4], b[4];
    if (!f.present || f.size < at + REC || f.size % REC) return;
    if (!slots.read(kind, at, a, 4) || !slots.read(kind, f.size - REC, b, 4)) return;
    const uint32_t h0 = hourOf(a), h1 = hourOf(b);
    if (h1 < h0 || (h1 - h0) % 6) return;
    first = h0, sets = (uint16_t)((h1 - h0) / 6 + 1);
}

void FlashEpo::arm(uint32_t now)
{
    // A run under way goes on (a push sends it back to waiting by itself, its open set ended first): only its tries
    // are counted anew.
    if (busy()) return (void)(retries_ = 0);
    phase_ = Settle, since_ = now, retries_ = 0, waiting_ = false, tries_ = 0;
    open_ = closing_ = false, records_ = 0, closingFor_ = Result::None, closingWhy_[0] = 0;
    result = Result::Waiting, written = 0, skipped = 0, acked = 0, why[0] = 0;
    slowest[0] = slowest[1] = slowest[2] = 0;
}

void FlashEpo::stop()
{
    if (busy()) finish(Result::Stopped, "switched off");
}

void FlashEpo::finish(Result r, const char *where)
{
    phase_ = Idle, result = r, waiting_ = false;
    snprintf(why, sizeof why, "%s", where);
}

bool FlashEpo::again(uint32_t now)
{
    if (++retries_ > 2) return false;
    phase_ = Settle, since_ = now, waiting_ = false, tries_ = 0;
    return true;
}

bool FlashEpo::ask(uint32_t now, const NmeaIn &in, const char *prefix, Out &out)
{
    if (!waiting_) {
        waiting_ = true, tries_++, sentAt_ = now, pairs_ = in.pairs, acks_ = in.acks;
        out.text = text_;
        return false;
    }
    if (in.acks != acks_) {
        acks_ = in.acks;
        if (in.ackId == (uint16_t)atoi(text_ + 5) && in.ackResult > 1 && in.ackResult != 255) {
            finish(Result::Refused, text_);
            return false;
        }
    }
    if (in.pairs != pairs_) {
        pairs_ = in.pairs;
        if (!strncmp(in.pair, prefix, strlen(prefix))) return waiting_ = false, tries_ = 0, true;
    }
    if (now - sentAt_ >= ANSWER_MS) {
        if (tries_ >= 3) finish(Result::NoAnswer, text_);
        waiting_ = false; // sent again at the next poll
    }
    return false;
}

int FlashEpo::nextRecord(const EpoSlots &slots, uint8_t *rec)
{
    const size_t kind = kindOf(sys_);
    const EpoFile &f = slots.held(kind);
    if (!f.present) return -1;
    while (offset_ + REC <= f.size) {
        const uint32_t at = offset_;
        offset_ += REC;
        if (!slots.read(kind, at, rec, REC)) return -1;
        if (kind) return 1; // Galileo and BDS: the whole file, its header first
        const uint8_t sv = rec[3];
        if (sys_ == 0 ? sv >= 1 && sv <= 32 : sv >= 65 && sv <= 88) return 1;
    }
    return 0;
}

// The next system planned; none left: the check at the end (false: nothing to send now).
bool FlashEpo::nextSystem()
{
    uint8_t next = sys_ + 1;
    while (next < 4 && !(plan_ & 1 << next)) next++;
    if (next < 4) return sys_ = next, step_ = 0, offset_ = 0, records_ = 0, true;
    if (!written) { // every system planned was skipped
        char w[sizeof why];
        snprintf(w, sizeof w, "%s", why);
        return finish(Result::Unreadable, w), false;
    }
    phase_ = Verify, sys_ = 0, waiting_ = false;
    while (!(written & 1 << sys_)) sys_++;
    snprintf(text_, sizeof text_, "$PAIR470,%u", sys_);
    return false;
}

bool FlashEpo::closing(Out &out)
{
    out = Out{};
    if (phase_ != Session || !open_) return false;
    out.n = epoMessage(EPO_END, (const uint8_t *)&LETTER[sys_], 1, msg_);
    out.bin = msg_;
    open_ = false;
    return true;
}

bool FlashEpo::poll(uint32_t now, bool free, const NmeaIn &in, const BinIn &bin, const EpoSlots &slots, Out &out)
{
    out = Out{};
    if (phase_ == Idle) return false;
    if (!free) {
        // A set begun is ended before anything else: cut short, it shows as fewer sets, and is written again.
        if (phase_ == Session && open_ && !closing_) closing_ = true, closingFor_ = Result::None, step_ = 2, waiting_ = false;
        if (!closing_) {
            if (phase_ != Settle && !again(now)) return finish(Result::Stopped, "never free"), false;
            since_ = now;
            return false;
        }
    }
    switch (phase_) {
    case Settle:
        if (now - since_ < SETTLE_MS) return false;
        if (!slots.any()) return finish(Result::NothingNewer, "no set held"), false;
        result = Result::Running, phase_ = Flow;
        snprintf(text_, sizeof text_, "$PAIR867,0,0");
        // fall through
    case Flow: // flow control on would take 0x11 and 0x13 in the records for XON and XOFF (docs/hardware.md)
        if (!ask(now, in, "$PAIR867,", out)) return out.text != nullptr;
        { // "$PAIR867,0": off (the parser keeps a line without its checksum)
            char *e = nullptr;
            const unsigned long v = strtoul(in.pair + 9, &e, 10);
            if (e == in.pair + 9 || v != 0) return finish(Result::FlowControlOn), false;
        }
        phase_ = Query, sys_ = 0;
        snprintf(text_, sizeof text_, "$PAIR470,%u", sys_);
        // fall through
    case Query:
    case Verify: {
        char prefix[16];
        snprintf(prefix, sizeof prefix, "$PAIR470,%u,", sys_);
        if (!ask(now, in, prefix, out)) return out.text != nullptr;
        unsigned long f[5] = {};
        const char *p = in.pair + 9;
        for (int i = 0; i < 5 && p; i++) {
            f[i] = strtoul(p, nullptr, 10);
            p = strchr(p, ',');
            if (p) p++;
        }
        // The receiver counts every system's sets in GPS weeks (measured: the same week and time of week for all four).
        sets[sys_] = (uint16_t)f[1];
        firstHour[sys_] = f[1] ? (uint32_t)(f[2] * 168 + f[3] / 3600) : 0;
        uint8_t next = sys_ + 1;
        if (phase_ == Verify)
            while (next < 4 && !(written & 1 << next)) next++;
        if (next < 4) {
            sys_ = next;
            snprintf(text_, sizeof text_, "$PAIR470,%u", sys_);
            return false;
        }
        if (phase_ == Verify) { // kept as sent in this run, or as the set held now has it; else told
            for (uint8_t s = 0; s < 4; s++) {
                if (!(written & 1 << s) || (sets[s] == sentSets_[s] && firstHour[s] == sentFirst_[s])) continue;
                uint32_t first;
                uint16_t n;
                span(slots, kindOf(s), first, n);
                if (!n || sets[s] != n || firstHour[s] != first) {
                    char where[4] = {LETTER[s], 0};
                    return finish(Result::NotKept, where), false;
                }
            }
            return finish(Result::Written), false;
        }
        plan_ = 0;
        for (uint8_t s = 0; s < 4; s++) {
            uint32_t first;
            uint16_t n;
            span(slots, kindOf(s), first, n);
            if (due(first, n, firstHour[s], sets[s])) plan_ |= 1 << s;
        }
        if (!plan_) return finish(written ? Result::Written : Result::NothingNewer), false; // written: its check was cut short
        sys_ = 0;
        while (!(plan_ & 1 << sys_)) sys_++;
        phase_ = Session, step_ = 0, offset_ = 0, records_ = 0, waiting_ = false;
        return false;
    }
    case Session: {
        if (waiting_) {
            const uint16_t want = step_ == 0 ? EPO_START : step_ == 1 ? EPO_DATA : EPO_END;
            if (bin.acks != acks_ && bin.ackedId == want) {
                acks_ = bin.acks, waiting_ = false, acked++;
                uint32_t &slow = slowest[step_];
                if (now - sentAt_ > slow) slow = now - sentAt_;
                if (step_ == 0) step_ = 1;
                else if (step_ == 2 && closing_) { // ended early
                    open_ = closing_ = false;
                    if (closingFor_ != Result::None) return finish(closingFor_, closingWhy_), false;
                    if (!again(now)) finish(Result::Stopped, "never free");
                    return false;
                } else if (step_ == 2) {
                    open_ = false;
                    written |= 1 << sys_;
                    if (!nextSystem()) return false;
                }
            } else if (now - sentAt_ >= (step_ == 0 ? START_ACK_MS : step_ == 2 ? END_ACK_MS : ACK_MS)) {
                char where[24];
                snprintf(where, sizeof where, "%c, after %lu", LETTER[sys_], (unsigned long)acked);
                if (step_ == 2) { // its end unanswered too: nothing more to say to it now
                    const bool early = closing_, told = early && closingFor_ != Result::None;
                    open_ = closing_ = false;
                    if (early && !told && again(now)) return false;
                    return finish(told ? closingFor_ : Result::NoAnswer, told ? closingWhy_ : where), false;
                }
                // A start or a record unanswered: the receiver restarted, or silent for a while. The set is ended all the
                // same, never left open, and the run begins again as after a push; after twice it stops.
                snprintf(closingWhy_, sizeof closingWhy_, "%s", where);
                closingFor_ = retries_ < 2 ? Result::None : Result::NoAnswer, closing_ = true, step_ = 2, waiting_ = false;
            } else return false;
        }
        uint8_t rec[REC];
        if (step_ == 0) { // no start for a system with nothing to follow it: a start alone clears what the receiver holds
            offset_ = 0;
            const int r = nextRecord(slots, rec);
            offset_ = 0;
            if (r <= 0) {
                snprintf(why, sizeof why, "%c: no records", LETTER[sys_]);
                skipped |= 1 << sys_;
                if (!nextSystem()) return false;
                return false; // the next system at the next poll
            }
            span(slots, kindOf(sys_), sentFirst_[sys_], sentSets_[sys_]);
        }
        if (step_ == 1) {
            const int r = nextRecord(slots, rec);
            if (r < 0) { // the file unreadable mid-set: ended, never counted as written, so it goes in again
                snprintf(closingWhy_, sizeof closingWhy_, "%c, record %lu", LETTER[sys_], (unsigned long)records_);
                closingFor_ = Result::Unreadable, closing_ = true, step_ = 2;
            } else if (r == 0) step_ = 2;
            else records_++;
        }
        if (step_ == 1) out.n = epoMessage(EPO_DATA, rec, REC, msg_);
        else out.n = epoMessage(step_ == 0 ? EPO_START : EPO_END, (const uint8_t *)&LETTER[sys_], 1, msg_);
        out.bin = msg_;
        if (step_ == 0) open_ = true; // from the moment its start is sent, answered or not
        waiting_ = true, sentAt_ = now, acks_ = bin.acks;
        return true;
    }
    default:
        return false;
    }
}

} // namespace x1
