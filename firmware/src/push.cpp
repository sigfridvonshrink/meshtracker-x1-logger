// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "push.h"
#include "stop.h"
#include "core/aid.h"
#include "core/rtc.h"
#include <Arduino.h>
#include <bluefruit.h>
#include <InternalFileSystem.h>
#include <flash/flash_nrf5x.h>
#include <utility/bonding.h>
#include <stdlib.h>
#include <string.h>

using namespace x1;

namespace {

constexpr uint32_t SLOT_BASE = 0x84000; // two slots up to 0xDE000, below Meshtastic's old region (x1_logger.ld)
constexpr uint32_t WINDOW_MS = 60000, ERROR_MS = 3000, HANG_UP_MS = 300, PAIRING_MS = 30000;

// f2378d3d-3796-4dcc-ba41-e8e33c333744, df44c97b-e98c-421a-9edb-b8a9f8463743, e3d44cbd-7b68-4d8b-b9c7-6e863bb9cece
const uint8_t SVC[16] = {0x44, 0x37, 0x33, 0x3C, 0xE3, 0xE8, 0x41, 0xBA, 0xCC, 0x4D, 0x96, 0x37, 0x3D, 0x8D, 0x37, 0xF2};
const uint8_t PUSH[16] = {0x43, 0x37, 0x46, 0xF8, 0xA9, 0xB8, 0xDB, 0x9E, 0x1A, 0x42, 0x8C, 0xE9, 0x7B, 0xC9, 0x44, 0xDF};
const uint8_t RESULT[16] = {0xCE, 0xCE, 0xB9, 0x3B, 0x86, 0x6E, 0xC7, 0xB9, 0x8B, 0x4D, 0x68, 0x7B, 0xBD, 0x4C, 0xD4, 0xE3};

// The controller's flash through the core's page cache, which Bluetooth's bond store uses too: a write erases what it
// needs itself, while the SoftDevice runs as well as before it does. One cache, two writers: each use holds the bond
// file system's own lock, which the Bluetooth task takes for its writes.
struct Lock {
    Lock() { InternalFS._lockFS(); }
    ~Lock() { InternalFS._unlockFS(); }
};
struct InternalNvm : Nvm {
    bool read(uint32_t a, void *o, size_t n) override { Lock l; return flash_nrf5x_read(o, a, n) == (int)n; }
    bool write(uint32_t a, const void *i, size_t n) override { Lock l; return flash_nrf5x_write(a, i, n) == (int)n; }
    bool erase(uint32_t a) override { Lock l; return flash_nrf5x_erase(a); }
    bool flush() override { Lock l; return flash_nrf5x_flush(), true; }
    bool erasesItself() const override { return true; }
} nvm;
EpoSlots slots_(nvm, SLOT_BASE);

BLEService svc(SVC);
BLECharacteristic chPush(PUSH), chResult(RESULT);

struct Msg {
    uint16_t n;
    uint8_t b[244];
};
QueueHandle_t queue;
enum State : uint8_t { Off, Waiting, Receiving, Telling, Ending } state = Off; // Telling: the battery log, to the phone
push::Host host;
LogSender sender;
uint32_t logFrom = 0; // where the battery log is told from in this push
char pinText[7];
uint32_t pinNow = 0;
bool pinNew = false;
bool started = false, headerNew = false, transfer = false, failed = false;
uint8_t cause = CAUSE_BUTTON;  // what opened this window: told to the phone (RUL-msg_81_charge_cause)
uint8_t causes = 0;            // every cause it had, a bit each
constexpr uint8_t CHARGES_OWN = 1 << CAUSE_AT_80 | 1 << CAUSE_ASK | 1 << CAUSE_FULL; // the others are a user's
uint8_t userCause = CAUSE_BUTTON; // the newest of a user's among them, which the light follows
bool pairingOn = false;        // the 60 s are over, and a pairing under way has its PAIRING_MS
int pending = -1;              // a window asked for while this one had a push already: opened when it ends
bool endedNew = false, endedPushed = false, endedAsked = false;
struct {
    uint16_t mv, rate;
    uint8_t percent, flags;
} batt = {}; // as main last told it
ChargeTell chargeNow; // likewise
MorningSchedule morningWas; // as it was before the last header: what was in force while the clock was empty
MorningSchedule morningNow; // as the last header gave it, kept in the flash (spec/firmware.md RUL-morning_start_in_flash)
bool morningKept = true;    // false: the flash did not take it; written again at the next header
void saveMorning(const MorningSchedule &s);
volatile bool overflow = false;
// A pairing in this connection: asked for (the PIN is used up, whatever comes of it), and how it ended.
volatile bool pairTried = false;
volatile uint16_t pairLink = BLE_CONN_HANDLE_INVALID; // the link the pairing was asked on
// The last pairing as it went, for `i`: nothing here is secret.
struct {
    volatile uint32_t asked = 0, hungUp = 0, kept = 0, dropped = 0;
    volatile uint8_t peerLesc = 0, peerMitm = 0, peerIo = 0xFF; // what the other side offered
    volatile uint8_t status = 0xFF, lesc = 0, bonded = 0, levels = 0; // how the SoftDevice says it ended
    volatile uint8_t linkMode = 0, linkLevel = 0;                    // the link's security when its keys were kept
    volatile uint8_t filesAfter = 0, mineFound = 0;
    volatile uint32_t removed = 0; // other bond files taken away after a pairing with the PIN
} pairing;
// The bonds kept when the window opened (one, by RUL-pair_one_bond): what a pairing with the PIN replaces.
char bondsBefore[4][16];
uint8_t bondsBeforeN = 0;
volatile uint16_t conn = BLE_CONN_HANDLE_INVALID;
uint32_t openedAt = 0, errorAt = 0, endAt = 0, pushCount = 0;
volatile uint32_t lostCount = 0;
EpoHeader hdr;
uint32_t hdrAt = 0; // the clockMs() it was taken at
uint8_t want = 0, told = 0; // told: the files whose result has gone to the phone
uint8_t headers = 0;        // taken in this window

// The file being received, in RAM first: its CRC checked there, and only then written to the flash, while the
// phone waits for its result before sending the next. No RAM to be had: straight to the flash, as it comes.
uint8_t *ram = nullptr;
int cur = -1;
uint32_t got = 0, crc = 0;
bool bad = false;
// For `i`: the last push as it went.
int heapAtHeader = -1;
uint32_t ramAsked = 0, lastGot = 0;
int lastKind = -1;
bool ramGot = false, lastBad = false;

void freeRam()
{
    free(ram);
    ram = nullptr;
    cur = -1;
}

void onWrite(uint16_t, BLECharacteristic *, uint8_t *data, uint16_t len) // the Bluetooth task: queued for loop()
{
    Msg m;
    if (len > sizeof m.b) return (void)(overflow = true, lostCount++); // longer than a write may be: never cut silently
    m.n = len;
    memcpy(m.b, data, m.n);
    if (xQueueSend(queue, &m, 0) != pdTRUE) overflow = true, lostCount++;
}
void onConnect(uint16_t h) { conn = h; }
void onDisconnect(uint16_t, uint8_t) { conn = BLE_CONN_HANDLE_INVALID; }
// The SoftDevice's task, after the library has dealt with the event.
void onEvent(ble_evt_t *e)
{
    switch (e->header.evt_id) {
    case BLE_GAP_EVT_SEC_PARAMS_REQUEST: {
        const ble_gap_sec_params_t &p = e->evt.gap_evt.params.sec_params_request.peer_params;
        // One pairing a link (RUL-pin_new_after_pairing): a second asking on the same link is hung up on, the PIN having served.
        if (pairTried && pairLink == e->evt.gap_evt.conn_handle) {
            pairing.hungUp++, sd_ble_gap_disconnect(e->evt.gap_evt.conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
            break;
        }
        pairTried = true, pairLink = e->evt.gap_evt.conn_handle;
        pairing.asked++, pairing.peerLesc = p.lesc, pairing.peerMitm = p.mitm, pairing.peerIo = p.io_caps;
        pairing.status = 0xFF;
        // Only LE Secure Connections with the PIN typed on the other side (RUL-pair_not_secure_hung_up, RUL-pair_no_typing_hung_up). Anything else — the older pairing,
        // or one with nothing to type on, which would pair without a PIN — is hung up on before it can finish.
        const bool types = p.io_caps == BLE_GAP_IO_CAPS_KEYBOARD_ONLY || p.io_caps == BLE_GAP_IO_CAPS_KEYBOARD_DISPLAY;
        if (!p.lesc || !p.mitm || !types) pairing.hungUp++, sd_ble_gap_disconnect(e->evt.gap_evt.conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        break;
    }
    case BLE_GAP_EVT_AUTH_STATUS: {
        const ble_gap_evt_auth_status_t &s = e->evt.gap_evt.params.auth_status;
        pairing.status = s.auth_status, pairing.lesc = s.lesc, pairing.bonded = s.bonded;
        pairing.levels = (uint8_t)(s.sm1_levels.lv1 | s.sm1_levels.lv2 << 1 | s.sm1_levels.lv3 << 2 | s.sm1_levels.lv4 << 3);
        // A pairing that failed is hung up on: the PIN is drawn anew once the link is gone, so each serves once (RUL-pin_new_after_pairing).
        if (s.auth_status != BLE_GAP_SEC_STATUS_SUCCESS) pairing.hungUp++, sd_ble_gap_disconnect(e->evt.gap_evt.conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        break;
    }
    default: break;
    }
}

// The bond files now: up to `max` names, each the 12 hex digits of a phone's address.
uint8_t bondNames(char names[][16], uint8_t max)
{
    uint8_t n = 0;
    Adafruit_LittleFS_Namespace::File dir(BOND_DIR_PRPH, Adafruit_LittleFS_Namespace::FILE_O_READ, InternalFS);
    Adafruit_LittleFS_Namespace::File f(InternalFS);
    while ((f = dir.openNextFile(Adafruit_LittleFS_Namespace::FILE_O_READ))) {
        if (!f.isDirectory() && n < max) snprintf(names[n++], 16, "%s", f.name());
        f.close();
    }
    dir.close();
    return n;
}

// A pairing ended well; the library's task, after it has kept the new keys. Whether the PIN was typed is read from the
// link itself: security mode 1, level 3 (a passkey) or 4 (a passkey over LE Secure Connections) — without the PIN no
// pairing reaches them. With it, this phone is now the only one, and the bonds from before go — only now, never at the
// asking (RUL-pair_replaced_on_success_only). Without it, its keys are not kept.
void onPaired(uint16_t h, uint8_t status)
{
    if (status != BLE_GAP_SEC_STATUS_SUCCESS) return;
    BLEConnection *c = Bluefruit.Connection(h);
    const ble_gap_conn_sec_mode_t m = c ? c->getSecureMode() : ble_gap_conn_sec_mode_t{0, 0};
    pairing.linkMode = m.sm, pairing.linkLevel = m.lv;
    if (!c || m.sm != 1 || m.lv < 3) {
        pairing.dropped++;
        if (c) c->removeBondKey(), c->disconnect();
        return;
    }
    pairing.kept++;
    // The new bond's file is named after the phone's own address, which the connection now gives: every other file
    // goes. Never told apart by which names were there before: the same phone pairing again writes the same name, and
    // the library leaves stray files beside it (a subscription written before the keys were in).
    const ble_gap_addr_t a = c->getPeerAddr();
    char mine[16];
    snprintf(mine, sizeof mine, "%02X%02X%02X%02X%02X%02X", a.addr[0], a.addr[1], a.addr[2], a.addr[3], a.addr[4], a.addr[5]);
    char now[8][16];
    const uint8_t n = bondNames(now, 8);
    uint8_t left = n;
    bool found = false;
    for (uint8_t i = 0; i < n; i++) found |= !strcmp(now[i], mine);
    pairing.mineFound = found;
    if (!found) return (void)(pairing.filesAfter = n); // not where it is expected: nothing is removed on a guess
    for (uint8_t i = 0; i < n; i++) {
        if (!strcmp(now[i], mine)) continue;
        char path[160];
        snprintf(path, sizeof path, "%s/%s", BOND_DIR_PRPH, now[i]);
        if (InternalFS.remove(path)) left--, pairing.removed++;
    }
    pairing.filesAfter = left;
}

// The generator itself before Bluetooth has been started, through the SoftDevice after.
void randomBytes(uint8_t *b, uint8_t n)
{
    uint8_t sd = 0;
    sd_softdevice_is_enabled(&sd);
    if (sd) {
        while (sd_rand_application_vector_get(b, n) != NRF_SUCCESS) delay(1);
        return;
    }
    NRF_RNG->CONFIG = RNG_CONFIG_DERCEN_Enabled << RNG_CONFIG_DERCEN_Pos; // bias corrected
    NRF_RNG->TASKS_START = 1;
    for (uint8_t i = 0; i < n; i++) {
        NRF_RNG->EVENTS_VALRDY = 0;
        while (!NRF_RNG->EVENTS_VALRDY) {
        }
        b[i] = (uint8_t)NRF_RNG->VALUE;
    }
    NRF_RNG->TASKS_STOP = 1;
}

uint32_t randomPin() // six random digits
{
    for (;;) {
        uint8_t b[3];
        randomBytes(b, sizeof b);
        uint32_t pin;
        if (pinFromRandom(b[0] | b[1] << 8 | (uint32_t)b[2] << 16, pin)) return pin;
    }
}

void setPasskey()
{
    ble_opt_t opt;
    memset(&opt, 0, sizeof opt);
    opt.gap_opt.passkey.p_passkey = (const uint8_t *)pinText;
    sd_ble_opt_set(BLE_GAP_OPT_PASSKEY, &opt);
}

void newPin()
{
    pinNow = randomPin();
    snprintf(pinText, sizeof pinText, "%06lu", (unsigned long)pinNow);
    pinNew = true;
    if (started) setPasskey();
}

bool tell(const uint8_t *b, uint16_t n) { return conn != BLE_CONN_HANDLE_INVALID && chResult.notify(conn, b, n); }

void start()
{
    queue = xQueueCreate(64, sizeof(Msg)); // ~3.5 times what arrives while a flash page is written (~130 ms)
    if (!queue) return; // no RAM for it: no window, tried again at the next
    Bluefruit.autoConnLed(false);
    Bluefruit.configPrphBandwidth(BANDWIDTH_MAX); // MTU 247
    STEP(31);
    Bluefruit.begin(1, 0);
    STEP(32);
    Bluefruit.setTxPower(0);
    Bluefruit.setName("X1");
    Bluefruit.setEventCallback(onEvent);
    Bluefruit.Periph.setConnectCallback(onConnect);
    Bluefruit.Periph.setDisconnectCallback(onDisconnect);
    Bluefruit.Periph.setConnInterval(6, 12); // 7.5-15 ms asked: several writes each
    // LE Secure Connections with the PIN as a fixed passkey, the X1 the side that "shows" it (RUL-pair_le_secure, RUL-pair_pin_as_passkey)
    Bluefruit.Security.setIOCaps(true, false, false);
    Bluefruit.Security.setMITM(true);
    Bluefruit.Security.setPairCompleteCallback(onPaired);
    setPasskey();
    STEP(33);

    svc.begin();
    chPush.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    chPush.setPermission(SECMODE_NO_ACCESS, SECMODE_ENC_WITH_MITM);
    chPush.setMaxLen(244);
    chPush.setWriteCallback(onWrite);
    chPush.begin();
    chResult.setProperties(CHR_PROPS_NOTIFY);
    chResult.setPermission(SECMODE_ENC_WITH_MITM, SECMODE_NO_ACCESS);
    chResult.setMaxLen(244); // the longest message, the battery log's: a notification is cut to this
    chResult.begin();

    Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
    Bluefruit.Advertising.addService(svc);
    Bluefruit.ScanResponse.addName();
    Bluefruit.Advertising.restartOnDisconnect(false);
    Bluefruit.Advertising.setInterval(160, 160); // 100 ms (RUL-x1_advertises_every_100_ms)
    started = true;
    STEP(34);
}

void close(uint32_t now)
{
    freeRam();
    Bluefruit.Advertising.stop();
    if (conn != BLE_CONN_HANDLE_INVALID) Bluefruit.disconnect(conn);
    if (state == Receiving || (transfer && state != Ending) || failed || overflow) errorAt = now ? now : 1;
    state = Off;
    endedNew = true, endedPushed = headers > 0, endedAsked = causes & (1 << CAUSE_AT_80 | 1 << CAUSE_ASK);
}

void refuse()
{
    uint8_t v[FIRMWARE_BYTES], r[REFUSED_BYTES];
    firmwareVersion(host.version, v);
    refusal(v, r);
    tell(r, sizeof r);
}

void handle(const Msg &m, uint32_t now)
{
    if (!m.n) return;
    switch (m.b[0]) {
    case 0x01: {
        const uint32_t at = clockMs(); // before the slot's copying below, which takes seconds: the time told is this moment's
        EpoHeader h;
        if (!parseHeader(m.b, m.n, h) || h.version != EPO_PROTOCOL) { // damaged or no time at all, or another version: answered, not left to wait
            refuse();
            failed = true;
            state = Ending, endAt = now;
            return;
        }
        if (++headers > 3) { // a window takes three pushes at most: each copies what is kept through the flash
            refuse();
            failed = true;
            state = Ending, endAt = now;
            return;
        }
        hdr = h, hdrAt = at;
        failed = false, overflow = false; // a push of its own: what the one before it in this window lost is not its failure
        headerNew = true, transfer = true, pushCount++;
        lastKind = -1, lastGot = 0, lastBad = false;
        uint8_t tooBig;
        want = slots_.wanted(hdr, tooBig);
        for (uint8_t k = 0; k < EPO_KINDS; k++)
            if (tooBig & (1 << k)) {
                const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)FileResult::TooBig};
                tell(r, 3);
                failed = true;
            }
        if (!slots_.begin(hdr, want)) { // the flash failed while what is kept was copied over: nothing is taken, and the phone told
            for (uint8_t k = 0; k < EPO_KINDS; k++)
                if (want & (1 << k)) {
                    const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)FileResult::Incomplete};
                    tell(r, 3);
                }
            failed = true, want = 0;
        }
        uint32_t biggest = 0;
        for (uint8_t k = 0; k < EPO_KINDS; k++)
            if (want & (1 << k) && hdr.files[k].size > biggest) biggest = hdr.files[k].size;
        freeRam();
        told = 0;
        heapAtHeader = dbgHeapFree();
        ramAsked = biggest;
        if (biggest) ram = (uint8_t *)malloc(biggest);
        ramGot = ram != nullptr;
        morningWas = morningNow;
        saveMorning(hdr.morning);
        const uint8_t b[BATTERY_BYTES] = {(uint8_t)batt.mv, (uint8_t)(batt.mv >> 8), batt.percent, batt.flags, (uint8_t)batt.rate, (uint8_t)(batt.rate >> 8)};
        ChargeTell c = chargeNow;
        c.cause = cause;
        logFrom = LogSender::startOf(*host.log, hdr.logId, hdr.logNext);
        uint8_t v[FIRMWARE_BYTES], r[WANT_BYTES];
        firmwareVersion(host.version, v);
        wantAnswer(want, cause == CAUSE_MORNING ? 1 : 0, b, c, host.tableCrc(), host.log->id(), logFrom, host.curveCrc(), v, r);
        tell(r, sizeof r);
        state = want ? Receiving : Waiting;
        return;
    }
    case 0x02: {
        if (m.n <= 6 || m.b[1] >= EPO_KINDS) return;
        const uint8_t k = m.b[1];
        const uint32_t off = m.b[2] | m.b[3] << 8 | m.b[4] << 16 | (uint32_t)m.b[5] << 24, n = m.n - 6u;
        if (!ram) { // straight to the flash; its result as soon as the file is whole
            if (told & (1 << k)) return;
            slots_.data(k, off, m.b + 6, n);
            FileResult res;
            if (!slots_.complete(k, res)) return;
            const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)res};
            tell(r, 3);
            told |= (uint8_t)(1 << k);
            failed |= res != FileResult::Taken;
            return;
        }
        if (!(want & (1 << k)) || told & (1 << k)) return;
        if (k != cur) cur = k, got = 0, crc = 0, bad = false;
        if (bad || off != got || off + n > hdr.files[k].size) { // out of order or lost: told at once, not at the end
            bad = lastBad = true;
            const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)FileResult::Incomplete};
            tell(r, 3);
            told |= (uint8_t)(1 << k);
            failed = true;
            cur = -1;
            return;
        }
        memcpy(ram + off, m.b + 6, n);
        got += n, crc = crc32(m.b + 6, n, crc);
        lastKind = k, lastGot = got, lastBad = bad;
        if (got < hdr.files[k].size) return;
        FileResult res = FileResult::ChecksumWrong;
        if (crc == hdr.files[k].crc) { // whole and right: to the flash, then its result
            res = FileResult::Taken;
            for (uint32_t o = 0; o < got && res == FileResult::Taken; o += NVM_PAGE)
                if (!slots_.data(k, o, ram + o, got - o < NVM_PAGE ? got - o : NVM_PAGE)) res = FileResult::Incomplete;
            if (res == FileResult::Taken && !slots_.finish(k)) res = FileResult::Incomplete; // in the flash, not a cache
        }
        const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)res};
        tell(r, 3);
        told |= (uint8_t)(1 << k);
        failed |= res != FileResult::Taken;
        cur = -1;
        return;
    }
    case 0x03: {
        if (state == Telling) return; // an end said twice: the first one stands
        if (want) {
            FileResult res[EPO_KINDS];
            bool committed;
            slots_.end(res, committed);
            for (uint8_t k = 0; k < EPO_KINDS; k++) {
                if (!(want & (1 << k))) continue;
                // The set not taken as a whole (another file wrong, or the flash): no file of it is, and a "taken"
                // already told as it came in is taken back.
                if (!committed && res[k] == FileResult::Taken) res[k] = FileResult::Incomplete;
                else if (told & (1 << k)) continue; // told as it came in
                const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)res[k]};
                tell(r, 3);
                failed |= res[k] != FileResult::Taken;
            }
        }
        failed |= overflow; // a message lost: its file shows as incomplete as well
        freeRam();
        if (!transfer) return (void)(state = Ending, endAt = now); // an end with no header
        const BLEConnection *c = Bluefruit.Connection(conn);
        host.lock();
        sender.begin(*host.log, logFrom, c ? const_cast<BLEConnection *>(c)->getMtu() - 3u : 0, now);
        host.unlock();
        state = Telling;
        return;
    }
    case MSG_TABLE:
    case MSG_CURVE: { // the app's table and its charging curve, answered at once (RUL-msg_86_table_receipt, RUL-msg_87_curve_receipt)
        if (!transfer) return;
        const bool table = m.b[0] == MSG_TABLE, ok = (table ? host.table : host.curve)(m.b, m.n, hdr.utc);
        failed |= !ok;
        uint8_t r[TAKEN_BYTES];
        takenReceipt(table ? MSG_TABLE_RECEIPT : MSG_CURVE_RECEIPT, ok, table ? host.tableCrc() : host.curveCrc(), r);
        tell(r, sizeof r);
        return;
    }
    case MSG_LOG_RECEIPT: sender.receipt(m.b, m.n, now); return;
    default: return;
    }
}

// The morning start, in the bond store's file system beside the bonds: one small file, rewritten whole.
const char *const MORNING_FILE = "/x1morning";

void loadMorning()
{
    InternalFS.begin();
    uint8_t b[SCHEDULE_BYTES];
    if (const size_t n = push::readWhole(MORNING_FILE, b, sizeof b)) readSchedule(b, n, morningNow);
}

void saveMorning(const MorningSchedule &s)
{
    if (morningKept && s.on == morningNow.on && s.minute == morningNow.minute && s.offset == morningNow.offset && s.lastDay == morningNow.lastDay &&
        s.changeAt == morningNow.changeAt && s.offsetAfter == morningNow.offsetAfter) return;
    morningNow = s;
    uint8_t b[SCHEDULE_BYTES];
    writeSchedule(s, b);
    morningKept = push::writeWhole(MORNING_FILE, b, sizeof b);
}

void secondName(const char *path, char out[32]) { snprintf(out, 32, "%s.new", path); }

size_t readFile(const char *path, uint8_t *b, size_t n)
{
    Adafruit_LittleFS_Namespace::File f(InternalFS);
    if (!f.open(path, Adafruit_LittleFS_Namespace::FILE_O_READ)) return 0;
    const int k = f.read(b, (uint16_t)n);
    f.close();
    return k > 0 ? (size_t)k : 0;
}

} // namespace

namespace push {

void setup(const Host &h)
{
    host = h;
    newPin(); // at every start of the controller, so after every switch-off as well (RUL-pin_new_at_every_start)
    pinNew = false;
    slots_.mount();
    loadMorning();
}

const MorningSchedule &morning() { return morningNow; }
const MorningSchedule &morningBefore() { return morningWas; }

void battery(uint16_t mv, uint8_t percent, uint8_t flags, uint16_t rate) { batt = {mv, rate, percent, flags}; }
void charge(const ChargeTell &c) { chargeNow = c; }

bool writeWhole(const char *path, const uint8_t *b, size_t n)
{
    char next[32];
    uint8_t back[160];
    if (n > sizeof back) return false;
    secondName(path, next);
    for (int i = 0; i < 2; i++) {
        if (InternalFS.exists(next)) InternalFS.remove(next); // the file system's write appends
        Adafruit_LittleFS_Namespace::File f(InternalFS);
        if (!f.open(next, Adafruit_LittleFS_Namespace::FILE_O_WRITE)) continue;
        const bool wrote = f.write(b, n) == n;
        f.close(); // what puts it in the flash, and tells nothing: so it is read back
        // the rename takes the place of the file there in one step (littlefs)
        if (wrote && readFile(next, back, sizeof back) == n && !memcmp(back, b, n) && InternalFS.rename(next, path)) return true;
    }
    return false;
}

size_t readWhole(const char *path, uint8_t *b, size_t n)
{
    char next[32];
    secondName(path, next);
    if (InternalFS.exists(next)) { // a reset came before the rename
        uint8_t any;
        if (InternalFS.exists(path) || !readFile(next, &any, 1)) InternalFS.remove(next);
        else InternalFS.rename(next, path);
    }
    return readFile(path, b, n);
}

bool ended(bool &asked, bool &pushed)
{
    if (!endedNew) return false;
    endedNew = false, asked = endedAsked, pushed = endedPushed;
    return true;
}

uint16_t random16()
{
    uint8_t b[2];
    do randomBytes(b, sizeof b);
    while (!(b[0] | b[1]));
    return (uint16_t)(b[0] | b[1] << 8);
}

uint32_t pin() { return pinNow; }
bool pinChanged()
{
    const bool c = pinNew;
    pinNew = false;
    return c;
}

void open(uint32_t now, uint8_t why)
{
    if (stop::quiet) return;
    const bool users = !(CHARGES_OWN & 1 << why);
    if (state != Off) {
        // No push yet: this window serves, told by the newest cause (the morning start's after a double click), and a
        // user's begins its 60 s again, seen for all of them; with a link up, poll() shows it again once that ends. A push
        // already in it, or its end: the new window follows it, so the phone hears of the new cause too.
        if (headers || state != Waiting) return (void)(pending = why);
        cause = why, causes |= (uint8_t)(1 << why);
        if (!users) return;
        userCause = why, openedAt = now, pairingOn = false;
        if (conn == BLE_CONN_HANDLE_INVALID) Bluefruit.Advertising.stop(), Bluefruit.Advertising.start(WINDOW_MS / 1000);
        return;
    }
    pending = -1;
    cause = why, causes = (uint8_t)(1 << why);
    if (users) userCause = why;
    if (!started) start();
    if (!started) return;
    Msg m;
    while (xQueueReceive(queue, &m, 0) == pdTRUE) {
    }
    headerNew = transfer = failed = false;
    overflow = false;
    want = 0, headers = 0;
    if (!(errorAt && now - errorAt < ERROR_MS)) errorAt = 0; // a window that follows a failed push at once: its red is shown out first (RUL-push_with_errors_red)
    if (pairTried) newPin(); // tried in the window before, its link not yet seen ended: that PIN has served (RUL-pin_new_after_pairing)
    pairTried = pairingOn = false;
    STEP(35);
    bondsBeforeN = bondNames(bondsBefore, 4);
    STEP(36);
    openedAt = now;
    state = Waiting;
    Bluefruit.Advertising.start(WINDOW_MS / 1000);
}

void poll(uint32_t now)
{
    // A PIN serves one pairing, tried or done (who listens to a pairing, or guesses at one, learns of its PIN): a new
    // one once that connection has ended.
    if (pairTried && !Bluefruit.connected()) pairTried = false, newPin();
    if (state == Off) return;
    Msg m;
    while (state != Ending && xQueueReceive(queue, &m, 0) == pdTRUE) handle(m, now);
    if (overflow && state == Receiving) // a message lost: every file still coming is incomplete, and the phone told now
        for (uint8_t k = 0; k < EPO_KINDS; k++)
            if (want & (1 << k) && !(told & (1 << k))) {
                const uint8_t r[3] = {MSG_RESULT, k, (uint8_t)FileResult::Incomplete};
                tell(r, 3);
                told |= (uint8_t)(1 << k);
                failed = true;
            }
    // The battery log, on its own once the files are in (RUL-app_log_lines_lacked, RUL-app_log_done_when_confirmed): done is said only when the phone has confirmed the last line.
    while (state == Telling) {
        static uint8_t b[LogSender::BYTES_MAX];
        host.lock();
        const size_t n = sender.message(b, now);
        host.unlock();
        if (n) {
            if (!tell(b, (uint16_t)n)) break; // no room in the radio's queue: the same again
            sender.sent(now);
            continue;
        }
        if (sender.state() == LogSender::State::Sending) break; // a receipt awaited
        if (sender.state() == LogSender::State::Done) {
            const uint8_t d[1] = {MSG_DONE};
            tell(d, 1);
        } else {
            failed = true;
        }
        state = Ending, endAt = now;
    }
    // The link gone before any push came (a stranger's connection, a pairing given up, a phone that failed early):
    // seen again for what is left of the window, so the phone can try once more and a stranger cannot end it.
    static uint32_t unseenSince = 0;
    if (state == Waiting && !transfer && !Bluefruit.connected() && !Bluefruit.Advertising.isRunning() && now - openedAt + 2000 < WINDOW_MS) {
        if (!unseenSince) unseenSince = now ? now : 1;
        else if (now - unseenSince >= 500) unseenSince = 0, Bluefruit.Advertising.start((uint16_t)((WINDOW_MS - (now - openedAt)) / 1000));
    } else unseenSince = 0;
    // A pairing under way as the 60 s end, no push yet: its link is not hung up on, for PAIRING_MS more at most, a push that
    // comes over it included.
    if (now - openedAt >= WINDOW_MS && pairTried && !headers && state == Waiting && conn != BLE_CONN_HANDLE_INVALID) pairingOn = true;
    const bool over = now - openedAt >= WINDOW_MS && !(pairingOn && conn != BLE_CONN_HANDLE_INVALID && now - openedAt < WINDOW_MS + PAIRING_MS);
    if (state == Ending && now - endAt >= HANG_UP_MS) close(now);
    else if (state != Off && over) close(now);
    else if (state != Ending && transfer && conn == BLE_CONN_HANDLE_INVALID) close(now); // the phone went mid-push
    if (state == Off && pending >= 0) open(now, (uint8_t)pending);
}

bool header(EpoHeader &h, uint32_t &at)
{
    if (!headerNew) return false;
    headerNew = false;
    h = hdr, at = hdrAt;
    return true;
}

PushShow show(uint32_t now)
{
    // The charge's asks and its end keep the charge's light: the X1 is not in the hand (spec/firmware.md RUL-ask_keeps_charge_light).
    // A window that had a user's cause too keeps its own light to its end.
    if (!(causes & ~CHARGES_OWN)) return errorAt = 0, PushShow::None;
    if (errorAt && now - errorAt < ERROR_MS) return PushShow::Error;
    errorAt = 0;
    if (state == Receiving || state == Telling) return PushShow::Receiving;
    if (state == Waiting && !transfer) return userCause == CAUSE_SWITCH_OFF ? PushShow::Leaving : PushShow::Waiting;
    return PushShow::None;
}

bool on() { return state != Off; }
bool erring(uint32_t now) { return errorAt && now - errorAt < ERROR_MS; }
bool waiting() { return state == Waiting && !headers && conn == BLE_CONN_HANDLE_INVALID && !uxQueueMessagesWaiting(queue); }
const EpoSlots &slots() { return slots_; }
bool forget() { return state == Off && slots_.forget(); }
uint32_t pushes() { return pushCount; }
uint32_t lost() { return lostCount; }

void describe(char *out, size_t n)
{
    snprintf(out, n, "heap free %d now, %d at the last header; RAM for a file: %lu asked, %s; last file in RAM: %d, %lu bytes%s; battery log told from %lu, confirmed to %lu of %lu",
             dbgHeapFree(), heapAtHeader, (unsigned long)ramAsked, ramGot ? "got" : "NOT got", lastKind, (unsigned long)lastGot,
             lastBad ? ", out of order or cut" : "", (unsigned long)sender.from(), (unsigned long)sender.confirmed(), (unsigned long)sender.end());
}

void describePairing(char *out, size_t n)
{
    char names[4][16];
    snprintf(out, n,
             "asked %lu, hung up on %lu, kept %lu, not kept %lu; the last: offered LESC %u, MITM %u, io %u; ended %02X, LESC %u, bonded %u, "
             "levels %X; the link %u.%u; its own file %s, others removed %lu; bond files after it %u, now %u, at the last window %u",
             (unsigned long)pairing.asked, (unsigned long)pairing.hungUp, (unsigned long)pairing.kept, (unsigned long)pairing.dropped,
             pairing.peerLesc, pairing.peerMitm, pairing.peerIo, pairing.status, pairing.lesc, pairing.bonded, pairing.levels,
             pairing.linkMode, pairing.linkLevel, pairing.mineFound ? "found" : "not found", (unsigned long)pairing.removed, pairing.filesAfter,
             started ? bondNames(names, 4) : 0, bondsBeforeN);
}

} // namespace push
