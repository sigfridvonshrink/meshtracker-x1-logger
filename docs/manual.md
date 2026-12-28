# The manual

For the SenseCAP MeshTracker X1 with this firmware, and the app **MeshTracker X1 Sync** (**X1 Sync** under its icon), release 2.0.5.

- [Installing](#installing)
- [Everyday use](#everyday-use)
- [The button](#the-button)
- [The lights](#the-lights), and [reading them without colour](#reading-them-without-colour)
- [The vibrations and the beeps](#the-vibrations-and-the-beeps)
- [Syncing](#syncing)
- [The morning start](#the-morning-start)
- [Charging and the battery](#charging-and-the-battery)
- [The tracks](#the-tracks)
- [Procedures](#procedures): new phone, second X1, new firmware, back to Meshtastic
- [When something goes wrong](#when-something-goes-wrong)
- [What leaves the phone](#what-leaves-the-phone)

## Installing

The firmware goes first, then the app. Their version numbers need not match: they only have to speak the same version of their sync protocol. If they do not, the
app says which of the two to update.

Take the two files, `x1-logger-….uf2` and `meshtracker-x1-sync-….apk`, from the [latest release](https://github.com/sigfridvonshrink/meshtracker-x1-logger/releases/latest),
or make them with one command, `./build-all`, which leaves them in `dist/` (see the [README](../README.md#build-it-yourself)).

### 1. The firmware

⚠️ It replaces what is on the X1. If Meshtastic is on it, export its settings first if you want them back later.

1. With the X1 **unplugged**, hold its button. Plug it into the computer and **keep holding until the light is white**. A drive named `X1`
   appears.
2. Copy the `.uf2` onto that drive. The X1 restarts by itself, and a drive named `X1 LOGGER` appears. It is done.

The white light means the X1 waits for a file. It stays that way even unplugged, running on its battery, until a `.uf2` is copied.
If you change your mind, copy the firmware it had; the tracks stay.

### 2. The app

**From the computer, with adb** (recommended: it goes on working whatever Android asks of apps from outside a store):

1. Get Google's [platform tools](https://developer.android.com/tools/releases/platform-tools) and unpack them. `adb` is in them; there is nothing to install.
2. On the phone, tap **Build number** seven times (Settings → About phone, on some phones one level deeper). Then switch on **USB debugging** in the Developer options.
3. Connect the phone, allow the computer when the phone asks, and run this in the tools' folder:

   ```bash
   ./adb install -r /path/to/meshtracker-x1-sync-….apk
   ```

   On Windows, write `.\adb` instead of `./adb`.
4. Switch **USB debugging** off again.

**On the phone alone**: copy the APK to it, open it there and allow the installation. Android may first ask for a set-up of its own for apps from outside a store, once, with a
day's wait.

Then open the app. Its **Set-up card** lists what it still needs, and goes away when nothing is missing:

| it asks for | because |
|---|---|
| Nearby devices | without it the app cannot reach the X1 at all |
| Notifications | a failed sync and the X1's charge are told there |
| Approximate location, then *all the time* | the X1's fast start and the forecast need it, and a sync runs with the app closed. It never asks for the precise one |

### 3. Pairing

1. Plug the X1 into the computer. On its drive, `X1 LOGGER`, an empty file has the PIN in its name: `X1_PIN_` and six digits.
2. Double-click the X1's button, tap **Pair** in the app, choose the X1, and type the PIN when Android asks. Some phones ask in a
   notification, not in a window: if nothing appears, pull the notifications down.

**Unpair the X1 on a phone paired before, first**: the X1 talks to one phone at a time, and that one answers the double click first, so the
new phone never gets to ask for the PIN. Switching its Bluetooth off is not enough: Android may go on answering.

The PIN is new at every start of the X1 and after every pairing tried. After a wrong one, read it again: the file's name has changed. The
first sync follows at once.

### 4. The first full run

The hours left are an estimate, marked `~`, until your X1's own battery has been measured from full to empty. Do it once:

1. Untick **Charge: nag when over 80 %** in the app.
2. Charge the X1 to full: the light is green without a break.
3. Unplug it, switch it on, and let it log until it switches itself off. This takes some two days, in one go or over several, but **without the
   cable in between**.
4. It syncs by itself as it switches off. If the phone was away, plug the X1 in near it.

The X1 has its own battery table from the next sync on.

## Everyday use

1. **Switch it on**: hold the button 3 s, until it vibrates once, long. Keep the phone near for a minute, and it gets fresh orbits.
2. **Wait for a position** under open sky. One long flash means it is still searching. One or two short ones mean it is logging.
3. **Carry it** with a clear view of the sky: an outer pocket or the top of a bag is better than a trouser pocket.
4. **Switch it off**: hold the button 3 s, until it vibrates twice, short, and let go. It syncs once more and goes dark.
5. **Take the tracks off**: plug it into a computer and copy the files.

## The button

| | X1 off | X1 on |
|---|---|---|
| **hold 3 s** | switches on: one long vibration. Three short ones: the battery is empty, and it stays off | two short vibrations at 3 s: let go. It closes the track and switches off, after one last sync of 60 s at most |
| **short press** | shows the charge once, in slow pulses | shows the charge once, then what it is doing |
| **double click** | on the cable: opens a sync, 60 s at most. Not on the cable: no sync, it only shows the charge, as one press does | opens a sync, 60 s at most |
| **held while the cable goes in** | opens the drive for new firmware | closes the track, then the same |

The cable switches nothing on or off. An empty battery does: the X1 closes the track and switches off, as the button does.

## The lights

The X1 has one light. **Each state has its own rhythm**, so the colour only confirms what the rhythm says.

### While it is on

The flashes come every **10 s** on battery and every **3 s** on the cable. Between them it is dark.

| what you see | colour | it means |
|---|---|---|
| **one short flash** | green | logging |
| **two short flashes** | blue | logging, best accuracy: more than half of the positions since the last flash were good to 2.5 m, by the receiver's own estimate |
| **one long flash**, almost a second | green | searching: no position for 3.5 s |
| **one slow pulse**, swelling and fading | red | the battery is low, below 10 %. It takes turns with the flashes above |
| **flashing without pause**, five times a second, **with a beep each second** | red | the track cannot be written |

### While it is off, on the cable

| what you see | colour | it means |
|---|---|---|
| **slow pulses in groups**, each swelling and fading in a second. Count them | red | charging. One: below 20 %. Two: from 20 %. Three: from 40 %. Four: from 60 %. Five: from 80 % |
| **flashing without pause**, five times in 2 s | red | past 80 %: unplug it |
| **on without a break** | green | full, with the nag off |

Off and unplugged, the X1 is dark. A short press shows the charge in the same slow pulses.

### While it syncs

These take the place of the others while the X1 is in touch with the phone.

| what you see | colour | it means |
|---|---|---|
| **one short flash every second** | white | waiting for the phone. With no phone it stops after 60 s; that is no error |
| **two short flashes every second** | white | the same, while switching off |
| **swapping its colour about four times a second, never dark** | blue and green in turn | the sync is running. When it stops, all went well |
| **flashing four times a second, for 3 s** | red | the sync had an error |

### On the drive for new firmware

| what you see | colour | it means |
|---|---|---|
| **on without a break**, the button having been held as the cable went in | white | waiting for a firmware file |

### Reading them without colour

You never need to know the colour. Ask these questions in turn:

1. **Is it on without a break?** With the X1 off and on the cable, it is **full**. If you held the button while plugging it in, it waits for
   **firmware**. If it follows some seconds of flashes once a second, and flickers a little, a **sync** is running; it lasts
   seconds, not minutes.
2. **Does it swell and fade slowly?** Then it is about the **battery**. In groups, on the cable or after a short press: count the pulses for the charge. A single
   one that takes turns with flashes, while logging: the battery is low.
3. **Does it flash without a pause?** Something wants you.
   - With a beep every second, the X1 on: the **track cannot be written**.
   - On the cable, the X1 off, going on and on: **past 80 %**, unplug it.
   - For 3 seconds only, right after a sync: the **sync had an error**; the phone says which.
4. **Does it flash every second?** It is waiting for the **phone**. Once a second: any time. Twice a second: it is switching off.
5. **Does it flash now and then, with darkness between?** It is **on**. Count: **one short, logging; two short, logging at its best; one long,
   searching.**

The app's *How to* has a moving picture of every rhythm, at its true pace, with the same names. In the app itself nothing rests on colour either:
results have a sign (✓ taken, ! failed, an empty ring up to date), warnings are written out, and the dial of the orbits has a list in words under it.

## The vibrations and the beeps

**It vibrates only at the switch-on, the switch-off, or when it is too empty to switch on.**

| | |
|---|---|
| one long | switched on, by the button or the morning start |
| two short | switching off, by the button or because the battery is empty |
| three short | the battery is empty; it stays off |

**It beeps only when something is wrong or it wants unplugging.**

| | |
|---|---|
| one each second | the track cannot be written |
| two every minute | the nag: the charge is past 80 % |
| five every 10 s | the nag, past 85 % |

## Syncing

The X1 shows itself over Bluetooth for **60 s at most**, and only then. The app answers by itself, also when it is closed. It happens:

- at the switch-on, and once more just before it switches off;
- when the cable goes in, and when it comes out;
- while charging: at 80 %, every 10 min past it, and when it is full;
- at the morning start;
- **at a double click**, when you want one now. The X1 must be on, or on the cable.

**To the X1** go the time, a rounded place, the orbits it lacks, its battery table and charging curve, the morning start, and whether it may make a noise.
**From it** come its charge and the battery's log. Never a track, never a position.

It takes about a second when nothing is new and 5 to 15 s for all the orbits. Before that the app looks for newer orbits on the internet, for 10 s at most.

**The orbits** are why the X1 starts fast. The app's dial shows how long the ones on the X1 last: three days for GPS, GLONASS and BeiDou, seven for Galileo. After
that it still works, but its first position may take minutes. So before a trip without internet, sync on the day you leave.

## The morning start

Tick **Morning start** in the app, set a time and for how many days. The X1 then switches itself on each day at that time, vibrates once, long, and logs.

It is made for a trip. At its start you know how many days it lasts, and the morning rush is when switching the logger on is forgotten: set once, the X1 starts by itself every morning. The number of days is its end, so the X1 does not go on starting, and run its battery flat, once you are home.

- A change reaches the X1 **at its next sync**. The card says so until then.
- It keeps to the phone's local time, also through a change to or from summer time. After a journey to another time zone it follows once the X1 has synced there.
- **The button and the cable never undo it**: look at the charge, plug the X1 in or out, switch it on and off as you like.
- ⚠️ **After new firmware, or a battery run flat, let the X1 find one position**, then switch it off. A sync alone sets the morning start too, but until that first position a look at the charge can undo it.
- It does not switch the X1 off in the evening.

## Charging and the battery

Any USB port or charger will do. Charging does not switch the X1 on or off, and it can log while it charges.

**A new battery takes 107 minutes from empty to 80 %, and 188 to full**, from a supply that gives the 0.55 A the X1 takes at most. A stronger charger is no faster, a USB port held to 0.5 A is a few minutes slower, and a weaker one, such as a hub without its own power, slower still. The last tenth takes almost an hour of the 188 minutes. It then logs for about 53 hours, at some 20 °C.

### 20 to 80 %

A lithium battery lasts longest between 20 and 80 %. The **nag** looks after the upper end: past 80 % the light flashes without a pause until you unplug the X1. It beeps
too, but it asks the phone first, and stays silent if the phone is in Do Not Disturb. If no phone answers, it beeps.

- **To stop it**, unplug the X1. Or untick **Charge: nag when over 80 %**, or tap **Nag off** on the notification, and double-click the X1 so that it hears of it.
- **To charge to full** on purpose, untick it before you plug in. It ticks itself again once the X1 is full or unplugged.

### The hours left

The app shows how long the X1 can go on logging until it switches itself off, at 3.3 V: that is its 0 %. While it logs, the app counts the hours and the percent down from the last sync.
Under 12 hours it warns you to charge.

**In the cold** a battery gives less. The app takes the lowest temperature forecast for the next 12 hours and shows those hours under the plain ones: 95 % of them at 10 °C, 90 %
at 0 °C, 80 % at −10 °C. It is careful rather than exact, and a mountain is colder than the forecast's place.

### How it learns your battery

The X1 keeps a log of its battery's voltage and temperature. From it the app works out, after every sync, how many hours of logging each small step of voltage is worth, and how long
each part of a charge takes. It averages the last 10 times, none older than 90 days. Until your own battery has been through a part, a new X1's measured figures stand in.

### As it ages

- **Health** is what the battery holds now, as a percent of a new one's 1100 mAh. A new one may read a little under or over 100 %.
- **From full** is its hours of logging, over the years.
- An older battery holds less, so it fills sooner, but its last part fills more slowly. **The time to charge it may hardly change** while the hours of logging fall. Go by the hours.
- Daily use between 20 and 80 % keeps the middle right by itself. **A full charge and a full run** once in a while measure both ends again.
- On an older battery never charged full with this app, the percent may run ahead near the top and wait at 99 % until the charger is done. One full charge puts it right.

⚠️ The battery cannot be replaced: the case is sealed.

## The tracks

Plugged into a computer, the X1 shows a drive named `X1 LOGGER`. It can be read but not changed, so nothing can be deleted by mistake.

| file | |
|---|---|
| `NMEA`, a folder | the tracks, `X1_2026-06-01_081500.nmea` and so on: a position a second, each file named by its first one. **All times are UTC**. These have everything: **keep them** |
| `GPX`, a folder | the same tracks again as GPX, for maps and photo programs. Copy the folder you need |
| `X1_battery.csv` | the battery's log |
| `X1_PIN_123456.txt` | the PIN for pairing. The file is empty |
| `X1_MAC_xx-xx-xx-xx-xx-xx.txt` | the X1's Bluetooth address, which tells one X1 from another in the app. The file is empty |

- A new file begins at every switch-on and at 00:00 UTC.
- The drive shows the files **as they were when the cable went in**. The X1 may go on logging; plug it in again to see the rest.
- The X1 holds about 16 days of driving, 20 of walking or 73 of lying still, without a break; at 10 hours a day, 2.4 times as long. When it is full, the oldest file goes, whole.
- The drive shows the newest 1000 tracks. Copying all of it copies every track twice.
- **A full day is about 19 MB as NMEA and 14 MB as GPX**, whatever you did. The files are bigger than the X1's 8 MB of memory because it keeps them packed and writes the text out as you copy:
  see [How much it holds](../README.md#how-much-it-holds). A full day of NMEA takes about a minute to copy.
- In the NMEA files each position comes as `RMC`, `GGA` and `GST` sentences, with the air pressure in a line of the logger's own, `$PX1BA,<time>,<hPa>`. Most track
  programs read them and skip what they do not know.
- The GPX files are plain GPX 1.1: position, height, time, satellites and HDOP. GPX has no field for the speed, the course, the error estimate and the air pressure, so those are in
  the NMEA files alone. Where the X1 had no position for more than a minute the track is cut, so that a map draws no straight line across.

## Procedures

### A new phone, or the app installed again

1. On the old phone: ⋮ → **Export all battery logs**, and keep the file as it is. A file saved again by a spreadsheet may be refused.
2. On the old phone: ⋮ → **Unpair the X1**, so that it does not answer the X1 [while the new one pairs](#3-pairing).
3. On the new one: install the app, pair the X1 with its PIN, then ⋮ → **Load battery logs**.

The file holds the battery logs of **every X1** the phone was ever paired with, so all that the app has learnt about their batteries comes back: the hours of
logging, the charging curve, the health and how it aged. The pairing, the list of charges, the sync log, the nag and the morning start are not in it: set the last two again. The X1 keeps **one** phone: the new one
replaces the old.

### A second X1

⋮ → **Unpair the X1**, then pair the other. Before Android 16 the app cannot take the X1 out of the phone's Bluetooth settings: it says so, and you forget it there yourself. The app keeps the data of each X1 apart, and finds the first one's again when you pair it back.

### New firmware

1. **Copy the tracks off first.**
2. Flash as in [Installing](#1-the-firmware). The tracks, the battery's log and the pairing stay, unless the release says otherwise.
3. The app needs updating only if the release says so, or if it reports that the two do not understand each other. Install it [as before](#2-the-app), over the old one. If Android refuses, the two are signed with different keys, as an app you built and one from the releases are: do
   [the steps for a new phone](#a-new-phone-or-the-app-installed-again), uninstalling the old one in between.

### Back to Meshtastic

The same way, with Meshtastic's own `.uf2` for the X1. Copy the tracks off first.

## When something goes wrong

| what happens | what to do |
|---|---|
| **It will not switch on**, three short vibrations | the battery is empty. Charge it |
| **It searches and searches** | go under open sky, away from buildings, and sync by a double click. Without orbits the first position can take minutes |
| **The app does not sync** | double-click the X1 near the phone |
| **"The X1 did not answer in time"** | double-click it to try again |
| **"The phone is no longer paired with the X1"** | unpair in the app, then pair again with the PIN |
| **"The X1's firmware is too old"** or **"This app is too old"** | update the one it names to the [latest release](https://github.com/sigfridvonshrink/meshtracker-x1-logger/releases/latest) |
| **"The X1 refused the sync"** | double-click it to try again |
| **The PIN is refused** | read it again from the drive: it changes after every try |
| **Android never asks for the PIN** | look in the notifications: some phones ask there. If another phone is paired with the X1 and near, unpair it there |
| **No sync after a *Force stop*** of the app in Android's settings | open the app once: Android starts nothing of a stopped app until you do. Swiping the app away is not that, and does no harm |
| **It beeps every second** and flashes red | the track cannot be written. Switch it off and on. If it comes back, the X1's memory is failing: copy the tracks off |
| **It does not react at all** | wait a minute: a watchdog restarts it by itself, and a track goes on in a new file. Then hold the button 3 s |
| **It still does not react** | hold the button with the cable in until the light is white, for up to a minute, and flash the firmware again. The tracks stay |
| **A track is missing** | the drive shows the files as they were at the plug-in. Unplug it and plug it in again |

For a closer look, the X1 answers over the serial port that appears beside the drive (115200 baud): send `i` and Enter for its state.

## What leaves the phone

- **To MediaTek**: requests for its three orbit files, at every sync and every 6 hours. No place is in them.
- **To Open-Meteo**: the phone's place, rounded to about 10 km, for the temperature forecast, once an hour at most and only after a sync. By its own terms Open-Meteo keeps its server's logs, places among
  them, for 90 days. *Weather data by [Open-Meteo.com](https://open-meteo.com/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).*
- **To the X1**: the same rounded place. It keeps it in memory only, and never writes it down.

The tracks never reach the phone over Bluetooth: they leave the X1 by the cable only. The battery's log stays on the phone unless you export it.
