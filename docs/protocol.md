# The sync protocol

Everything a program needs to do what the app does over Bluetooth: find the X1, pair with it, and run a sync. It is written so
that an app for another system, such as iOS, can be built from it without reading the Android one.

This is **version 4** of the protocol, the only one the firmware speaks. The rules it summarises are in
[`spec/app.md`](../spec/app.md), from *The X1's Bluetooth service* to *The files of a push*, and the X1's side of the window in
[`spec/firmware.md`](../spec/firmware.md), *The push window*. Where this page and a rule differ, the rule is right. The code:
[`Protocol.kt`](../app/src/main/kotlin/io/github/sigfridvonshrink/meshtrackerx1sync/Protocol.kt) and
[`Push.kt`](../app/src/main/kotlin/io/github/sigfridvonshrink/meshtrackerx1sync/Push.kt) in the app,
[`push.cpp`](../firmware/src/push.cpp) and [`core/epo.cpp`](../firmware/src/core/epo.cpp) in the firmware.

In the rules and the code a sync is called a **push**: the phone pushes the time, a place and the orbits to the X1.

## In short

1. The X1 switches Bluetooth on by itself, for 60 s, and advertises. The phone never starts anything.
2. The phone connects, over a link encrypted by a bond made once with a six-digit PIN.
3. The phone writes a **header**: the time, a rounded place, the orbit files it holds, some settings.
4. The X1 answers with what it wants and with its state: battery, charge, firmware.
5. The phone sends the orbit files asked for, then its battery table and charging curve if the X1 lacks them, then **end**.
6. The X1 sends the lines of its battery log the phone lacks, then **done**, and hangs up.

The X1 never sends a track or a position. Nothing can be read from it: it only notifies.

## Finding the X1

Bluetooth on the X1 is off except in a **window**. A window opens:

- at a switch-on, and just before a switch-off;
- at the morning start;
- when the cable goes in, and when it comes out;
- on the cable: when the charge reaches 80 %, every 10 minutes past it, and when it is full;
- at a double click, with the X1 on or on the cable.

A window lasts **60 s** from its cause, or from the last such cause that comes while no sync has run; a pairing under way at its end
has 30 s more. A sync ends it sooner: after **done** the X1 hangs up and switches Bluetooth off. One window takes three syncs at
most.

In a window the X1 advertises, connectable, every 100 ms:

| | |
|---|---|
| service UUID, in the advertising | `f2378d3d-3796-4dcc-ba41-e8e33c333744` |
| name, in the scan response | `X1` |

So a client has to be listening when the window opens. On Android the app registers the X1 with the system's companion-device
service and keeps a filtered background scan as a second way; another system needs its own way of being woken by an
advertisement with this service UUID.

## The service

One service, the UUID above, with two characteristics:

| characteristic | UUID | use |
|---|---|---|
| `push` | `df44c97b-e98c-421a-9edb-b8a9f8463743` | written by the phone |
| `result` | `e3d44cbd-7b68-4d8b-b9c7-6e863bb9cece` | notified by the X1; enable notifications on it first |

Both work only over an encrypted link from a PIN pairing. Neither can be read.

## Pairing

- **LE Secure Connections**, with the **PIN as the passkey**. A pairing asked without Secure Connections, or by a device that says it
  has nothing to type a PIN on, is hung up on.
- The PIN is six digits. The X1 shows it in one place only: on its USB drive, as the name of an empty file, `X1_PIN_123456.txt`. So
  pairing needs the X1 on a cable to a computer once.
- The PIN is drawn anew at every start of the X1's controller and after every pairing tried, done or failed. Each PIN serves once.
- The X1 keeps **one bond**. A phone that pairs replaces the one before, once its pairing has succeeded.
- A bonded phone needs no PIN again.

## Messages

- Each message is one write to `push` or one notification on `result`. Its first byte is its type.
- Numbers are **little-endian**, but for the battery log's lines (below).
- Ask for an **MTU of 247**. A write carries MTU − 3 bytes. The X1 grants 247; a client given less than 160 cannot send the charging curve, 157 bytes, in one write, and the app does not begin a sync then.
- A client should check each notification's length before reading it: the app fails the sync on one that is empty or shorter than its type's fixed part.
- CRC-32 is the common one (zlib's). CRC-16 is CCITT: polynomial `1021`, start `FFFF`, no reflection, stored low byte first. CRC-8,
  in the log's lines: polynomial `07`, start `FF`, and a result of `FF` is stored as `7F`.

| type | from | what |
|---|---|---|
| `01` | phone | the header |
| `02` | phone | a piece of an orbit file |
| `03` | phone | the end |
| `04` | phone | the battery table |
| `05` | phone | a receipt for lines of the battery log |
| `06` | phone | the charging curve |
| `81` | X1 | the answer to the header |
| `82` | X1 | a file's result |
| `83` | X1 | done |
| `84` | X1 | refused |
| `85` | X1 | lines of the battery log |
| `86` | X1 | a receipt for the table |
| `87` | X1 | a receipt for the curve |

## A sync, step by step

### 1. The header, `01`

| bytes | field |
|---|---|
| 1 | `01` |
| 1 | the protocol's version, 4 |
| 4 + 2 | UTC now: Unix seconds (uint32) and milliseconds (uint16), taken as it is sent |
| 1 | 1 if a place follows, else 0 |
| 2 + 2 | latitude and longitude in tenths of a degree (int16 each); zeros with no place |
| 1 | the number of orbit files offered, 0 to 3 |
| 13 each | for each file: its kind (uint8), its first hour (uint32), its size (uint32), its CRC-32 (uint32) |
| 7 | the morning start: flags (bit 0: on), the start minute of the local day (uint16), the phone's UTC offset in minutes now (int16), the local date of the last start in days since 2000-01-01 (uint16). Seven zeros when off |
| 6 | the time zone's next clock change: its UTC time (uint32, 0 if none is known) and the UTC offset in minutes after it (int16). Six zeros when the morning start is off |
| 1 | the leave: bit 0, the X1 may make a noise (the phone is not in Do Not Disturb); bit 1, the charge nag is switched off for this charge |
| 2 + 4 | the battery log the phone holds: its id (uint16) and the next position it lacks (uint32). Zeros with none |

The X1 refuses, with `84`, a header shorter than this, a time before 2020, milliseconds over 999, a place out of range, more than
three files, a kind above 2 or named twice, a file of no bytes, a start minute over 1439, or a UTC offset beyond 18 hours either way.

**The place** is rounded on the phone before it is sent; the receiver needs it only to within some 30 km. A client should send no
place older than 12 hours.

**The orbit files** are MediaTek's EPO files, as they come from its server, unchanged:

| kind | file | covers | at most |
|---|---|---|---|
| 0 | `EPO_GR_3_1.DAT`, GPS + GLONASS | 3 days | 64 KB |
| 1 | `EPO_GAL_7.DAT`, Galileo | 7 days | 64 KB |
| 2 | `EPO_BDS_3.DAT`, BeiDou | 3 days | 48 KB |

A file is records of 72 bytes, each beginning with its GPS hour in 3 bytes, least significant first; the Galileo and BeiDou files
begin with one ionosphere record, which has no hour. A file's **first hour** is the hour of its first record with one. GPS hours
count from 1980-01-06 00:00 in GPS time, which runs 18 s ahead of UTC. Offer only files that have not run out. How the app fetches
and checks them is in `spec/app.md`, *Looking for newer files* and *The check of a fetched file*.

### 2. The X1's answer, `81`

39 bytes, notified within a few seconds (the app waits 10).

| at | bytes | field |
|---|---|---|
| 0 | 1 | `81` |
| 1 | 1 | the files wanted: bit *k* set for kind *k* |
| 2 | 1 | flags: bit 0, this window was opened by the morning start |
| 3 | 2 | the battery, millivolts |
| 5 | 1 | its percent |
| 6 | 1 | its flags: bit 0 plugged in, bit 1 charging, bit 2 the percent is no estimate, bit 3 the table in use has every step measured, bit 4 the logger is on, bit 5 full |
| 7 | 2 | the drain while logging, hundredths of a percent an hour |
| 9 | 1 | what opened the window: 0 a switch-on or double click, 1 the morning start, 2 the cable in, 3 the cable out, 4 the charge at 80 %, 5 an ask past 80 %, 6 the switch-off, 7 full |
| 10 | 1 | the charge before the plug, 255 none |
| 11 | 1 | the charge's flags: bit 0 that charge an estimate, bit 1 the charging curve in use is the phone's, bit 2 the last charge's end an estimate, bit 3 nagging aloud now, bit 4 the nag off for this charge, bit 5 the last charge counted in the cycles |
| 12 | 2 | minutes on the cable: of this charge while plugged in, of the last one after |
| 14 | 2 | the charging rate, seconds a percent |
| 16 | 4 | the charge cycles, in hundredths |
| 20 | 1 | where the last charge ended, percent, 255 none |
| 21 | 2 | its minutes past 80 % |
| 23 | 2 | minutes since its unplugging, 65535 not known |
| 25 | 1 | the charge read at the last switch-on, 255 none |
| 26 | 2 | the CRC-16 of the battery table in use, 0 for the X1's own |
| 28 | 2 | the battery log's id |
| 30 | 4 | the position the log will be sent from |
| 34 | 2 | the CRC-16 of the charging curve in use, 0 for the X1's own |
| 36 | 3 | the firmware's version, one byte for each of its three numbers |

Before `81` the X1 may notify an `82` for a file it will not take: "too big", or "incomplete" for each file it would have
wanted when its own flash failed while it made room. In that case `81` wants none.

**The X1 wants** a file it lacks, one it holds with an earlier first hour, or one with the same first hour and another CRC-32.

**In place of `81`, an `84`** means refused: `84`, the protocol's version the X1 speaks (uint8), its firmware's version (3 bytes).
Another version than yours: one of the two has to be updated. The same version: the header was damaged, or it was the fourth sync
of one window; try again.

### 3. The files, `02`

For each file wanted, in the order of their kinds:

| bytes | field |
|---|---|
| 1 | `02` |
| 1 | the kind |
| 4 | the offset of this piece in the file |
| up to MTU − 9 | the bytes (238 at MTU 247) |

Send a file's pieces in order from offset 0. They may be written without response; the app asks for a response on every sixteenth
and on the last, so that at most 16 are on their way at once.

After a file's last piece wait for its result, `82`, before the next file (the app waits 20 s: the X1 writes the file to its flash
first):

| bytes | field |
|---|---|
| 1 | `82` |
| 1 | the kind |
| 1 | 0 taken, 1 checksum wrong, 2 too big, 3 incomplete |

A set is taken whole or not at all. If one file fails, a "taken" already given for another is taken back by an "incomplete" for it
before **done**. So judge by the last result told for each file.

### 4. The table and the curve, `04` and `06`

Optional: a client that works out no battery table of its own sends neither, and the X1 goes on with the table measured on a new
X1.

`04`, the battery table, turns the battery's voltage into a percent:

| bytes | field |
|---|---|
| 1 | `04` |
| 1 | flags: bit 0, after a full run, to be kept at once; bit 1, every step measured |
| 2 | the drain while logging, hundredths of a percent an hour |
| 2 | the first step, millivolts |
| 1 | the number of steps |
| 1 each | the percent at each step, 10 mV apart |
| 2 | CRC-16 of all before it |

`06`, the charging curve, 157 bytes:

| bytes | field |
|---|---|
| 1 | `06` |
| 1 | flags, 0 |
| 3 each, 51 times | every 2 % from 0 to 100 %: the seconds of charging from empty (uint16) and the cable's voltage in 10 mV steps from 3.30 V (uint8, 255 not known) |
| 2 | CRC-16 of all before it |

The X1 takes a table only if its first step is 3300 mV, it has from 2 to 128 steps, the first percent is 0 and the last 100,
no percent is lower than the one before it, and the drain is not 0. It takes a curve only if the first point's seconds are 0,
the seconds rise at every point, and the voltages that are known never fall. Anything else is refused like a damaged one.

Send one only when its CRC-16 differs from the one `81` told. Each is answered at once, by `86` for the table and `87` for the
curve:

| bytes | field |
|---|---|
| 1 | `86` or `87` |
| 1 | 0 taken, 1 refused: damaged, or not within the limits above |
| 2 | the CRC-16 of the one now in use |

With no receipt in 10 s, or a refusal, the app sends it once more in the same sync, then leaves it for the next.

### 5. The end, `03`

One byte, `03`. After it the X1 sends any file results still owed, then the battery log.

### 6. The battery log, `85` and `05`

The X1 sends its log on its own: there is no message to ask for it. It starts at the position `81` told, which it worked out from
what the header said the phone holds.

`85`, up to 242 bytes:

| at | bytes | field |
|---|---|---|
| 0 | 1 | `85` |
| 1 | 2 | the log's id |
| 3 | 4 | the position of the first line in this message |
| 7 | 1 | the number of lines, 0 to 29, in bits 0–6; bit 7 set on the last message |
| 8 | 8 each | the lines |
| | 2 | CRC-16 of all before it |

The phone checks each message: its CRC-16, its id, that its position is the next one expected, and each line's own CRC-8. It stores
the lines, and only then confirms them with `05`, 9 bytes:

| bytes | field |
|---|---|
| 1 | `05` |
| 2 | the log's id |
| 4 | the next position the phone lacks: everything before it is stored |
| 2 | CRC-16 of all before it |

- Send a receipt after every 8 good messages and after the last one. The X1 sends 8 messages and then waits for it.
- At a message that is wrong, send one receipt with the position still expected, and ignore what follows until the X1 comes back
  to that position. The X1 goes on from the position a receipt names.
- With no receipt for 2 s, or three receipts in a row that confirm nothing new, the X1 gives the log up for this sync.
- The X1 deletes nothing on a receipt and remembers none. A link lost midway keeps what the phone stored, and the next header
  says where to go on.
- With nothing to send, the X1 sends one message with no lines and the last-message bit, and waits for its receipt as for any
  other.

The X1 draws a new id each time its log is emptied. When the header names another id than the X1's, or a position the X1 no
longer holds, the X1 starts from the oldest line it has: go by the id and the position in `81`, and keep each id's lines apart.

**A line** is 8 bytes: 7 bytes of data, most significant byte first, and a CRC-8 of them. Taking the 7 bytes as one number of 56
bits:

| bits | field |
|---|---|
| 52–55 | the kind: 0 a place the X1 could not read, 1 a start of the controller, 2 a time, 3 a reading |
| 30–51 | for a start: its number. For a time and a reading: seconds since that start |
| 0–29 | for a start and a time: UTC in seconds since 2026-01-01, all ones for none. For a reading, see below |

A reading's bits 0–29:

| bits | field |
|---|---|
| 17–29 | the battery, millivolts |
| 7–16 | the temperature in tenths of a degree, plus 400; 1023 for none |
| 6 | the logger on |
| 5 | plugged in |
| 4 | charging |
| 3 | read at rest |
| 2 | from a log loaded over USB |

What the app makes of the log (the battery table, the charging curve, the health) is in `spec/app.md`, from *The battery log in
the app* on.

### 7. Done, `83`

One byte. The X1 says it only once the log's last line is confirmed, then hangs up and switches Bluetooth off. The phone hangs up
too.

## A minimal client

A client that only wants the X1 to start fast can leave much out:

1. Be woken by the advertisement, connect, ask for MTU 247, enable notifications on `result`.
2. Write `01` with the time, a place if it has one, the files it holds, seven and six zeros for the morning start and the clock
   change, a leave of 1, and the id and position of the log it holds (zeros at first).
3. Read `81`, and send the files it asks for with `02`, waiting for each `82`.
4. Write `03`.
5. Confirm each `85` with `05` as above, storing the lines or not, until `83`.

Step 5 cannot be left out: without the last receipt the X1 never says done, and the sync counts as failed on its side, shown by
its red light.

## What a client must not expect

- No track and no position ever come from the X1, by any message.
- The firmware's version in `81` is for showing. Only the protocol's version has to match.
- The X1 starts every sync. There is no way to wake it from the phone.
