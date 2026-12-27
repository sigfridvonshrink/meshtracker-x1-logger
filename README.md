# meshtracker-x1-logger

[![Latest release](https://img.shields.io/github/v/release/sigfridvonshrink/meshtracker-x1-logger?label=release)](https://github.com/sigfridvonshrink/meshtracker-x1-logger/releases/latest)
[![License](https://img.shields.io/github/license/sigfridvonshrink/meshtracker-x1-logger)](LICENSE)

**Turns the SenseCAP MeshTracker X1 into a GPS logger: one position a second, all day, on a device the size of a card, with a companion app for Android.**

*Its own firmware for the X1, and an Android app that keeps it starting fast. No account, no subscription.*

The SenseCAP MeshTracker X1 (Seeed Studio) is a small, waterproof Meshtastic tracker with a dual-band GNSS receiver, a barometer
and no screen. This firmware makes it do one thing: **record a track**. It writes a position every second to its own
flash, keeps weeks of them, and shows them on a computer as a USB drive of plain NMEA and GPX files that most track tools can read.
Nothing is smoothed, thinned or dropped.

The app, **MeshTracker X1 Sync**, is there so that the X1 finds its position in seconds instead of minutes. Whenever the X1
is switched on near the phone, the app sends it the satellites' orbits for the next days, the time and a rough place, and
takes back the battery's log. There is nothing to press: the X1 calls, the app answers. The X1 also works without it.

**The tracks never go over the air, to the phone or anywhere else.** They leave the X1 by the cable only.

> **📖 [Read the manual →](docs/manual.md)** Installing it, the button, every light, vibration and beep, syncing, the battery, the
> tracks, and what to do when something goes wrong. The lights can all be read **without telling colours apart**.

## Is it for you?

It suits you if you want:

1. **A track of the whole day**, one position a second, moving or still, without thinking about it.
2. **The raw track**, as the receiver gave it. Cleaning it up is left to your own tools.
3. **Your positions to yourself.** They stay on the device until you plug it in.
4. **A phone left alone.** The phone does not record anything, so its battery is not spent on it.

It does not suit you if you want the X1 on a mesh network: this firmware **replaces Meshtastic**, and the LoRa radio is put to
sleep. You can go back to Meshtastic at any time. The app needs **Android 16 or higher**. There is no iPhone app, as I have no
device to build and test one on; [the sync protocol](docs/protocol.md) is written down in full, from the pairing to the last
message, so anyone who wants to build one can.

## What it does

**The logger**
- A position a second from GPS, GLONASS, Galileo and BeiDou, with the receiver's own error estimate and the air pressure beside
  each.
- About **53 hours** of logging from a full battery, measured at some 20 °C.
- Room for **weeks of tracks**: about 16 days of driving, 20 of walking or 73 of lying still, day and night ([below](#how-much-it-holds)).
- **It gives you every track twice, as standard files**: NMEA 0183, with everything the logger knows, and plain GPX 1.1, which map and photo programs open directly. They are in two folders of a
  read-only USB drive, one file for each switch-on and each day in UTC. No driver, no program, nothing to convert.
- A **morning start**: it can switch itself on every day at the time you set.
- One light, one button, a buzzer and a vibration motor say what it is doing.

**The app**
- Sends the orbits, the time and a place rounded to about 10 km, at every switch-on, switch-off, plug and unplug.
- Shows the available logging hours, normal and adjusted downwards for the forecast **cold**.
- Learns *your* battery from its log, and shows how it ages.
- Can remind you to unplug the X1 at 80 %, which is kinder to the battery.
- **Takes the battery's history to a new phone**: one file holds the battery logs of all your X1s, and the new phone works everything it had learnt out of it again.

<p>
<img src="fastlane/metadata/android/en-US/images/phoneScreenshots/1.png" width="270" alt="The app's main screen in the light theme: a dial of how long the orbits on the X1 last, a list of them in words, the charge and the hours of logging left now with the hours in the day's cold under them, and the checkboxes for the charge nag and the morning start.">
<img src="fastlane/metadata/android/en-US/images/phoneScreenshots/5.png" width="270" alt="The same screen in the dark theme.">
</p>

## How much it holds

| | without a break | at 10 hours a day | a day of it, NMEA / GPX |
|---|---|---|---|
| **driving** | about 16 days | about 39 days | 19 / 14 MB |
| **walking** | about 20 days | about 47 days | 19 / 14 MB |
| **lying still** | about 73 days | about 175 days | 19 / 14 MB |

That is the room for tracks, over as many charges as it takes; one charge logs for about 53 hours. When it is full, the oldest file goes, whole, to make room.

**Why are the files bigger than the X1's memory?** The X1 has 8 MB of flash for its tracks, yet its drive can show hundreds of megabytes of them, and
more than 2 GB when full. Nothing is wrong: the files do not exist on the X1 in that form.

- **NMEA is wordy.** It is plain text, made to be read by anything. One position takes 222 characters: the time, latitude and longitude, speed, height, satellites,
  the error estimate and the air pressure, much of it said twice, and nearly the same again a second later. Written as it is, 8 MB would be full after 10 hours.
- **The X1 keeps only what changed.** From one second to the next little changes that could not be foreseen, so it stores the small difference from what it expected, and packs that tightly:
  about 6 bytes a second when driving, 5 when walking and 1.3 when lying still. That is **37 to 170 times smaller**.
- **The text is made while you copy it.** When the computer reads a file, the X1 unpacks the track and writes out the NMEA or the GPX on the spot. So the second format takes no room either. The drive is an illusion, but the files you copy are
  real and complete.

**Nothing is lost by it.** Every position comes back exactly as the receiver gave it, down to the last digit the logger keeps (2 cm). So expect about 19 MB of NMEA for a full day on your computer, and about a minute to copy it. GPX has the same
positions but no field for speed, course, error estimate and pressure: keep the NMEA files, and use the GPX ones.
The files zip to about a fifth.

## The battery, measured

![Two charts of the X1's battery when new. Top: charge by minutes on the cable from empty, 80 % after 107 minutes and 100 % after 188. Bottom: voltage by charge, with the measured charging curve highest, the measured logging curve below it, and Seeed's table lowest.](docs/battery-when-new.png)

The percent a device shows is only as good as its table of voltages. Seeed's table for the X1 gives too high a charge for the same
voltage: at 3.68 V it says 41 %, when about 7 % is left. So the firmware starts from a table **measured on a new X1**, and the app then
works out your own from the battery's log. Charging has a curve of its own, as the charger lifts the voltage; it is
measured too: 80 % in 107 minutes, full in 188, from a supply that gives the 0.55 A it takes at most.

The picture is one X1's, near 20 °C. [`tools/battery-graph.py`](tools/battery-graph.py) draws it from the figures in [`reference/`](reference/).

## Install

There are two files, and they go in this order: **the firmware first, then the app**. Take them from the
[latest release](https://github.com/sigfridvonshrink/meshtracker-x1-logger/releases/latest), or [build them yourself](#build-it-yourself).

1. Hold the X1's button, plug it into the computer and keep holding until the light is white. Copy `x1-logger-….uf2` onto the drive named `X1`.
2. Install `meshtracker-x1-sync-….apk` on the phone, best from the same computer with `adb install`; opening the file on the phone works too. Pair it with the X1, and allow what
   its Set-up card asks for.

The [manual](docs/manual.md#installing) has every step.

**The files of a release are not built on my computer.** GitHub builds both from the tagged source, runs all the tests, and
attaches them to the release, with their SHA-256 sums: [`.github/workflows/release.yml`](.github/workflows/release.yml) is the whole
of it, and each release's run can be read under *Actions*. So what you install is what the source at that tag makes. Only the
app's signing key is not in the source: it is a secret of the repository.

**You need** a **SenseCAP MeshTracker X1** (Seeed Studio) and no other device, as the pins, the flash and the receiver are this one's; a computer with a USB port; and for the app a
phone with **Android 16 or higher**.

## Build it yourself

One command builds the firmware and the app, on Linux or macOS:

```bash
git clone https://github.com/sigfridvonshrink/meshtracker-x1-logger
cd meshtracker-x1-logger
./build-all
```

Both files are then in `dist/`, ready to install. If something is missing on your computer, it says what and where to get it, before it builds anything. It needs:

- [`uv`](https://docs.astral.sh/uv/), which fetches everything for the firmware, the compiler included;
- a Java JDK, 21 or newer;
- the [Android SDK's command-line tools](https://developer.android.com/studio#command-line-tools-only), with their licences accepted. The rest of the SDK is fetched.

`./build-all --test` runs all the tests first; that also needs `python3`, `make`, `g++`, `mtools` and `dosfstools`.

An app you build is signed with your own computer's key. Android does not install it over one from the releases, nor the other way round: export the battery logs, uninstall the
one, and install the other.

## Privacy

- **MediaTek**, whose server has the orbit files, sees requests for them. No place is in them.
- **Open-Meteo** gets the phone's place, rounded to 0.1° (about 10 km), for the temperature forecast.
- Nothing else leaves the phone. The app never asks for the precise location, and has no account, no analytics and no advertising.

## Documentation

- **[The manual](docs/manual.md)**: how to use both, from the first flash to an export for a new phone.
- **[The specification](https://sigfridvonshrink.github.io/meshtracker-x1-logger/)**: what the firmware does and what the app does, every rule
  they keep, each under its own name with the tests that hold it, and the Bluetooth protocol between them. Its sources are
  [`spec/firmware.md`](spec/firmware.md) and [`spec/app.md`](spec/app.md), built into those pages by `tools/spec-build`.
- **[The sync protocol](docs/protocol.md)**: everything between the phone and the X1, from the pairing to the last message. Enough to
  build another app.
- **[The X1's hardware](docs/hardware.md)**: its pins, its receiver's commands, and what it draws. Useful for any firmware of your own.

## Layout

- `build-all`: builds both, into `dist/`.
- `firmware/`: the X1's firmware. Everything that needs no hardware is in `src/core/`, and is tested on the computer.
- `app/`: the Android app, in Kotlin.
- `fastlane/`: the app's description for app stores.
- `spec/`, `docs/`: the documents above. `reference/`: the measured battery curves. `tools/`: the graph, a check that the
  firmware and the app hold the same curves, and `spec-build`.

## Tests

```bash
./build-all --test                                # all of them, then the build
make -C firmware/test                             # the firmware's alone
cd app && ./gradlew testDebugUnitTest             # the app's alone
```

The firmware's tests run its core on a simulated flash, through thousands of power cuts, and read a made-up drive back as a computer
would.

`tools/spec-build` builds the rules into pages, in `spec/_build/html`, and fails when a comment or a test names a rule that does not
exist, or when a rule that must have a test has none. The comment at its top says how to set it up.

## Why this exists

I wanted a small thing in a pocket that records the whole day and asks for nothing, and tracks that belong to nobody but me. It is made
first for my own use and shared as it is, in case it is useful to someone else.

This is not a product of Seeed Studio or of the Meshtastic project, and neither supports it. Flashing is at your own risk.

## AI disclosure

The **design and the rules are mine**; the **code is AI-written**. Full statement: [`AI-DISCLOSURE.md`](AI-DISCLOSURE.md).

## License

Apache License 2.0; see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).
