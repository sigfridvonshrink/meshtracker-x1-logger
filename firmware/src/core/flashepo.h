// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Flash EPO (spec/firmware.md RUL-set_into_receiver_flash, RUL-receiver_flash_orbit_days): the set the X1 holds, written into the receiver's own flash, where it lasts across
// switch-offs with no phone near — GPS and GLONASS 3 days, Galileo 7, BDS 3. Quectel's AGNSS application note V1.5,
// 2.2: each system between its own start and end message, in binary, each message acknowledged before the next.
// Decides only; main.cpp sends. Everything here runs on the host too.
#pragma once
#include "epo.h"
#include "nmea.h"

namespace x1 {

// The receiver's binary acknowledgements, taken out of its NMEA: 0x04 0x24, id 0x03E8 (2), length (2), payload (the
// acknowledged id first), checksum, 0xAA 0x44. Any other binary message is left to the NMEA parser, as noise.
class BinIn
{
  public:
    static constexpr size_t MAX_PAYLOAD = 8, MAX_TEXT = 6;
    // One byte from the receiver. Returns how many bytes are the NMEA's now, written to `text` (MAX_TEXT of room):
    // 1, the byte itself; 0, held as part of an acknowledgement; more, bytes held back that were not one after all.
    size_t feed(uint8_t c, uint8_t *text);
    void reset();         // at every start of the receiver: a message cut off by its power is forgotten
    uint32_t frames = 0, acks = 0, bad = 0;
    uint32_t lone = 0, tooLong = 0, badSum = 0, badTail = 0; // the broken ones, by what was wrong
    uint16_t ackedId = 0;
    uint8_t ackLen = 0, ackLast = 0; // the last acknowledgement's payload length and last byte (measured: 5, and 0)
    uint8_t last[16] = {}; // the last whole message's first bytes
    size_t lastN = 0;

  private:
    uint8_t head_[6] = {};
    size_t n_ = 0, len_ = 0;
    uint8_t sum_ = 0;
};

// One binary message to the receiver; `out` holds n + 9 bytes. Returns its length.
size_t epoMessage(uint16_t id, const uint8_t *payload, size_t n, uint8_t *out);
constexpr uint16_t EPO_START = 0x04B0, EPO_DATA = 0x04B1, EPO_END = 0x04B2, EPO_ACK = 0x03E8;

class FlashEpo
{
  public:
    static constexpr uint32_t SETTLE_MS = 30000; // free for so long first: the receiver set up, no push, no Host EPO
    enum class Result : uint8_t { None, Waiting, Running, NothingNewer, Written, FlowControlOn, NoAnswer, Refused, Stopped, Unreadable, NotKept };

    void arm(uint32_t now);          // at every start and after every push: look, then write what is a day newer
    void stop();                     // switched off: ended where it is (after closing())
    bool busy() const { return phase_ != Idle; }
    struct Out {
        const char *text = nullptr;  // a $PAIR command, or
        const uint8_t *bin = nullptr; // a binary message of n bytes
        size_t n = 0;
    };
    // Switched off mid-set: its end message, to send and wait for at once; false if no set is open.
    bool closing(Out &out);
    // `free`: the receiver set up, no push under way, no Host EPO being given. Taken away mid-way, or a start or a record
    // left unacknowledged, the run goes back to waiting, twice at most in all.
    bool poll(uint32_t now, bool free, const NmeaIn &in, const BinIn &bin, const EpoSlots &slots, Out &out);

    // For `i`: the last run.
    Result result = Result::None;
    uint8_t written = 0;            // bit s: system s written (0 GPS, 1 GLONASS, 2 Galileo, 3 BDS)
    uint8_t skipped = 0;            // bit s: due, but the file held has none of its records: never begun
    uint16_t sets[4] = {};          // what the receiver reported holding, last asked
    uint32_t firstHour[4] = {};     // its first set's GPS hour, 0 none
    uint32_t acked = 0;             // binary messages acknowledged
    uint32_t slowest[3] = {};       // ms, the slowest acknowledgement of a start, a record, an end
    char why[24] = "";              // where it stopped, when it did

    // The rule (RUL-system_written_when_none, RUL-system_written_when_day_older, RUL-system_written_when_fewer_sets): a file goes in when the receiver holds none of its system, or holds sets a day older, or holds
    // fewer sets than the file, which does not start earlier (a write cut short). Public for the tests.
    static bool due(uint32_t ourFirst, uint16_t ourSets, uint32_t rxFirst, uint16_t rxSets);

  private:
    enum Phase : uint8_t { Idle, Settle, Flow, Query, Session, Verify } phase_ = Idle;
    bool ask(uint32_t now, const NmeaIn &in, const char *prefix, Out &out); // true once answered; fills out to send
    void finish(Result r, const char *where = "");
    bool again(uint32_t now); // back to waiting, from the beginning once free again; false: that was twice already
    bool nextSystem();
    int nextRecord(const EpoSlots &slots, uint8_t *rec); // the session's next record: 1, 0 at the end, -1 unreadable
    uint32_t since_ = 0, sentAt_ = 0, pairs_ = 0, acks_ = 0, offset_ = 0;
    uint8_t sys_ = 0, step_ = 0, tries_ = 0, retries_ = 0, plan_ = 0; // step_: 0 start, 1 records, 2 end
    bool waiting_ = false, open_ = false, closing_ = false; // open_: a start acknowledged, its end not yet
    uint32_t records_ = 0;
    uint32_t sentFirst_[4] = {}; // each system as its start was last sent: its first set's GPS hour and its sets. The set
    uint16_t sentSets_[4] = {};  // held may be another by the check at the end, a push having come between.
    Result closingFor_ = Result::None; // a set ended early: what the run then finishes as (None: begun again)
    char closingWhy_[24] = "";
    char text_[16] = "";
    uint8_t msg_[72 + 9] = {};
};

} // namespace x1
