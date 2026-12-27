# The X1's hardware

What this firmware knows of the board, for anyone writing their own. The parts and pins are from Seeed's wiki and datasheet and from the published
sources of Meshtastic and MeshCore, and were checked on the device.

| | |
|---|---|
| controller | Nordic nRF52840, Bluetooth 5.0 |
| radio | Semtech LR2021, 863–928 MHz, 22 dBm |
| GNSS | dual-band L1+L5 — an Airoha AG3335 (the M variant); UART at 115 200, TX P0.13, RX P0.14. ⚠️ **No PPS reaches the controller**: with the receiver's PPS on and a fix, P0.04 stays low |
| GNSS power | enable **P1.11** (high = on), reset P0.08, backup supply P1.13, sleep P0.30, wake P0.29 (a rising pulse ends the receiver's backup sleep) |
| storage | **8 MB flash on its own SPI bus**: SCK P0.19, CS P0.20, IO0–IO3 P0.21, P0.22, P0.23, P1.00; **its power is switched by P0.15** (high = on). A **GD25Q64C**; Meshtastic does not touch it |
| sensors | a barometer on I2C (SCL P1.14, SDA P1.15). ⚠️ **No accelerometer on this model** — nothing senses that it stands still but the GNSS. Seeed's diagram has a 6-axis sensor (LSM6DSOW) and a magnetometer (BMM350) marked not fitted; their interrupt lines, P1.02 and P1.12, float |
| clock | **an RTC chip, YSN8900EP3** (Seeed's diagram), the logger's clock ([`../spec/firmware.md`](../spec/firmware.md), *The clock and the morning start*): **it behaves as an Epson RX8900** — at `32`, its power-up registers as the manual gives them (VLF and VDET set, extension `02`, control `40`), set and read back to the second, its temperature read. Powered by **P0.09** (high = on), and **unpowered at every start of the controller**: the bootloader puts every pin back to its reset state before it starts the program, and the board drains the chip's supply at once — powered again at the program's first instruction, it still comes back with its time lost (VLF set, 2000-01-01); its own I2C bus, SDA **P0.26**, SCL **P0.27**, pulled up from the chip's supply (both low while it is off). **P0.31 is its `/INT`**: open-drain, no pull-up on the board (the controller's own does), low at an alarm until its flag is cleared |
| battery | 1100 mAh, charged over USB-C; the charger chip sets the current: 0.55 A from empty, 0.42 A after 102 min, then falling to 56 mA, where it stops; 1098 mAh into the cell and the electronics in 3 h 8 min (metered). The charger itself takes 2.57 mA from the cable when idle; the X1 then runs from the cell, plugged in or not. |
| outputs | RGB LED (P0.03, P0.24, P0.28), buzzer P0.25, vibration motor (DRV2605L, enable P1.05) |
| input | one button, P0.06 |
| unused | **P0.10, P0.16, P0.17 float**: nothing outside drives or pulls them. P0.00/P0.01 are the 32 kHz crystal (the logger runs on it, `USE_LFXO`), P0.18 the reset |
| case | 90 × 57 × 8 mm, 45 g, IP66, no display, antennas inside: lit from behind, a strip of printed copper on film shows along the top and left edge; no ceramic patch |

Other power pins: P1.07 the sensors, P1.06 the battery's ADC divider, P0.09 the RTC. Charging: P1.03 low while it charges,
P0.05 external power present; P1.04 reads low whatever the charge.

### What it draws

| | mA |
|---|---|
| GNSS running (Seeed) | 15.8 |
| LoRa receiving (Seeed) | 8.55 |
| LoRa sending, EU868 (Seeed) | 110.5 |
| logging with this firmware, measured, everything included | 20.4 |
| the charger itself, idle, from the cable | 2.57 |

From full to the switch-off at 3.30 V that is 53.7 h of logging, at a position a second and some 20 °C.

### The controller's memory

The program starts at `0x27000`, with the SoftDevice S140 7.3.0 below it; the UF2 family is `0xADA52840`. This firmware's program ends below `0x84000`; two slots for the orbit
files take `0x84000`–`0xDE000`; from `0xED000` there is a small file system, with Bluetooth's bond in it. RAM from `0x20006000`, the SoftDevice's below it.

The bootloader's drive: hold the button, plug in USB, keep holding until the LED is white. Seeed advises against updating over the air.

## The receiver

It takes Airoha's `$PAIR` commands, as Quectel publishes them for modules of the same family (LC26G/LC76G/LC86G, LC29H/LC79H, and the AGNSS and Flash EPO application notes). What
follows holds for the receiver's firmware `AG3335M_V3.3.0.AG3335_20260612` (`$PAIR021`).

- 🔴 **After a reset it sleeps**: it says its first sentences, goes silent and hears nothing. The wake line (P0.29) must
  be pulsed **after** the reset, then `$PAIR382,1` sent until it answers; it forgets that at every reset.
- `$PAIR050,1000` — the fix interval, accepted; `$PAIR051` reads it back.
- `$PAIR075` answers `1`: active interference cancellation, made for a radio beside the receiver, is on
  (`$PAIR074,<0|1>` sets it; Quectel's protocol specification).
- `$PAIR062,8,1` — `GST`, its own error estimate in metres, accepted and sent every second: a **measured** accuracy,
  not a figure derived from the geometry.
- `$PAIR066,1,1,1,1,0,0` — GPS, GLONASS, Galileo, BeiDou; `$PAIR067` confirms it.
- `$PAIR105` answers `1`: both bands on ⚠️ by a reading of the command that is not in the specification above.
- `$PAIR680` and `$PAIR732` — low-power modes, both off (`$PAIR681`, `$PAIR733`) out of the factory.
- `$PAIR752,2,100` — PPS on, with a 3D fix only, 100 ms (the LC26G/LC76G/LC86G specification, 2.3.55):
  accepted. No pulse reaches the controller.
- Read back: elevation mask 5° (`$PAIR073`), minimum signal 9 dB (`$PAIR059`), navigation mode normal (`$PAIR081`;
  fitness, drone and swimming exist), correction source SBAS (`$PAIR401`), its own log LOCUS off and empty (`$PAIR901`,
  `$PAIR909`), periodic power saving off (`$PAIR691`). `$PAIR491` (EASY, orbits predicted) answers *not supported*. Some
  queries go unanswered at times and answer when asked again.
- EPOC, its own orbit prediction: present, off and GPS only out of the factory (`$PAIR508` answers `0,1`). `$PAIR498,3`
  and `$PAIR496,1` accepted: `$PAIR508` then answers `1,3` (on, GPS + Galileo), `$PAIR509,1` and `,2` status 1, predicting
  (`$PAIR509,3` is refused, result 4: one system per query). `$PAIR511` (save to its flash) answered within 0.15 s while
  logging, nothing lost. The logger does all three ([`../spec/firmware.md`](../spec/firmware.md) RUL-epoc_gps_galileo, RUL-epoc_on_at_start, RUL-epoc_saved_at_switch_off). With it on, the receiver also sends
  `$PAIR351` lines unasked (no position).
- **Host EPO** accepted: the time (`$PAIR590`), then a 6-hour set of predicted orbits, one satellite per `$PAIR471`,
  each answered `0`; `$PAIR470` then reports GPS and GLONASS orbits in use. Kept in its RAM only.
- **UART flow control: off** (`$PAIR867,0,0` answers `0`; set by `$PAIR866,0,0,0`, which the receiver keeps across
  power cycles; its factory setting is `1`, software; a change is taken up at its next start). The logger sees to it
  ([`../spec/firmware.md`](../spec/firmware.md) RUL-flow_control_asked, RUL-flow_control_switched_off). 🔴 With it on, the bytes `0x11` and `0x13` are XON and XOFF even
  inside a binary message: taken out of the message, which then fails, and `0x13` stops everything the receiver sends
  until a `0x11` — about 70 % of EPO records hold one. NMEA text never does.
- **Flash EPO** accepted, with flow control off: `$PAIR472` waited for to its result (`$PAIR001` answers `1`,
  processing, first), then in binary, each system between its own start and end message: GPS and GLONASS from
  `EPO_GR_3_1.DAT`, Galileo from `EPO_GAL_7.DAT` and BDS from `EPO_BDS_3.DAT` — those two sent whole, their 72-byte
  header (the satellites' bitmask) first. ⚠️ The acknowledgement's payload is **5 bytes** — the id, `00 00`, `00`
  (`04 24 E8 03 05 00 B0 04 00 00 00 5A AA 44`) — not the 4 of Quectel's note. **No erase is needed**; the four
  files are 1734 messages, ~40 s, each acknowledged within 0.15 s. `$PAIR470` then
  reports 12 sets (3 days) for GPS, GLONASS and BDS and 28 (7 days) for Galileo, kept across power cycles.
  - **Navigation stays on**: the receiver goes on with its 3 sentences a second while it writes.
  - **A session replaces its system's orbits**, the others untouched: two GPS sessions leave only the second's sets.
    **A start alone clears them**: a GPS start with nothing after it left GPS with 0 sets.
  - At every power-up the receiver sends a stray `0x04` byte or two: harmless.
  - **Host EPO in RAM stays in use** through `$PAIR472` and the rewrite (`$PAIR470`'s last four fields).
- **Host EPO for Galileo and BDS** accepted too: `$PAIR471,2,…` and `$PAIR471,3,…`, the satellite numbered from the
  file's 101–136 and 201–254; their file's header is the ionosphere record, sent as satellite `FE` and `FF`.
- **Backup mode** keeps the clock and the orbits: `$PAIR650,0`, then the main supply off (P1.11 low) with the backup
  supply (P1.13) and the sleep line (P0.30) left high; back by the main supply on and the wake pulse, **without the
  reset pulse** — on the X1 the reset pulse clears the backup memory. Quectel's figure for this way is 13 µA
  (LC86G hardware design, 3.3.3). The main supply cut alone, or `$PAIR650,0` left by a reset, keeps
  nothing. Outdoors, the first fix after it comes in 2.4–3.4 s, against 26–35 s from cold.
- 🛑 **`$PAIR861,0,0` closes the receiver's only port, for good**: the setting is in its flash, and a closed port takes no command to open it again. Send no `$PAIR` command that is not
  in the published documents. `$PAIR513` (saves the settings) and `$PAIR864` (changes the baud rate) can cut you off as well.
