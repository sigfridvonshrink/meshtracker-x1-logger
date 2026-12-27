// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The X1 logger: what it does is in spec/firmware.md, the pins in variant/. Everything testable is in core/.
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <InternalFileSystem.h>
#include <initializer_list>

#include "core/aid.h"
#include "core/baro.h"
#include "core/drive.h"
#include "core/flashepo.h"
#include "core/receiver.h"
#include "core/rtc.h"
#include "core/signals.h"
#include "push.h"
#include "stop.h"
#include "usbready.h"

using namespace x1;

static const char *const VERSION = "2.0.3";

// The clock of the loop and of the push, for every difference of times (push.h, core/signals.h LongClock). millis() is used
// for one thing only, the battery log's seconds.
static LongClock longClock;
uint32_t clockMs()
{
    taskENTER_CRITICAL();
    const uint32_t t = longClock.ms(xTaskGetTickCount());
    taskEXIT_CRITICAL();
    return t;
}
// The same for a time where 0 means none: never 0, and never ahead of the clock, which would read as 49 days ago.
static uint32_t clockMark()
{
    const uint32_t t = clockMs();
    return t ? t : UINT32_MAX;
}

static constexpr uint32_t HOLD_MS = 3000;
static constexpr uint16_t BEST_ERR = 25; // 0.1 m: "best accuracy" (spec/firmware.md RUL-best_accuracy_limit)
static constexpr uint8_t RESUME = 0xA5;  // in GPREGRET2 while logging: a reset by the watchdog goes on logging

// ---------------------------------------------------------------- flash

struct SpiFlash : Flash {
    const SPISettings cfg{8000000, MSBFIRST, SPI_MODE0};
    bool present = false;

    void on()
    {
        digitalWrite(PIN_FLASH_EN, HIGH);
        delay(10);
        SPI.begin();
        command(0xAB); // in case it was left in deep power-down
        delay(1);
        uint8_t id[4] = {0x9F, 0, 0, 0};
        select();
        SPI.transfer(id, 4);
        release();
        present = id[1] == 0xC8 && id[3] == 0x17; // GigaDevice, 64 Mbit
        memcpy(jedec, id + 1, 3);
    }
    void off()
    {
        SPI.end();
        for (uint32_t p : {PIN_SPI_SCK, PIN_SPI_MOSI, PIN_SPI_MISO, PIN_FLASH_CS, PIN_FLASH_WP, PIN_FLASH_HOLD}) nrf_gpio_cfg_default(p);
        digitalWrite(PIN_FLASH_EN, LOW);
    }
    bool read(uint32_t a, void *out, size_t n) override
    {
        if (a + n > FLASH_SECTORS * SECTOR) return false;
        select();
        address(0x03, a);
        memset(out, 0, n);
        SPI.transfer(out, n);
        release();
        return present;
    }
    bool program(uint32_t a, const void *in, size_t n) override
    {
        uint8_t b[PAGE];
        if (!present || n > PAGE || a / PAGE != (a + n - 1) / PAGE) return false;
        command(0x06);
        select();
        address(0x02, a);
        memcpy(b, in, n);
        SPI.transfer(b, n);
        release();
        return ready(10) && read(a, b, n) && !memcmp(b, in, n);
    }
    bool erase(uint32_t a) override
    {
        if (!present) return false;
        command(0x06);
        select();
        address(0x20, a);
        release();
        return ready(600);
    }
    uint8_t jedec[3] = {};

  private:
    void select()
    {
        SPI.beginTransaction(cfg);
        digitalWrite(PIN_FLASH_CS, LOW);
    }
    void release()
    {
        digitalWrite(PIN_FLASH_CS, HIGH);
        SPI.endTransaction();
    }
    void command(uint8_t c)
    {
        select();
        SPI.transfer(c);
        release();
    }
    void address(uint8_t c, uint32_t a)
    {
        uint8_t h[4] = {c, (uint8_t)(a >> 16), (uint8_t)(a >> 8), (uint8_t)a};
        SPI.transfer(h, 4);
    }
    bool ready(uint32_t ms)
    {
        const uint32_t t = clockMs();
        uint8_t s[2];
        do {
            s[0] = 0x05, s[1] = 0;
            select();
            SPI.transfer(s, 2);
            release();
            if (!(s[1] & 1)) return true;
            if (ms > 50) delay(2);
        } while (clockMs() - t <= ms);
        return false;
    }
};

static SpiFlash flash;
// The track page being built, in RAM that the start does not clear (x1_logger.ld, .noinit): a restart of the controller
// (the watchdog, a hang) writes it instead of losing it (tracklog.h).
static PageRescue pageRescue __attribute__((section(".noinit")));
static TrackLog tracks(flash, &pageRescue);
static bool pageRescued = false;
static BatteryLog battLog(flash);
static Drive drive(tracks, battLog, VERSION);

// The logs are shared by the loop, which writes, and the drive's task, which reads.
static SemaphoreHandle_t lock;
struct Locked {
    Locked() { xSemaphoreTake(lock, portMAX_DELAY); }
    ~Locked() { xSemaphoreGive(lock); }
};

// ---------------------------------------------------------------- the USB drive

// The USB task's stack is too small to make up sectors on, so a task of its own does it.
static Adafruit_USBD_MSC msc;
static SemaphoreHandle_t driveAsk, driveDone;
static struct {
    uint32_t lba;
    uint8_t *buf;
    uint32_t n;
} ask;

static void driveTask(void *)
{
    for (;;) {
        xSemaphoreTake(driveAsk, portMAX_DELAY);
        {
            Locked l;
            for (uint32_t i = 0; i < ask.n / 512; i++) drive.read(ask.lba + i, ask.buf + 512 * i);
        }
        xSemaphoreGive(driveDone);
    }
}

static int32_t onRead(uint32_t lba, void *buf, uint32_t n)
{
    ask = {lba, (uint8_t *)buf, n};
    xSemaphoreGive(driveAsk);
    xSemaphoreTake(driveDone, portMAX_DELAY);
    return (int32_t)n;
}
static int32_t onWrite(uint32_t, uint8_t *, uint32_t) { return -1; }
static void onFlush() {}
static bool onWritable() { return false; }

// What goes to the computer over the serial port. The core's Serial.write() waits without end for a computer that holds the
// port open and does not read, until the watchdog resets the X1: here only what its buffer takes is given to it, and one
// turn of the loop waits at most WAIT_MS in all for the computer to read on; what then finds no room is dropped.
class UsbOut : public Print
{
  public:
    static constexpr uint32_t WAIT_MS = 1000;
    using Print::write;
    void turn() { waited_ = 0; } // once each turn of the loop
    void flush() { Serial.flush(); }
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t *b, size_t n) override
    {
        size_t done = 0;
        while (done < n && Serial.dtr()) {
            const size_t room = (size_t)Serial.availableForWrite();
            if (room) {
                done += Serial.write(b + done, room < n - done ? room : n - done), stuck_ = false;
                continue;
            }
            if (stuck_ || waited_ >= WAIT_MS) {
                stuck_ = true; // nothing waits again until the computer has read something
                break;
            }
            Serial.flush();
            delay(1), waited_++;
        }
        return done;
    }
    // The core's own sends what lies behind its 256 bytes when a line is longer: here such a line is cut.
    __attribute__((format(printf, 2, 3))) size_t printf(const char *format, ...)
    {
        char b[512];
        va_list ap;
        va_start(ap, format);
        const int n = vsnprintf(b, sizeof b, format, ap);
        va_end(ap);
        return n > 0 ? write((const uint8_t *)b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1) : 0;
    }

  private:
    uint32_t waited_ = 0;
    bool stuck_ = false;
};
static UsbOut usb;

static constexpr char STOP_FILE[] = "/x1stop"; // the last restart by the watchdog (stop.h)

static bool vbus() { return NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk; }

static uint32_t driveHiddenMs = 0; // the drive taken away for 5 s, to be read anew: a computer reads its names once
static bool logging = false, plugged = false;
static void writeFailed();

static void showDrive()
{
    driveHiddenMs = 0; // shown: the 5 s, if they still ran, have nothing left to show
    Locked l;
    if (!drive.snapshot() && logging) writeFailed(); // the page in RAM was lost (RUL-written_then_compared)
    msc.setUnitReady(true);
}

static void usbBegin()
{
    const bool cable = vbus(); // then the computer may already know the X1 without its drive: shown anew
    if (cable) TinyUSBDevice.detach();
    msc.setID("Seeed", "X1 LOGGER", VERSION);
    msc.setCapacity(Drive::sectors(), 512);
    msc.setReadWriteCallback(onRead, onWrite, onFlush);
    msc.setWritableCallback(onWritable);
    msc.setUnitReady(false);
    msc.begin();
    delay(10);
    if (cable) TinyUSBDevice.attach();
}

// ---------------------------------------------------------------- the radio: asleep, always

static bool radioAsleep = false;

static void radioSleep()
{
    digitalWrite(PIN_RADIO_NSS, HIGH);
    pinMode(PIN_RADIO_NSS, OUTPUT);
    pinMode(PIN_RADIO_SCK, OUTPUT);
    pinMode(PIN_RADIO_MOSI, OUTPUT);
    digitalWrite(PIN_RADIO_SCK, LOW);
    digitalWrite(PIN_RADIO_MOSI, LOW);
    pinMode(PIN_RADIO_BUSY, INPUT);
    digitalWrite(PIN_RADIO_RESET, LOW);
    pinMode(PIN_RADIO_RESET, OUTPUT);
    delay(2);
    digitalWrite(PIN_RADIO_RESET, HIGH);
    const uint32_t t = clockMs();
    while (digitalRead(PIN_RADIO_BUSY) && clockMs() - t < 500) delay(1);
    const bool woke = !digitalRead(PIN_RADIO_BUSY);
    static const uint8_t cmd[] = {0x01, 0x27, 0, 0, 0, 0, 0}; // SetSleep: no clock, nothing kept, no wake-up
    digitalWrite(PIN_RADIO_NSS, LOW);
    delayMicroseconds(10);
    shiftOut(PIN_RADIO_MOSI, PIN_RADIO_SCK, MSBFIRST, cmd[0]);
    for (size_t i = 1; i < sizeof cmd; i++) shiftOut(PIN_RADIO_MOSI, PIN_RADIO_SCK, MSBFIRST, cmd[i]);
    delayMicroseconds(10);
    digitalWrite(PIN_RADIO_NSS, HIGH);
    delay(5);
    radioAsleep = woke && digitalRead(PIN_RADIO_BUSY); // asleep, it holds BUSY high
}

// ---------------------------------------------------------------- the GNSS

static NmeaIn nmea;
static BinIn bin;      // the receiver's binary acknowledgements, taken out of its NMEA (core/flashepo.h)
static FlashEpo fepo;  // the set held, into the receiver's flash (spec/firmware.md RUL-set_into_receiver_flash)
static uint8_t navSaved = 255; // $PAIR511's answer at the last switch-off: 0 saved; 254 none; 255 not asked


struct Gnss {
    bool on = false;
    // No reset pulse at start: on the X1 it clears the receiver's backup memory (docs/hardware.md, Backup mode).
    static constexpr bool resetAtStart = false;
    Receiver rx;
    OwnClock clock;    // the X1's clock from the receiver's own (RUL-clock_from_receiver_before_fix)
    ColdStart cold;    // whether it kept its backup memory, told by that clock (RUL-lost_memory_told_by_rmc)
    bool cut = false;     // its backup supply cut since the last start: cold for certain
    bool helpDue = false; // cold: the RTC's time and the 6-hour set still to be given (RUL-help_gives_time, RUL-help_gives_orbits)

    void wake()
    {
        digitalWrite(PIN_GPS_WAKE, HIGH);
        delay(3);
        digitalWrite(PIN_GPS_WAKE, LOW);
    }
    void start()
    {
        nmea.restart(); // a second still collected from before would come out as this start's first fix
        digitalWrite(PIN_GPS_VRTC, HIGH);
        digitalWrite(PIN_GPS_SLEEP, HIGH);
        digitalWrite(PIN_GPS_WAKE, LOW);
        digitalWrite(PIN_GPS_EN, HIGH);
        delay(50);
        if (resetAtStart) {
            digitalWrite(PIN_GPS_RESET, HIGH);
            delay(100); // Quectel's LC86G hardware design, 3.3.3: at least 100 ms to leave Backup mode
            digitalWrite(PIN_GPS_RESET, LOW);
        }
        delay(50);
        wake(); // after the reset, never before it: the reset puts the receiver to sleep
        delay(50);
        Serial1.begin(115200);
        on = true;
        bin.reset();
        rx.started(clockMs(), nmea);
        clock.started(nmea);
        cold.started(nmea);
        helpDue = cut, cut = false;
        if (helpDue) cold.given(); // known already
    }
    // The receiver has been given the time in this start, by the phone or from the RTC.
    void timeGiven() { clock.given(), cold.given(), helpDue = false; }
    // A fix has come in this start: it has its time and its orbits, and needs no help (RUL-help_dropped).
    void fixed() { cold.given(), helpDue = false; }
    // keepBackup: only the receiver's clock and memory stay powered (its backup mode, ~13 µA by Quectel).
    void stop(bool keepBackup = false)
    {
        Serial1.end();
        nrf_gpio_cfg_default(PIN_SERIAL1_RX);
        nrf_gpio_cfg_default(PIN_SERIAL1_TX);
        digitalWrite(PIN_GPS_EN, LOW);
        if (!keepBackup) digitalWrite(PIN_GPS_VRTC, LOW), digitalWrite(PIN_GPS_SLEEP, LOW), cut = true; // kept: both high, as Meshtastic keeps them
        on = false;
    }
    void send(const char *body)
    {
        char b[224]; // a $PAIR471 with its 18 words is ~190: a body too long for it is not sent at all
        const size_t n = nmeaCommand(body, b, sizeof b);
        Serial1.write((const uint8_t *)b, n);
    }
    // Switched off: Backup mode the documented way (Quectel's LC86G hardware design, 3.3.3, the first way, 13 µA) —
    // $PAIR650,0, then the main supply off with the backup supply kept; start() brings it back, without a reset.
    void backup()
    {
        send("$PAIR650,0");
        Serial1.flush();
        delay(1000);
        stop(true);
    }
    void poll()
    {
        switch (rx.poll(clockMs(), nmea)) {
        case Receiver::Act::Send: return send(rx.command);
        case Receiver::Act::Wake: return wake();
        case Receiver::Act::Restart:
            stop();
            delay(200);
            return start();
        default: return;
        }
    }
};
static Gnss gnss;

// ---------------------------------------------------------------- the RTC chip
//
// An Epson RX8900 (docs/hardware.md, The hardware): powered by P0.09 from setup() on and never cut, so it keeps UTC
// through switch-offs (spec/firmware.md RUL-holds_utc, RUL-rtc_powered_by_p009). Spoken to by hand, open-drain, on its own bus (P0.26, P0.27) — a line
// pulled low or let go, never driven high — as Epson's manual gives it (../reference/
// epson_rx8900_application_manual_etm45e-11.pdf). Its /INT, P0.31, under the controller's pull-up: low at the morning
// start's alarm until its flag is cleared, and a wake from the deepest sleep (RUL-morning_start_in_flash, RUL-alarm_wakes_deepest_sleep).
static constexpr uint32_t RTC_SDA = 26, RTC_SCL = 27, RTC_OUT = 31;
static bool rtcOk = false;     // the chip answers and vouches for its time (VLF clear)
static bool rtcSetOn = false;  // set from a fix since this switch-on (RUL-clock_from_first_fix)
static bool rtcSetOwn = false; // set from the receiver's own clock since this switch-on
static uint16_t rtcSetDay = 0; // the UTC day it was set on, days since 2000
static uint32_t rtcSeen = 0, rtcSeenMs = 0; // its time as last read or set, Unix seconds (0: never), and when
static uint32_t morningAt = 0; // the next morning start in its alarm, Unix seconds; 0: none

static void odLine(uint32_t pin, bool low)
{
    nrf_gpio_pin_clear(pin);
    if (low) nrf_gpio_cfg(pin, NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_CONNECT, NRF_GPIO_PIN_NOPULL, NRF_GPIO_PIN_S0D1, NRF_GPIO_PIN_NOSENSE);
    else nrf_gpio_cfg_input(pin, NRF_GPIO_PIN_NOPULL);
    delayMicroseconds(5); // ~100 kHz
}
static void sclRelease()
{
    odLine(RTC_SCL, false);
    for (int i = 0; i < 100 && !nrf_gpio_pin_read(RTC_SCL); i++) delayMicroseconds(5); // a stretched clock, if any
}
static void i2cStart() { odLine(RTC_SDA, false), sclRelease(), odLine(RTC_SDA, true), odLine(RTC_SCL, true); }
static void i2cStop() { odLine(RTC_SDA, true), sclRelease(), odLine(RTC_SDA, false); }
static bool i2cWrite(uint8_t b)
{
    for (int i = 7; i >= 0; i--) odLine(RTC_SDA, (b >> i & 1) == 0), sclRelease(), odLine(RTC_SCL, true);
    odLine(RTC_SDA, false), sclRelease();
    const bool ack = nrf_gpio_pin_read(RTC_SDA) == 0;
    odLine(RTC_SCL, true);
    return ack;
}
static uint8_t i2cRead(bool ack)
{
    uint8_t v = 0;
    odLine(RTC_SDA, false);
    for (int i = 0; i < 8; i++) sclRelease(), v = (uint8_t)(v << 1 | nrf_gpio_pin_read(RTC_SDA)), odLine(RTC_SCL, true);
    odLine(RTC_SDA, ack), sclRelease(), odLine(RTC_SCL, true), odLine(RTC_SDA, false);
    return v;
}
static bool rtcWrite(uint8_t reg, const uint8_t *d, size_t n)
{
    i2cStart();
    bool ok = i2cWrite(RTC_ADDRESS << 1) && i2cWrite(reg);
    for (size_t i = 0; ok && i < n; i++) ok = i2cWrite(d[i]);
    i2cStop();
    nrf_gpio_cfg_default(RTC_SDA), nrf_gpio_cfg_default(RTC_SCL);
    return ok;
}
static bool rtcRead(uint8_t reg, uint8_t *d, size_t n)
{
    i2cStart();
    bool ok = i2cWrite(RTC_ADDRESS << 1) && i2cWrite(reg);
    if (ok) {
        i2cStart(); // repeated start
        ok = i2cWrite(RTC_ADDRESS << 1 | 1);
        for (size_t i = 0; ok && i < n; i++) d[i] = i2cRead(i + 1 < n);
    }
    i2cStop();
    nrf_gpio_cfg_default(RTC_SDA), nrf_gpio_cfg_default(RTC_SCL);
    return ok;
}
static bool rtcNow(uint32_t &unix)
{
    uint8_t r[7];
    if (!rtcOk || !rtcRead(0x00, r, sizeof r) || !rtcUnixFrom(r, unix)) return false;
    rtcSeen = unix, rtcSeenMs = clockMs();
    return true;
}
// Whether the clock is more than `s` seconds from this time: reckoned from its last reading (the battery log's, 10 s old
// at most while logging), so that asking at every fix costs no reading. Not known: no.
static bool rtcOff(uint32_t unix, uint32_t s)
{
    const uint32_t now = rtcSeen + (clockMs() - rtcSeenMs) / 1000;
    return rtcSeen && (now > unix ? now - unix : unix - now) > s;
}
// At every start of the controller: the chip powered (at once if it was, after a switch-off), /INT under the pull-up.
static void rtcBegin()
{
    if (!(nrf_gpio_pin_out_read(PIN_RTC_EN) && (NRF_P0->PIN_CNF[PIN_RTC_EN] & GPIO_PIN_CNF_DIR_Msk))) {
        nrf_gpio_pin_set(PIN_RTC_EN), nrf_gpio_cfg_output(PIN_RTC_EN);
        delay(50);
    }
    nrf_gpio_cfg_input(RTC_OUT, NRF_GPIO_PIN_PULLUP);
    uint8_t f = RTC_VLF;
    rtcOk = rtcRead(RTC_FLAGS, &f, 1) && !(f & RTC_VLF);
}
static bool morningDue() { return nrf_gpio_pin_read(RTC_OUT) == 0; }

// The bootloader puts every pin back to its reset state before it starts the program (Adafruit's board_teardown()),
// P0.09 with them, and the board drains the RTC at once: every start of the controller, a wake included, loses its time
// and alarm (docs/hardware.md, The hardware; powering it at the program's first instruction does not save it). The
// alarm's wake is told by the pins' latch, which the bootloader leaves alone; the clock is set again from the receiver's
// own as it starts (RUL-clock_from_receiver_before_fix).
static uint32_t bootLatch = 0; // the pins whose wake condition was met, as setup() found them: P0.31's is the alarm's
// Every register as after a power-up (the manual's §8.1): the time, the alarm off, the flags cleared. morningArm() next.
// Every setting dates the battery log too (RUL-log_anchor_line). False: the chip did not take it; the log is dated all the same, once
// for a run of refusals, since a fix tries again every second.
static bool rtcSet(uint32_t unix)
{
    static bool refused = false;
    uint8_t r[16];
    rtcInitRegs(unix, r);
    const bool ok = rtcWrite(0x00, r, sizeof r);
    if (ok) rtcOk = true, morningAt = 0, rtcSeen = unix, rtcSeenMs = clockMs();
    if (ok || !refused) {
        Locked l;
        battLog.anchor(millis() / 1000, unix);
    }
    refused = !ok;
    return ok;
}
// The next morning start into the alarm, or none (RUL-one_alarm_the_next_start, RUL-no_alarm_after_last_day, RUL-alarm_moved_before_flag): the alarm moved first, then its flag cleared — cleared while
// the alarm's minute still matched, the flag comes back.
static void morningArm()
{
    uint32_t now = 0;
    const uint32_t next = rtcNow(now) ? nextMorningStart(push::morning(), now) : 0;
    uint8_t ctrl = RTC_CSEL0;
    if (next) {
        uint8_t a[3];
        rtcAlarmRegs(next, a);
        const uint8_t ext = RTC_TSEL1 | RTC_WADA;
        if (!rtcWrite(RTC_ALARM, a, sizeof a) || !rtcWrite(RTC_EXT, &ext, 1)) return;
        ctrl |= RTC_AIE;
    }
    uint8_t f;
    if (rtcRead(RTC_FLAGS, &f, 1)) f = (uint8_t)(f & ~RTC_AF), rtcWrite(RTC_FLAGS, &f, 1);
    rtcWrite(RTC_CONTROL, &ctrl, 1);
    morningAt = next;
}
// From a fix: at the switch-on's first with a date, at each new UTC day, and whenever the clock is more than 5 s from it
// (RUL-clock_from_first_fix, RUL-clock_set_each_utc_day, RUL-clock_set_when_5_s_off) — for 2 s on: the fixes that waited in the serial buffer while the loop was held up are old, and come at once.
static void rtcFromFix(const Fix &f, bool always = false)
{
    static uint32_t offMs = 0; // since when it is off; 0: it is not
    if (f.day < daysFromDate(2026, 1, 1)) return;
    const uint32_t unix = UNIX_2000 + f.day * 86400u + f.sod;
    if (!rtcOff(unix, 5)) offMs = 0;
    else if (!offMs) offMs = clockMark();
    if (!always && rtcSetOn && f.day == rtcSetDay && !(offMs && clockMs() - offMs >= 2000)) return;
    if (!rtcSet(unix)) return; // tried again at the next fix
    rtcSetOn = true, rtcSetDay = f.day, offMs = 0;
    morningArm();
}
// From the receiver's own clock, at each of its starts before any fix (RUL-clock_from_receiver_before_fix): the fix sets it again.
static void rtcFromReceiver()
{
    uint16_t day;
    uint32_t sod;
    if (!gnss.clock.take(nmea, rtcSetOn, day, sod)) return;
    if (!rtcSet(UNIX_2000 + day * 86400u + sod)) return gnss.clock.started(nmea); // tried again at its next sentence
    rtcSetOwn = true;
    morningArm();
}
static void utcText(uint32_t unix, char *out, size_t n)
{
    int y, m, d;
    const uint32_t t = unix - UNIX_2000, sod = t % 86400;
    dateFromDays((uint16_t)(t / 86400), y, m, d);
    snprintf(out, n, "%04d-%02d-%02d %02lu:%02lu:%02lu UTC", y, m, d, sod / 3600, sod / 60 % 60, sod % 60);
}

// ---------------------------------------------------------------- the barometer
//
// Read once a second, beside each fix, while logging (spec/firmware.md RUL-barometer_once_a_second, RUL-pressure_of_that_second). Idle otherwise.
static uint8_t baroAddr = 0; // 0: not found
static bool baroOn = false;
static uint32_t baroSince = 0;
static BaroCal baroCal;

static bool baroWrite(uint8_t reg, uint8_t v)
{
    Wire.beginTransmission(baroAddr);
    Wire.write(reg);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

static bool baroRead(uint8_t reg, uint8_t *out, uint8_t n)
{
    Wire.beginTransmission(baroAddr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(baroAddr, n) != n) return false;
    for (uint8_t i = 0; i < n; i++) out[i] = (uint8_t)Wire.read();
    return true;
}

// Found, and its constants read: they are ready once it has started (MEAS_CFG bits 7 and 6).
static void baroFind()
{
    uint8_t id = 0, st = 0, c[21];
    for (uint8_t a : {0x77, 0x76}) {
        baroAddr = a;
        if (baroRead(0x0D, &id, 1) && id == 0x11) break;
        baroAddr = 0;
    }
    if (!baroAddr) return;
    for (int i = 0; i < 50 && (!baroRead(0x08, &st, 1) || (st & 0xC0) != 0xC0); i++) delay(2);
    if ((st & 0xC0) != 0xC0 || !baroRead(0x10, c, sizeof c)) {
        baroAddr = 0;
        return;
    }
    baroCal.parse(c);
}

static void baroMeasure(bool on)
{
    if (!baroAddr || on == baroOn) return;
    if (on) baroWrite(0x06, BARO_PRS_CFG), baroWrite(0x07, BARO_TMP_CFG), baroWrite(0x09, BARO_CFG_REG);
    baroOn = baroWrite(0x08, on ? BARO_MEAS_CONTINUOUS : BARO_MEAS_IDLE) && on;
    baroSince = clockMs();
}

// The latest reading into a fix; none in the first 2 s, before the first result.
static void baroInto(Fix &f)
{
    uint8_t b[6];
    f.pres = 0;
    if (!baroOn || clockMs() - baroSince < 2000 || !baroRead(0x00, b, 6)) return;
    f.pres = presUnits(baroCal.pascal(baroRaw(b), baroRaw(b + 3)));
}

static int16_t baroTemp() // 0.1 °C, for the battery log
{
    uint8_t b[3];
    if (!baroOn || clockMs() - baroSince < 2000 || !baroRead(0x03, b, 3)) return NO_TEMP;
    return tempUnits(baroCal.celsius(baroRaw(b)));
}

// ---------------------------------------------------------------- light, vibration, sound

static void light(Light l, bool fading)
{
    static bool pwm = false;
    if (fading != pwm) {
        if (fading) {
            HwPWM0.takeOwnership(0x5831);
            HwPWM0.setResolution(8);
            HwPWM0.addPin(PIN_LED_R);
            HwPWM0.begin();
        } else {
            HwPWM0.stop();
            HwPWM0.removePin(PIN_LED_R);
            HwPWM0.releaseOwnership(0x5831);
            pinMode(PIN_LED_R, OUTPUT);
        }
        pwm = fading;
    }
    if (pwm) HwPWM0.writePin(PIN_LED_R, l.r);
    else digitalWrite(PIN_LED_R, l.r > 127);
    digitalWrite(PIN_LED_G, l.g > 127);
    digitalWrite(PIN_LED_B, l.b > 127);
}

static void haptic(uint8_t reg, uint8_t v)
{
    Wire.beginTransmission(0x5A);
    Wire.write(reg);
    Wire.write(v);
    Wire.endTransmission();
}

static void hapticPower() { digitalWrite(PIN_HAPTIC_EN, HIGH); } // 10 ms before hapticReady()
static void hapticReady()
{
    haptic(0x01, 0x00); // awake
    haptic(0x1A, 0xB6); // a linear motor, as Meshtastic sets it on this board
    haptic(0x02, 0);
    haptic(0x01, 0x05); // the strength follows register 2
}
static void hapticRun(bool on) { haptic(0x02, on ? 0x7F : 0); }
static void hapticOff()
{
    haptic(0x01, 0x40); // standby
    digitalWrite(PIN_HAPTIC_EN, LOW);
}

// The nag's beeps (RUL-beeps_hold_nothing_up), beside everything else: the loop goes on, and a click among them is seen. The instants are
// core/signals.h's; a tone ends by itself.
static NagSound nagSound;

static void pollNagSound()
{
    switch (nagSound.poll(clockMs())) {
    case NagSound::Act::Beep: return tone(PIN_BUZZER, 2700, NagSound::BEEP_MS);
    case NagSound::Act::BeepsOver: return noTone(PIN_BUZZER);
    default: return;
    }
}

// Cut short: by a vibration that answers a hold, a switch-on, the unplugging.
static void quietNag()
{
    if (!nagSound.busy()) return;
    noTone(PIN_BUZZER);
    nagSound.stop();
}

static void vibrate(const uint16_t *ms) // holds everything up while it lasts
{
    if (!*ms) return;
    quietNag();
    hapticPower();
    delay(10);
    hapticReady();
    for (; *ms; ms++) {
        hapticRun(true);
        delay(*ms);
        hapticRun(false);
        delay(250);
    }
    hapticOff();
}

// ---------------------------------------------------------------- state

static bool writeError = false, batteryLow = false;
static uint32_t writeErrorMs = 0; // the last page not taken
static constexpr uint32_t WRITE_ERROR_MS = 10000; // the write error held so long at least, to be seen and heard (RUL-write_error_shows_10_s)
static void writeFailed() { writeError = true, writeErrorMs = clockMs(); }
static Settled settled; // the battery's readings off the cable, for its log
static uint32_t lastFixMs = 0, pluggedMs = 0, unpluggedMs = 0, chargeShowMs = 0, emptyCount = 0;
static uint32_t notChargingMs = 0;
static uint16_t lastErr = ERR_UNKNOWN;
static int mv = 0;
static bool chargerBusy = false;
static Indicator indicator;
static BestVote bestVote;
// The charge (spec/firmware.md RUL-charge_on_the_cable, RUL-nag_until_unplugging, RUL-asks_before_a_noise, RUL-before_plug_first_that_applies, RUL-gain_added_to_cycles): the nag and its leave, the place on the charging
// curve (RUL-curve_walked_by_clock), the cycles.
static ChargeNag nag;
static ChargeCount count;
static Cycles cycles;
static int batteryMv = 0;           // the last reading on battery, and when (0: none since the start)
static uint32_t batteryMs = 0;
static bool mvOnCable = false;      // mv was read on the cable: after an unplugging still, until the first reading off it
static bool lastFromNow = false;    // the last charge ended since this start: its unplugging's time is known
static uint32_t lastUnpluggedMs = 0;
static uint8_t chargeAtSwitchOn = 255; // read at the last switch-on before the receiver started (RUL-switch_on_charge_at_rest); RAM only
// The table as kept in the controller's flash (RUL-table_kept_in_flash); the one in use is chargeTable.
static ChargeTable keptTable;
static uint16_t keptTableDay = 0;
static ChargeCurve keptCurve; // likewise (RUL-curve_kept_in_flash); the one in use is chargeCurve
static uint16_t keptCurveDay = 0;
static bool fullTold = false;     // this charge's end told to the phone (RUL-full_opens_window)

static bool pressed() { return digitalRead(PIN_BUTTON1) == HIGH; }
static bool chargeFull() { return plugged && !chargerBusy && mv > 4250; }

static int measure()
{
    digitalWrite(PIN_BAT_ADC_EN, HIGH);
    delay(10);
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++) sum += analogRead(PIN_BAT);
    digitalWrite(PIN_BAT_ADC_EN, LOW);
    return (int)(sum * 6000 / 16 / 4096); // 3.0 V reference, 12 bits, half the voltage
}

// The charge in force: on the cable the count, also in the minute after the unplugging that has no reading yet: the charge
// told and shown is then the unplugging's own (RUL-charge_on_the_cable, RUL-charge_until_first_reading, RUL-unplugging_tells_result).
static uint8_t percent() { return mvOnCable ? count.percent() : percentOf(mv); }

static Situation situation()
{
    return {logging, plugged, chargeFull() || (plugged && nag.fullSeen()), writeError, batteryLow, lastFixMs && clockMs() - lastFixMs <= 3500, bestVote.best(),
            plugged && nag.red(chargeFull())};
}

// The cycles and the last charge (RUL-cycles_one_small_file, RUL-cycles_written_at_charge_end), in the controller's flash: one small file, rewritten whole, and
// only at the end of a charge that counted.
static const char *const CYCLES_FILE = "/x1cycles";

static void loadCycles()
{
    uint8_t b[CYCLES_BYTES];
    if (const size_t n = push::readWhole(CYCLES_FILE, b, sizeof b)) cycles.read(b, n);
}

static bool saveCycles()
{
    uint8_t b[CYCLES_BYTES];
    cycles.write(b);
    return push::writeWhole(CYCLES_FILE, b, sizeof b); // not taken: the file before stays whole, and this charge is known in RAM only
}

// A charge's result complete, a minute after the unplugging or at the plug before that: written only when counted (RUL-charge_result_complete, RUL-charge_result_replugged, RUL-cycles_written_at_charge_end).
static void chargeEnded(const ChargeRecord &r)
{
    if (cycles.add(r)) saveCycles();
}

// The cycles as they are told: with the last charge as counted, while its result waits for the reading a minute after.
static Cycles cyclesTold()
{
    Cycles c = cycles;
    if (count.resting()) c.add(count.result());
    return c;
}

static void onBattery() { batteryMv = mv, batteryMs = clockMark(), mvOnCable = false; } // a reading off the cable: the charge before a plug

// The app's table (RUL-table_kept_in_flash), beside the cycles: the day it was written, then the app's message as it came.
static const char *const TABLE_FILE = "/x1table";

static void loadTable()
{
    uint8_t b[2 + ChargeTable::BYTES_MAX];
    const size_t n = push::readWhole(TABLE_FILE, b, sizeof b);
    if (n > 2 && keptTable.take(b + 2, n - 2)) chargeTable = keptTable, keptTableDay = (uint16_t)(b[0] | b[1] << 8);
}

// A table from the phone: in use at once, written only when it is worth it.
static bool tableTaken(const uint8_t *m, size_t n, uint32_t utc)
{
    ChargeTable t;
    if (!t.take(m, n)) return false;
    {
        Locked l; // the drive's task reads it
        chargeTable = t;
    }
    const uint16_t day = (uint16_t)((utc - UNIX_2000) / 86400);
    if (!ChargeTable::worthKeeping(keptTable, keptTableDay, t, day)) return true;
    uint8_t b[2 + ChargeTable::BYTES_MAX] = {(uint8_t)day, (uint8_t)(day >> 8)};
    memcpy(b + 2, m, n);
    if (push::writeWhole(TABLE_FILE, b, n + 2)) keptTable = t, keptTableDay = day; // not kept: in use until the switch-off, then the app sends it again
    return true;
}

// The app's charging curve (RUL-curve_kept_in_flash), beside the table and kept as it is.
static const char *const CURVE_FILE = "/x1curve";

static void loadCurve()
{
    uint8_t b[2 + ChargeCurve::BYTES];
    const size_t n = push::readWhole(CURVE_FILE, b, sizeof b);
    if (n > 2 && keptCurve.take(b + 2, n - 2)) chargeCurve = keptCurve, keptCurveDay = (uint16_t)(b[0] | b[1] << 8);
}

// A curve from the phone: in use at once, written when it differs from the kept one, at most once a day.
static bool curveTaken(const uint8_t *m, size_t n, uint32_t utc)
{
    if (!chargeCurve.take(m, n)) return false;
    const uint16_t day = (uint16_t)((utc - UNIX_2000) / 86400);
    if (!ChargeCurve::worthKeeping(keptCurve, keptCurveDay, chargeCurve, day)) return true;
    uint8_t b[2 + ChargeCurve::BYTES] = {(uint8_t)day, (uint8_t)(day >> 8)};
    memcpy(b + 2, m, n);
    if (push::writeWhole(CURVE_FILE, b, n + 2)) keptCurve = chargeCurve, keptCurveDay = day; // not kept: in use until the switch-off, then the app sends it again
    return true;
}

// The battery's log (RUL-log_of_the_cells_life, CON-log_no_temperature_charging): a reading as the X1 stands now, no temperature on the cable; `always`: a line, due or not.
static void logBattery(int v, bool always = false, bool rest = false)
{
    Reading r;
    r.mv = (uint16_t)v, r.logger = logging, r.plugged = plugged, r.charging = plugged && chargerBusy, r.rest = rest;
    if (logging && !plugged) r.temp = baroTemp();
    uint32_t utc = 0;
    if (!rtcNow(utc)) utc = 0;
    Locked l;
    // The log's seconds are millis()': they begin again at 0 after 48.5 days, just as a boot's seconds run out, and the log
    // then begins a new boot (BatteryLog::begin).
    if (always) battLog.keep(millis() / 1000, r, utc);
    else battLog.sample(millis() / 1000, r, utc);
}

// The battery as the phone's push tells it (spec/app.md RUL-msg_81_battery, RUL-msg_81_charge), renewed every second.
static void tellBattery()
{
    const uint8_t flags = (uint8_t)((plugged ? BATT_PLUGGED : 0) | (plugged && chargerBusy ? BATT_CHARGING : 0) | (mvOnCable && count.estimate() ? 0 : BATT_KNOWN) |
                                    (chargeTable.measured() ? BATT_TABLE : 0) | (logging ? BATT_LOGGER : 0) |
                                    (chargeFull() ? BATT_FULL : 0));
    push::battery((uint16_t)mv, percent(), flags, chargeTable.drain());
    // The charge: this one's while plugged; after, the last one's, until the next plug (RUL-last_charge_fields, RUL-last_charge_every_push).
    ChargeTell c;
    const Cycles all = cyclesTold();
    const ChargeRecord &r = all.last();
    c.rate = (uint16_t)(chargeCurve.seconds(80) / 80), c.cycles = all.cycles();
    c.flags = (uint8_t)(chargeCurve.own() ? TELL_CURVE_OWN : 0);
    if (plugged) {
        const uint32_t on = (clockMs() - pluggedMs) / 60000;
        c.before = count.before().percent(), c.minutes = (uint16_t)(on < 65535 ? on : 65535);
        c.flags |= (uint8_t)((count.before().estimate ? TELL_BEFORE_ESTIMATE : 0) | (nag.aloud() ? TELL_ALOUD : 0) | (nag.nagOff() ? TELL_NAG_OFF : 0));
    } else if (all.hasLast()) {
        c.before = r.before, c.minutes = r.minutes, c.lastEnd = r.after, c.lastPast80 = r.past80;
        c.flags |= (uint8_t)((r.beforeEstimate ? TELL_BEFORE_ESTIMATE : 0) | (r.afterEstimate ? TELL_END_ESTIMATE : 0) | (r.nagOff ? TELL_NAG_OFF : 0) |
                             (r.counted ? TELL_COUNTED : 0));
        const uint32_t since = (clockMs() - lastUnpluggedMs) / 60000;
        c.sinceUnplug = lastFromNow ? (uint16_t)(since < 65534 ? since : 65534) : 65535; // read from the file: older than this start
    }
    c.atSwitchOn = chargeAtSwitchOn;
    push::charge(c);
}

static void watchdogStart()
{
    if (NRF_WDT->RUNSTATUS) return;
    NRF_WDT->CONFIG = WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos;
    NRF_WDT->CRV = 60 * 32768;
    NRF_WDT->RREN = 1;
    NRF_WDT->TASKS_START = 1;
}

// GPREGRET and GPREGRET2 (0, 1): through the SoftDevice once Bluetooth has started it, which guards them then.
static void setRetained(uint32_t id, uint8_t v)
{
    uint8_t sd = 0;
    sd_softdevice_is_enabled(&sd);
    if (sd) sd_power_gpregret_clr(id, 0xFFFFFFFF), sd_power_gpregret_set(id, v);
    else if (id) NRF_POWER->GPREGRET2 = v;
    else NRF_POWER->GPREGRET = v;
}

static HostAid aid; // what a push gives the receiver (core/aid.h)
static TimeAsk timeAsk;          // the receiver woken for its time alone (spec/firmware.md RUL-receiver_woken_for_time)
static bool onThisStart = false; // switched on since the controller started
static uint32_t lastOffS = 0;     // the last switch-off, in the controller's seconds; 0: none since it started

static void switchOn(bool resumed, bool byMorning = false)
{
    quietNag();
    // The charge once before the receiver starts, the nearest to rest the X1 gives: told at every push of this run
    // beside the switch-off's, for what was lost while off (RUL-switch_on_charge_at_rest, RUL-switch_on_charge_on_cable, RUL-switch_on_charge_told). On the cable it is the count.
    if (!plugged) mv = measure(), onBattery();
    if (!plugged && mv < MV_EMPTY) return vibrate(kVibrateNo);
    const bool atRest = !timeAsk.busy(); // the receiver awake for its time: no reading at rest (RUL-switch_on_charge_at_rest)
    chargeAtSwitchOn = atRest ? percent() : 255;
    settled.restart();
    // Before the receiver starts, and as it does, a line each (RUL-log_lines_switch_on): the logging's hours count from here. The second is
    // the logger's change of state.
    if (atRest) logBattery(mv, true);
    logging = onThisStart = true;
    logBattery(mv);
    lastFixMs = 0;
    rtcSetOn = rtcSetOwn = false;
    writeError = false;
    if (!flash.present) writeFailed();
    setRetained(1, RESUME);
    if (timeAsk.busy()) gnss.backup(), delay(200);
    timeAsk.end();
    gnss.start();
    fepo.arm(clockMs()); // once the receiver is set up and the push's window is over
    baroMeasure(true);
    if (!resumed) vibrate(kVibrateOn), push::open(clockMs(), byMorning ? CAUSE_MORNING : CAUSE_BUTTON); // the phone's push: at every switch-on (RUL-window_at_switch_on)
}


static void store(Fix f)
{
    baroInto(f);
    rtcFromFix(f);
    gnss.fixed();
    Locked l;
    // Always with its error: what a file carries is decided at its first fix, which may come before the first $GNGST, and
    // a second without one reads 999.9 (RUL-nmea_gst_none).
    if (!tracks.append(f, CARRIES_ERR | CARRIES_X1, nmea.geoid())) writeFailed(); // the flash did not take a page
    else if (writeError && clockMs() - writeErrorMs >= WRITE_ERROR_MS) writeError = false;
    if (!lastFixMs || clockMs() - lastFixMs > 3500) bestVote.lost();
    bestVote.fix(f.err, BEST_ERR);
    lastFixMs = clockMs();
    lastErr = f.err;
}

// The morning start's alarm (RUL-alarm_switches_on, RUL-alarm_on_opens_window_only): switched off, the X1 switches on and logs, on its charger too; already on, only
// the window opens. Then the next start goes into the alarm.
static uint32_t morningHandledAt = 0; // when the alarm was last acted on; 0 never
static bool morningWaits() { return morningDue() && !(morningHandledAt && clockMs() - morningHandledAt < 60000); } // fired, not yet acted on
static void pollMorning()
{
    if (!morningWaits()) return;
    morningHandledAt = clockMark();
    if (logging) push::open(clockMs(), CAUSE_MORNING);
    else switchOn(false, true);
    morningArm();
}

// The clock has a time again after a start that lost it: a morning start that came meanwhile is not left out (RUL-missed_start_made_up, RUL-missed_start_not_once_on).
// `s`: the schedule that was in force while the clock was empty. At a header that is the one held before it: a start the
// header itself brings, or moves to an hour already past, never came (RUL-missed_start_by_schedule_held).
static void clockBack(const MorningSchedule &s)
{
    uint32_t now;
    // Missed since the last switch-off: one that came with the X1 on, or before it was switched on and off again, is not made up.
    if (!logging && rtcNow(now) && morningMissed(s, now, clockMs() / 1000 - lastOffS)) switchOn(false, true);
}

// EPOC's predictions and the receiver's orbits, from its backup memory into its flash ($PAIR511; Quectel's EASY&EPOC
// note, 3.3.1, allowed at 1 Hz): kept by deep sleep anyway, this keeps them through a battery run flat (RUL-epoc_saved_at_switch_off).
// Measured: answered within 0.15 s.
static void saveNavigation()
{
    if (!gnss.on || !gnss.rx.ready()) return;
    gnss.send("$PAIR511");
    const uint32_t t = clockMs();
    Fix f;
    navSaved = 254;
    while (clockMs() - t < 2000) {
        while (Serial1.available()) {
            uint8_t text[BinIn::MAX_TEXT];
            const size_t k = bin.feed((uint8_t)Serial1.read(), text);
            for (size_t i = 0; i < k; i++) {
                const uint32_t a = nmea.acks;
                nmea.feed((char)text[i], f); // a fix now is not kept: the track is closed
                if (nmea.acks != a && nmea.ackId == 511 && nmea.ackResult != 1) return (void)(navSaved = nmea.ackResult);
            }
        }
        delay(5);
    }
}

// Switched off mid-set: the set ended first (its end message, waited for), so it shows as fewer sets and goes in again.
static void closeFlashEpo()
{
    FlashEpo::Out o;
    if (gnss.on && fepo.closing(o)) {
        const uint32_t acks = bin.acks, t = clockMs();
        Serial1.write(o.bin, o.n);
        Fix f;
        while (clockMs() - t < 3000 && !(bin.acks != acks && bin.ackedId == EPO_END)) { // its own answer, not a record's still on its way
            while (Serial1.available()) {
                uint8_t text[BinIn::MAX_TEXT];
                const size_t k = bin.feed((uint8_t)Serial1.read(), text);
                for (size_t i = 0; i < k; i++) nmea.feed((char)text[i], f);
            }
            delay(5);
        }
    }
    fepo.stop();
}

// sync: a window just before the X1 switches itself off (RUL-window_at_every_switch_off, RUL-switch_off_order, RUL-off_when_window_ends), by the button or below 3.3 V alike — the file closed
// and the receiver off first; the loop powers down once the window has ended. Not on the way to the bootloader.
static void switchOff(bool sync = true)
{
    vibrate(kVibrateOff); // first of all, at the 3 s mark: the button can be let go; the work below takes 1 to 6 s
    Fix f;
    if (nmea.flush(f)) store(f);
    {
        Locked l;
        tracks.close(); // a last page lost gives no sign: nothing can be done about it then (RUL-lost_page_no_sign)
    }
    aid.stop(); // what a push was still giving: its hour would be an old one at the next switch-on
    closeFlashEpo();
    saveNavigation();
    gnss.backup();
    baroMeasure(false);
    logging = writeError = false;
    lastOffS = clockMs() / 1000;
    settled.restart();
    if (!plugged && mvOnCable) mv = measure(), onBattery(); // just unplugged: no reading off the cable yet, and the cable's is none
    logBattery(mv); // the logging's hours end here, whatever follows
    setRetained(1, 0);
    if (!sync) return;
    // The charge read with the receiver and the motor off, the nearest to rest the X1 can give; read again every 10 s
    // while the window waits (everySecond). On the cable the charge in force stays the charger's.
    if (!plugged) mv = measure(), onBattery(), logBattery(mv, true);
    tellBattery();
    push::open(clockMs(), CAUSE_SWITCH_OFF);
}

// The controller's deepest sleep: the button or USB power wakes it, by a reset.
static void powerDown()
{
    if (gnss.on) gnss.stop(true); // the receiver's backup supply stays on (spec/firmware.md RUL-off_what_stays_powered)
    light({0, 0, 0}, false);
    noTone(PIN_BUZZER);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_HAPTIC_EN, LOW);
    digitalWrite(PIN_BAT_ADC_EN, LOW);
    flash.off();
    Wire.end();
    digitalWrite(PIN_SENSORS_EN, LOW);
    nrf_gpio_cfg_default(PIN_CHARGING);
    setRetained(1, 0);
    // The morning start's alarm wakes it too (RUL-alarm_wakes_deepest_sleep): /INT low; never armed while already low, which would wake at once.
    if (morningAt && nrf_gpio_pin_read(RTC_OUT)) nrf_gpio_cfg_sense_input(RTC_OUT, NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
    systemOff(PIN_BUTTON1, 1);
    for (;;) __WFE();
}

// Button held while the cable goes in, and the X1 awake: the bootloader would not notice, so it is sent there. Through
// the deepest sleep, which the pressed button ends at once: that reset also stops the watchdog.
static void toBootloader()
{
    if (logging) switchOff(false);
    if (gnss.on) gnss.backup(); // asked for its time just now
    if (count.resting()) chargeEnded(count.replugged());
    if (!pressed()) enterUf2Dfu(); // released meanwhile: the plain way; it does not return
    setRetained(0, 0x57); // the bootloader's "UF2 drive, please"
    systemOff(PIN_BUTTON1, 1);
    for (;;) __WFE();
}

static void onPlugged()
{
    plugged = true;
    fullTold = false;
    STEP(20);
    if (count.resting()) chargeEnded(count.replugged());
    pluggedMs = clockMs();
    mv = measure();
    chargerBusy = true;
    notChargingMs = 0;
    nag.plugged();
    OffCable last;
    {
        Locked l;
        last = battLog.offCable();
    }
    count.plugged(batteryMs != 0 && !mvOnCable, (clockMs() - batteryMs) / 1000, batteryMv, last, mv);
    mvOnCable = true;
    STEP(21);
    logBattery(mv);
    STEP(22);
    showDrive();
    STEP(23);
    tellBattery();
    STEP(24);
    push::open(clockMs(), CAUSE_CABLE_IN); // the charge before the plug told (RUL-cable_in_opens_window, RUL-plug_tells_charge_before), logging or not
}

static void onUnplugged()
{
    quietNag();
    msc.setUnitReady(false), driveHiddenMs = 0; // the next plug shows it
    // The charge's result (RUL-charge_result_complete, RUL-unplugging_tells_result) as counted; everySecond() completes it with the reading a minute from here.
    count.unplugged((clockMs() - pluggedMs) / 60000, nag.secondsPast() / 60, nag.nagOffSeen());
    lastFromNow = true, lastUnpluggedMs = clockMs();
    logBattery(mv, true); // the last on the cable
    plugged = false;
    settled.restart();
    nag.plugged(); // the nag and its nag off end with the charge
    unpluggedMs = clockMs();
    tellBattery();
    push::open(clockMs(), CAUSE_CABLE_OUT); // the charge's result told, logging or not
}

static void everySecond()
{
    static uint32_t tick = 0;
    tick++;
    if (plugged) {
        mv += (measure() - mv) / 4;
        // The charger's line settles for 5 s before "not charging" is believed.
        if (digitalRead(PIN_CHARGING) == LOW) notChargingMs = 0, chargerBusy = true;
        else if (!notChargingMs) notChargingMs = clockMs();
        else if (clockMs() - notChargingMs > 5000) chargerBusy = false;
        logBattery(mv);
        if (count.at((clockMs() - pluggedMs) / 1000, chargerBusy, logging, chargeFull(), mv)) nag.lowered();
        // Full: the end of the charging told once, when no window is open and not in the first minute on the cable (RUL-full_opens_window).
        if (!fullTold && clockMs() - pluggedMs >= 60000 && chargeFull() && !push::on()) fullTold = true, tellBattery(), push::open(clockMs(), CAUSE_FULL);
        // The nag (RUL-nag_until_unplugging) and its asks (RUL-ask_at_80, RUL-ask_every_10_min).
        const ChargeNag::Step st = nag.update((clockMs() - pluggedMs) / 1000, percent(), logging, chargeFull(), push::on());
        if (st.ask) push::open(clockMs(), st.ask);
        if (st.beeps) nagSound.start(st.beeps, clockMs());
        emptyCount = 0;
    } else if (count.resting() && clockMs() - unpluggedMs >= 60000) {
        mv = measure();
        onBattery();
        logBattery(mv, true, true);
        chargeEnded(count.rested(mv));
    } else if ((logging || (!count.resting() && !timeAsk.busy())) && tick % 10 == 0) {
        mv = measure();
        onBattery();
        logBattery(settled.add(mv));
        emptyCount = mv < MV_EMPTY ? emptyCount + 1 : 0;
        if (logging && emptyCount >= 3) switchOff();
    }
    batteryLow = batteryLow ? percent() < 13 : percent() < 10;
    tellBattery();
    if (writeError) tone(PIN_BUZZER, 2700, 100);
}

static void shortPress() // shows the charge once, and never vibrates
{
    chargeShowMs = clockMs();
    if (!chargeShowMs) chargeShowMs = 1;
}

// A short press is answered only once no second one has followed within DOUBLE_MS: two are a double click, which opens
// Bluetooth for the phone's push (RUL-double_click_opens_window). So a double click does not show the charge.
static constexpr uint32_t DOUBLE_MS = 450;

// `since`: when the press began. A press that woke the X1 began with the controller's start: setup() says so.
static struct {
    uint32_t since = 0, shortAt = 0;
    bool down = false, held = false, waiting = false, second = false;
} button;

// Switched off, the clock empty and a morning start set: the receiver asked for its time, then put back to sleep (spec/firmware.md RUL-receiver_woken_for_time, RUL-time_ask_back_to_backup, RUL-time_ask_nothing_else_on).
// Only with nothing else going on: the charge is read, and Bluetooth is over, which may bring the time itself.
static void pollTimeAsk()
{
    const bool wanted = !logging && !gnss.on && !rtcOk && push::morning().on && !push::on() && !count.resting() && !pressed() && !button.down &&
                        !button.waiting && (plugged || mv >= MV_EMPTY);
    if (timeAsk.busy()) {
        Fix f;
        while (Serial1.available()) {
            uint8_t text[BinIn::MAX_TEXT];
            const size_t k = bin.feed((uint8_t)Serial1.read(), text);
            for (size_t i = 0; i < k; i++) nmea.feed((char)text[i], f); // a fix is not kept: the X1 is off
        }
        if (!rtcOk) rtcFromReceiver();
    }
    switch (timeAsk.poll(clockMs(), wanted, rtcOk, nmea)) {
    case TimeAsk::Act::Start:
        rtcSetOn = false; // a fix of a run before it, whose time is gone
        return gnss.start();
    case TimeAsk::Act::Wake: return gnss.wake();
    case TimeAsk::Act::Stay: return gnss.send("$PAIR382,1");
    case TimeAsk::Act::Sleep: return gnss.send("$PAIR650,0"); // as Gnss::backup(), without its wait
    case TimeAsk::Act::Off:
        gnss.stop(true);
        return clockBack(push::morning());
    default: return;
    }
}

static void pollButton()
{
    const bool p = pressed();
    if (button.waiting && !p && !button.down && clockMs() - button.shortAt >= DOUBLE_MS) button.waiting = false, shortPress();
    if (p && !button.down) button.down = true, button.held = false, button.since = clockMs(), button.second = button.waiting;
    if (p && !button.held && clockMs() - button.since >= HOLD_MS) {
        button.held = true;
        if (logging) switchOff();
        else switchOn(false);
        indicator.restart(clockMs());
    }
    if (!p && button.down) {
        button.down = false;
        if (!button.held && clockMs() - button.since >= 30) {
            if (button.second && (logging || plugged)) button.waiting = false, push::open(clockMs()); // a double click: on, or on the cable (RUL-app_nag_double_click_to_send)
            else if (button.second) button.waiting = false, shortPress(); // switched off: two answers' worth is one
            else button.waiting = true, button.shortAt = clockMs();
        }
        if (button.held) button.waiting = false;
    }
}

static void pollLight()
{
    const uint32_t now = clockMs();
    const Situation is = situation();
    // Taken under Bluetooth's light too: the light after a window tells of the last seconds' fixes (RUL-blue_when_most_fixes_best).
    if (indicator.groupDue(plugged, lowTurns(is), now)) bestVote.decide();
    const PushShow ps = push::show(now);
    // Bluetooth's own light (RUL-push_light_replaces), but for the charge asked for while its window only waits (RUL-short_press_in_waiting_window).
    if (ps != PushShow::None && !(chargeShowMs && push::waiting())) return light(pushLightAt(ps, now), false);
    const uint8_t step = stepOf(percent());
    if (chargeShowMs) { // the charge, asked for by a short press: one group
        if (now - chargeShowMs < chargeGroupMs(step)) return light(lightAt(Show::Charging, true, step, now - chargeShowMs), true);
        chargeShowMs = 0;
        indicator.restart(now);
    }
    const Show s = showOf(situation()); // after the vote
    const Light l = indicator.at(s, plugged, step, now);
    light(l, indicator.fades(s, now));
}


static void report()
{
    static const char *const kShow[] = {"off", "searching", "logging", "logging, best", "battery low", "write error", "charging", "full", "past 80 %"};
    usb.printf("x1-logger %s, up %lu s, %s%s\r\n", VERSION, clockMs() / 1000, kShow[(int)showOf(situation())], lowTurns(situation()) ? ", battery low" : "");
    usb.printf("Bluetooth address: MAC-%.17s\r\n", drive.addressName() + 7); // the bytes alone, after the name's X1_MAC_
    usb.printf("flash %s (%02X %02X %02X), radio asleep %s, watchdog %s, reset reason %08lX\r\n", flash.present ? "ok" : "MISSING", flash.jedec[0],
                  flash.jedec[1], flash.jedec[2], radioAsleep ? "yes" : "NO", NRF_WDT->RUNSTATUS ? "on" : "off", readResetReason());
    if (usbReadyGivenUp) usb.printf("the USB's ready flag did not come %u times\r\n", usbReadyGivenUp);
    stop::Record r;
    if (push::readWhole(STOP_FILE, (uint8_t *)&r, sizeof r) == sizeof r) {
        usb.printf("the watchdog restarted it last at step %u, second %lu; task %.9s at %05lX from %05lX; the loop's way:", r.step, (unsigned long)r.second, r.task, (unsigned long)r.pc, (unsigned long)r.lr);
        for (uint32_t w : r.way)
            if (w) usb.printf(" %05lX", (unsigned long)w);
        usb.printf("\r\n");
    }
    usb.printf("woke with the pins' latch %08lX (P0.31, the alarm: %s)\r\n", bootLatch, bootLatch & 1u << RTC_OUT ? "SET" : "clear");
    usb.printf("battery %d mV, %u %%, charger %s", mv, percent(), chargerBusy ? "busy" : "idle");
    if (plugged) {
        const unsigned tenths = (unsigned)(chargeCurve.percent(count.place()) * 10 + 0.001);
        usb.printf(", on the curve from %u%s %%: at %u.%u %%, second %lu", count.before().percent(), count.before().estimate ? "~" : "", tenths / 10, tenths % 10,
                   (unsigned long)count.place());
    }
    usb.print("\r\n");
    usb.printf("table %s, CRC-16 %04X, full at %u mV%s; drain %u.%02u %%/h\r\n",
                  chargeTable.own() ? chargeTable.measured() ? "the app's, measured" : "the app's, partly estimated" : "a new X1's", chargeTable.crc(), chargeTable.top(),
                  !chargeTable.own() ? "" : chargeTable.crc() == keptTable.crc() ? ", kept" : ", in use only", chargeTable.drain() / 100, chargeTable.drain() % 100);
    usb.printf("charging curve %s, CRC-16 %04X%s; %lu s from empty to full\r\n", chargeCurve.own() ? "the app's" : "a new X1's", chargeCurve.crc(),
                  !chargeCurve.own() ? "" : chargeCurve.crc() == keptCurve.crc() ? ", kept" : ", in use only", (unsigned long)chargeCurve.full());
    usb.printf("battery log %04X: lines %lu to %lu, boot %lu\r\n", battLog.id(), battLog.oldest(), battLog.next(), battLog.boot());
    {
        const Cycles all = cyclesTold();
        const uint32_t c = all.cycles();
        usb.printf("cycles %lu.%02lu; ", (unsigned long)(c / 100), (unsigned long)(c % 100));
        if (chargeAtSwitchOn != 255) usb.printf("at the last switch-on, before the receiver: %u %%\r\n", chargeAtSwitchOn);
        else usb.print("no switch-on since the start\r\n");
        if (plugged)
            usb.printf("this charge: before the plug %u %%%s, %lu min on the cable; %s, %lu min past 80 %%; leave: noise %s, nag %s; %s\r\n",
                          count.before().percent(), count.before().estimate ? " (estimate)" : "", (unsigned long)((clockMs() - pluggedMs) / 60000),
                          nag.past() ? "past 80 %" : "below 80 %", (unsigned long)(nag.secondsPast() / 60), nag.noise() ? "allowed" : "NOT allowed",
                          nag.nagOff() ? "off" : "on", nag.aloud() ? "nagging aloud" : "quiet");
        if (all.hasLast()) {
            const ChargeRecord &r = all.last();
            usb.printf("the last charge: %u%s -> %u%s %%, %u min on the cable, %u past 80 %%, nag off %s, %s", r.before, r.beforeEstimate ? "~" : "", r.after,
                          r.afterEstimate ? "~" : "", r.minutes, r.past80, r.nagOff ? "yes" : "no", r.counted ? "counted" : "not counted");
            if (lastFromNow) usb.printf(", unplugged %lu min ago", (unsigned long)((clockMs() - lastUnpluggedMs) / 60000));
            usb.print("\r\n");
        }
    }
    usb.printf("gnss %s%s: %lu sentences, %lu GGA, %lu RMC, %lu GST, %lu bad; %u satellites, fix %s, error %u dm\r\n", gnss.on ? "on" : "off",
                  gnss.on ? gnss.rx.ready() ? ", set up" : ", NOT set up" : "", nmea.sentences, nmea.gga, nmea.rmc, nmea.gst, nmea.badChecksum,
                  nmea.satsSeen, nmea.hasFix() ? "yes" : "no", lastErr);
    usb.printf("gnss answers: %lu, %u refused, GST %d; %lu wakes, %lu restarts\r\n", nmea.acks, gnss.rx.refused(), gnss.rx.gstAnswer(),
                  gnss.rx.wakes, gnss.rx.restarts);
    Fix b;
    baroInto(b);
    usb.printf("barometer %s, %s, reading %s\r\n", baroAddr ? "found" : "MISSING", baroOn ? "measuring" : "idle", b.pres ? "ok" : "none");
    {
        uint32_t u = 0;
        char now[32] = "NOT SET", at[32] = "none";
        if (rtcNow(u)) utcText(u, now, sizeof now);
        if (morningAt) utcText(morningAt, at, sizeof at);
        const MorningSchedule &m = push::morning();
        int y = 0, mo = 0, d = 0;
        if (m.on) dateFromDays(m.lastDay, y, mo, d);
        usb.printf("clock: %s%s; morning start %s", now, rtcSetOn ? ", set from a fix this switch-on" : rtcSetOwn ? ", set from the receiver's own" : "", m.on ? "" : "off");
        if (m.on) usb.printf("%02u:%02u at UTC%+d min, the last on %04d-%02d-%02d; next alarm %s", m.minute / 60, m.minute % 60, m.offset, y, mo, d, at);
        if (m.on && m.changeAt) utcText(m.changeAt, at, sizeof at), usb.printf("; the phone's clock changes %s, to UTC%+d min", at, m.offsetAfter);
        else if (m.on) usb.print("; no clock change known");
        if (timeAsk.done() && !onThisStart) timeAsk.tookMs ? usb.printf("; the receiver gave its time in %lu ms", timeAsk.tookMs) : usb.print("; the receiver gave NO time");
        usb.print("\r\n");
    }
    usb.printf("drive: %u track files shown; %lu fixes in the open one; a page written at the last start: %s\r\n",
                  (unsigned)drive.trackCount(), tracks.openFixes(), pageRescued ? "yes" : "no");
    usb.printf("push: Bluetooth %s, %lu headers, %lu messages lost; orbits held:", push::on() ? "on" : "off", push::pushes(), push::lost());
    for (size_t k = 0; k < EPO_KINDS; k++) {
        const EpoFile &e = push::slots().held(k);
        if (e.present) usb.printf(" %u from GPS hour %lu, %lu bytes;", (unsigned)k, e.firstHour, e.size);
        else usb.printf(" %u none;", (unsigned)k);
    }
    usb.printf(" to the receiver %u sent, %u refused, %u unanswered%s", aid.sent, aid.refused, aid.unanswered, aid.busy() ? ", going on" : "");
    if (aid.lastRefusedId) usb.printf("; last refused $PAIR%u, result %u", aid.lastRefusedId, aid.lastRefusedResult);
    usb.printf("\r\n");
    {
        char d[160];
        push::describe(d, sizeof d);
        usb.printf("push: %s\r\n", d);
    }
    {
        char d[300];
        push::describePairing(d, sizeof d);
        usb.printf("pairing: %s\r\n", d);
    }
    static const char *const kFepo[] = {"not yet", "waiting", "writing", "nothing a day newer", "written", "flow control ON: not written",
                                        "no answer", "refused", "stopped", "file unreadable", "NOT kept as sent"};
    usb.printf("receiver's flash: %s%s%s; written:", kFepo[(int)fepo.result], fepo.why[0] ? " at " : "", fepo.why);
    for (int s = 0; s < 4; s++)
        if (fepo.written & 1 << s) usb.printf(" %c", "GREC"[s]);
    for (int s = 0; s < 4; s++)
        if (fepo.skipped & 1 << s) usb.printf(" (%c: no records held)", "GREC"[s]);
    usb.printf(" (%lu messages acknowledged, the slowest %lu/%lu/%lu ms for start/record/end; binary broken %lu: lone %lu, "
                  "too long %lu, checksum %lu, tail %lu; the last acknowledgement %u bytes, ending %02X); holds:", fepo.acked, fepo.slowest[0],
                  fepo.slowest[1], fepo.slowest[2], bin.bad, bin.lone, bin.tooLong, bin.badSum, bin.badTail, bin.ackLen, bin.ackLast);
    for (int s = 0; s < 4; s++) usb.printf(" %c %u sets from GPS hour %lu;", "GREC"[s], fepo.sets[s], fepo.firstHour[s]);
    usb.printf(" navigation saved at the last switch-off: %s\r\n", navSaved == 255 ? "not asked" : navSaved == 254 ? "no answer" : navSaved ? "refused" : "yes");
}




// A battery log over the serial port (RUL-load_checked_first, RUL-load_wrong_line_refuses): every line in RAM and right before the one there was
// goes. Refused, what still comes is dropped until the port has been quiet for a second.
static LogLoader loader;
static uint8_t *loadRam = nullptr;
static enum : uint8_t { NoLoad, Loading, Dropping } loadState = NoLoad;
static uint32_t loadHeard = 0;

static void loadEnd(const char *refused)
{
    free(loadRam);
    loadRam = nullptr;
    loadState = refused ? Dropping : NoLoad;
    if (refused) usb.printf("load refused: %s; the battery log is as it was\r\n", refused);
}

static void loadChar(char c)
{
    loadHeard = clockMs();
    if (loadState == Dropping) return;
    switch (loader.feed(c, clockMs())) {
    case LogLoader::Step::More: return;
    case LogLoader::Step::Refused: return loadEnd(loader.why());
    case LogLoader::Step::Ready:
        if (logging || push::on()) return loadEnd("the logger or Bluetooth is on");
        if (!flash.present) return loadEnd("no flash");
        loadRam = (uint8_t *)malloc(loader.lines() * LINE_BYTES);
        if (!loadRam) return loadEnd("no RAM for so many lines");
        loader.room(loadRam);
        return (void)usb.print("ready\r\n");
    case LogLoader::Step::Whole: {
        if (logging || push::on()) return loadEnd("the logger or Bluetooth is on");
        bool ok;
        {
            Locked l;
            ok = battLog.replace(loadRam, loader.lines(), push::random16());
        }
        msc.setUnitReady(false), driveHiddenMs = clockMark(); // the drive shows the new one
        loadEnd(nullptr);
        usb.printf("%s: battery log %04X, %lu lines\r\n", ok ? "loaded" : "THE FLASH FAILED: load it again", battLog.id(), battLog.next());
        return;
    }
    }
}

// Over the USB serial port, for checking the X1 from a computer. A command is a whole line, acted on at its end and only
// when the line is exactly that, so that a terminal which sends the X1's own output back to it orders nothing by a letter
// in it: 'i' its state; 'E' the orbit files forgotten; 'L<lines> <crc>' a battery log follows (above). A line
// "$PAIR...", without checksum: passed to the receiver, whose $PAIR answers are shown for 10 s (RUL-serial_pair_answers).
static uint32_t shownPairs = 0, relayMs = 0;
static constexpr size_t RELAY_MAX = 79;
static constexpr size_t COMMAND_MAX = RELAY_MAX;
static const char *const kHex = "0123456789ABCDEFabcdef";

static bool loadHeader(const char *l)
{
    if (*l++ != 'L') return false;
    const size_t d = strspn(l, "0123456789");
    return d && l[d] == ' ' && strlen(l + d + 1) == 8 && strspn(l + d + 1, kHex) == 8;
}


// spoiled: longer than its buffer, or with a byte in it that is no text.
static void serialLine(const char *l, size_t n, bool spoiled)
{
    if (l[0] == '$') {
        if (spoiled || n > RELAY_MAX) usb.printf("longer than %u, or not text: not sent\r\n", (unsigned)RELAY_MAX); // never sent cut
        else if (!strncmp(l, "$PAIR", 5) && !gnss.on) usb.printf("the receiver is off: not sent\r\n");
        else if (!strncmp(l, "$PAIR", 5)) gnss.send(l), shownPairs = nmea.pairs, relayMs = clockMark();
        return;
    }
    if (spoiled) return;
    if (!strcmp(l, "i")) report();
    else if (!strcmp(l, "E")) usb.printf("orbit files %s\r\n", push::forget() ? "forgotten" : "NOT forgotten (Bluetooth on?)");
    else if (uint32_t c = 0; Cycles::command(l, c)) {
        cycles.set(c);
        usb.printf("cycles %lu.%02lu%s\r\n", (unsigned long)(c / 100), (unsigned long)(c % 100), saveCycles() ? "" : ", NOT kept: the file could not be written");
    } else if (loadHeader(l)) {
        loader.begin(), loadState = Loading;
        while (*++l) loadChar(*l);
        loadChar('\n');
    }
}

static void pollSerial()
{
    static char line[COMMAND_MAX + 1];
    static size_t n = 0;
    static bool spoiled = false, afterCr = false; // afterCr: a line ended with CR, whose LF is no part of a load
    usb.turn();
    if (loadState == Loading && (!plugged || loader.quiet(clockMs()))) loadEnd("it stopped half-way");
    if (loadState == Dropping && clockMs() - loadHeard >= 1000) loadState = NoLoad;
    if (!plugged) return (void)(n = 0, spoiled = afterCr = false); // half a line does not wait for the next computer
    for (int taken = 0; taken < 512 && Serial.available(); taken++) { // so many a turn: a computer that floods the port holds nothing up (RUL-serial_bounded_a_turn)
        const char c = (char)Serial.read();
        const bool lf = afterCr && c == '\n';
        afterCr = false;
        if (lf) continue;
        if (loadState != NoLoad) {
            loadChar(c);
            continue;
        }
        if (c == '\r' || c == '\n') {
            const size_t k = n;
            const bool bad = spoiled;
            line[k] = 0, n = 0, spoiled = false, afterCr = c == '\r';
            if (k) serialLine(line, k, bad);
        } else if (n < COMMAND_MAX && c >= ' ' && c < 127) line[n++] = c;
        else spoiled = true;
    }
    if (relayMs && clockMs() - relayMs > 10000) relayMs = 0;
    if (relayMs && nmea.pairs != shownPairs) shownPairs = nmea.pairs, usb.printf("%s\r\n", nmea.pair);
}

void setup()
{
    const uint32_t why = readResetReason();
    const bool resume = NRF_POWER->GPREGRET2 == RESUME && !(why & (POWER_RESETREAS_OFF_Msk | POWER_RESETREAS_VBUS_Msk));
    // First of all: a hang anywhere ends in a reset, and only a reset lets the held button reach the bootloader.
    watchdogStart();
    NRF_WDT->RR[0] = WDT_RR_RR_Reload;
    stop::begin(why & POWER_RESETREAS_DOG_Msk);
    STEP(1);
    NRF_POWER->DCDCEN = 1;
    analogReference(AR_INTERNAL_3_0);
    analogReadResolution(12);
    lock = xSemaphoreCreateMutex();
    driveAsk = xSemaphoreCreateBinary();
    driveDone = xSemaphoreCreateBinary();
    xTaskCreate(driveTask, "drive", 1280, nullptr, TASK_PRIO_NORMAL, nullptr);

    bootLatch = NRF_P0->LATCH;
    NRF_P0->LATCH = 1u << RTC_OUT; // cleared: only the next wake's sets it again
    rtcBegin();
    // Woken by the morning start (RUL-alarm_wakes_deepest_sleep, RUL-alarm_wake_told_by_latch): /INT still low, or its latch set though the RTC lost its power meanwhile.
    const bool alarmed = (why & POWER_RESETREAS_OFF_Msk) && (morningDue() || (bootLatch & 1u << RTC_OUT));
    const bool byButton = (why & POWER_RESETREAS_OFF_Msk) && !alarmed;
    const bool pressedAtStart = pressed();
    radioSleep();
    STEP(2);
    flash.on();
    tracks.mount();
    tracks.onDecode([] { NRF_WDT->RR[0] = WDT_RR_RR_Reload; });
    STEP(3);
    pageRescued = tracks.rescue();
    STEP(4);
    battLog.mount(push::random16());
    Wire.begin(); // the barometer and the vibration motor's driver
    baroFind();
    mv = measure();
    if (!vbus()) onBattery();
    {
        push::setup({&battLog, [] { xSemaphoreTake(lock, portMAX_DELAY); }, [] { xSemaphoreGive(lock); }, [] { return chargeTable.crc(); }, tableTaken,
                     [] { return chargeCurve.crc(); }, curveTaken, VERSION});
        drive.setPin(push::pin());
        drive.setAddress(NRF_FICR->DEVICEADDR[0], NRF_FICR->DEVICEADDR[1]);
    }
    {
        stop::Record r;
        if (stop::taken(r)) push::writeWhole(STOP_FILE, (const uint8_t *)&r, sizeof r);
    }
    STEP(5);
    loadTable(); // the file system is mounted by push::setup()
    loadCurve();
    loadCycles();
    STEP(6);
    usbBegin();
    STEP(7);
    if (vbus()) onPlugged();
    STEP(8);
    batteryLow = percent() < 10; // on the cable by the count, not by the cable's voltage
    tellBattery();
    if (resume) switchOn(true);
    // Woken by the button and still held: the hold counts from the controller's start, 0 on its clock, so that 3 s of holding
    // switch it on. A press already over is a short one.
    if (byButton && pressedAtStart && pressed()) button.down = true, button.since = 0;
    else if (byButton) shortPress();
    if (alarmed && !morningDue()) switchOn(false, true); // the RTC lost it with its power: switched on here, armed later
    if (!alarmed) morningArm(); // woken by it: pollMorning() switches on first, then arms the next
}

void loop()
{
    static uint32_t second = 0;
    NRF_WDT->RR[0] = WDT_RR_RR_Reload;

    STEP(50);
    const bool v = vbus();
    if (v && !plugged) {
        if (pressed()) toBootloader(); // held as the cable goes in: no longer hold is asked for
        onPlugged();
    } else if (!v && plugged) {
        onUnplugged();
    }

    pollTimeAsk();
    if (gnss.on && !timeAsk.busy()) {
        Fix f;
        const uint32_t pairs = nmea.pairs, backs = bin.acks;
        while (Serial1.available()) {
            uint8_t text[BinIn::MAX_TEXT];
            const size_t k = bin.feed((uint8_t)Serial1.read(), text);
            for (size_t i = 0; i < k; i++) {
                if (nmea.feed((char)text[i], f)) store(f);
            }
            // each of the receiver's answers, an acknowledgement or a $PAIR line, is looked at before the next arrives
            if (bin.acks != backs || nmea.pairs != pairs) break;
        }
        gnss.poll();
        gnss.helpDue |= gnss.cold.lost(nmea); // before its clock is taken, which may clear it again
        rtcFromReceiver();
        uint32_t unix;
        // No backup memory: the time from the RTC, and the 6-hour set (RUL-help_gives_time, RUL-help_gives_orbits, RUL-help_waits). It waits for a push window to end, for a
        // set being given, and for a clock that is not set yet; a push's header makes it needless, and so does a fix (store()).
        if (gnss.helpDue && !aid.busy() && !push::on() && rtcNow(unix)) {
            EpoHeader h;
            h.version = EPO_PROTOCOL, h.utc = unix;
            aid.start(h, push::slots(), clockMs());
            gnss.timeGiven();
        }
        if (const char *c = aid.poll(clockMs(), nmea, gnss.rx.ready())) gnss.send(c);
        bool free = gnss.rx.ready() && !push::on() && !aid.busy();
        FlashEpo::Out o;
        if (fepo.poll(clockMs(), free, nmea, bin, push::slots(), o)) {
            if (o.text) gnss.send(o.text);
            else Serial1.write(o.bin, o.n);
        }
    }
    STEP(51);
    push::poll(clockMs());
    STEP(52);
    {
        bool asked, pushed;
        // An ask's window with no phone in it: leave to nag (RUL-no_phone_is_leave), whatever else the window was open for by then.
        if (push::ended(asked, pushed) && plugged && asked && !pushed) nag.unanswered();
    }
    // A new PIN (a pairing was tried): the drive shows it. Plugged in, the drive is taken away for 5 s and shown anew,
    // since a computer reads a drive's names once.
    if (push::pinChanged()) {
        {
            Locked l;
            drive.setPin(push::pin());
        }
        if (plugged) msc.setUnitReady(false), driveHiddenMs = clockMark();
    }
    if (driveHiddenMs && clockMs() - driveHiddenMs >= 5000) {
        driveHiddenMs = 0;
        if (plugged) showDrive();
    }
    {
        EpoHeader h;
        uint32_t at;
        if (push::header(h, at)) {
            if (plugged) nag.answered(h.leave); // the phone's leave, at any push on the cable (RUL-answer_is_the_leave)
            // The phone's time into a clock with none, or more than a minute from it (RUL-empty_clock_from_push, RUL-clock_60_s_off_from_push); a fix sets it again. It is that
            // of the header's arrival, seconds ago by now.
            const uint32_t utc = h.utc + (h.ms + (clockMs() - at)) / 1000;
            uint32_t was;
            const bool lost = !rtcNow(was);
            pollMorning();             // an alarm that fired while the header was taken is acted on before the alarm is moved (RUL-alarm_not_lost_at_header)
            if (lost || (utc >= LOG_EPOCH && rtcOff(utc, 60))) rtcSet(utc);
            morningArm();              // the schedule it sent, or the one kept (RUL-morning_start_from_phone, RUL-morning_start_in_flash)
            if (lost) clockBack(push::morningBefore());
            if (gnss.on && !timeAsk.busy()) gnss.timeGiven(), aid.start(h, push::slots(), at), fepo.arm(clockMs()); // a newer set: written once the window is over
        }
    }
    STEP(53);
    if (clockMs() - second >= 1000) second = clockMs(), everySecond();
    STEP(54);
    pollNagSound();
    pollButton();
    STEP(55);
    pollMorning();
    pollLight();
    STEP(56);
    pollSerial();
    STEP(57);

    // A press still being judged keeps it awake, for its charge to be shown (RUL-short_press_shows_charge); and the time ask it owes (RUL-time_ask_before_sleep).
    const bool timeOwed = !rtcOk && push::morning().on && timeAsk.idle() && mv >= MV_EMPTY;
    // A push's error light is shown out (RUL-error_light_before_sleep); an alarm that fired since pollMorning() above is left to the next turn (RUL-alarm_fired_no_sleep).
    if (sleepDue({logging, plugged, count.resting(), chargeShowMs != 0, pressed() || button.down || button.waiting,
                  push::on() || push::erring(clockMs()) || timeAsk.busy(), timeOwed}) && !(push::morning().on && morningWaits())) {
        if (rtcOk && push::morning().on && !morningAt) morningArm(); // an arming the clock chip refused is tried once more (RUL-alarm_armed_again_before_sleep)
        powerDown(); // a window open is waited for (RUL-off_when_window_ends)
    }
    delay(push::on() ? 2 : 20); // Bluetooth on: its messages taken from the queue at once
}
