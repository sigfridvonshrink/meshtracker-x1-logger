// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

// The how-to's text (spec/app.md RUL-app_howto_says_the_specs, RUL-app_howto_same_commit): what the two SPECs say and nothing else. A change to a
// light, beep, vibration, window or message changes it in the same commit.
sealed class Block {
    data class Head(val text: String) : Block()
    data class Para(val text: String) : Block()
    data class Item(val lead: String, val text: String) : Block()
    data class Light(val pattern: Pattern, val name: String, val text: String) : Block()
    data class Link(val text: String, val url: String) : Block()
}

data class Section(val title: String, val blocks: List<Block>)

object HowTo {
    private fun head(t: String) = Block.Head(t)
    private fun para(t: String) = Block.Para(t)
    private fun item(lead: String, t: String) = Block.Item(lead, t)
    private fun light(p: Pattern, name: String, t: String) = Block.Light(p, name, t)

    val sections = listOf(
        Section("Start here", listOf(
            para("The X1 records one position a second and keeps it on itself. This app gives it what it needs to start fast: " +
                "the satellites' orbits, the time and a rough place. There is nothing to press for that in the app: the X1 calls, the app answers."),
            item("1. Pair", "Plug the X1 into a computer and switch it on. On its USB drive, X1 LOGGER, an empty file has the PIN in its name: " +
                "X1_PIN_ and six digits. Double-click the X1, tap Pair in the app, choose the X1, and type the PIN when Android asks, in a window or a notification. " +
                "The PIN is new at every start of the X1 and after every pairing tried: after a wrong one, read it again, as the file's name has changed. " +
                "The app says so when a pairing is not finished, and asks for the PIN again."),
            item("2. Allow what it needs", "The app's Set-up card lists what is still missing, and goes when nothing is."),
            item("Nearby devices", "Without it the app cannot reach the X1 at all."),
            item("Notifications", "A failed sync and the X1's charge are told there."),
            item("Approximate location, then all the time", "The X1's fast start and the forecast need it, and the sync runs with the app closed. The app never asks for the precise one."),
            item("3. The first sync", "It follows the pairing at once. After that the app syncs by itself whenever the X1 shows itself near the phone. " +
                "To sync now, double-click the X1."),
            item("4. The first full run", "The hours left are an estimate, marked ~, until the X1's own battery has been measured from full to empty. " +
                "Do that once: untick the nag, charge the X1 to full, unplug it, switch it on and let it log until it switches itself off. " +
                "It syncs as it does; if the phone was away, plug the X1 in near it. The app works out the battery table by itself, " +
                "and the X1 has it at the next sync."),
            para("The X1 keeps one phone: another phone paired with the PIN replaces the one before. " +
                "While the one before is near, it answers the X1 first and the new one cannot pair: unpair the X1 there. " +
                "⋮ → Unpair the X1 also removes it from the phone's Bluetooth settings; before Android 16 it cannot, and asks you to forget the X1 there."),
            para("Unpairing makes the app forget which orbits the X1 holds and when it last synced; the next sync brings both back. " +
                "The battery log, the battery table, the charges and the sync log stay on the phone. The app keeps them apart for each X1: " +
                "pair the same one again, even after another, and it goes on with its own. A new X1 starts empty."),
            para("All of that is on this phone alone. To keep it through a new phone or a new installation of the app, choose ⋮ → Export all battery logs before, " +
                "keep the file, and choose ⋮ → Load battery logs after. The battery table and the health come back with the logs. " +
                "The list of charges and the sync log do not. The nag and the morning start are set again by hand, and the X1 is paired again with its PIN."),
        )),
        Section("The button", listOf(
            item("Hold 3 s, X1 off", "Switches on: one long vibration. Three short ones: the battery is empty, and it stays off."),
            item("Hold 3 s, X1 on", "Two short vibrations at 3 s: let go. The X1 closes the track file and switches off. One last sync follows, 60 s at most, " +
                "the light flashing white twice a second meanwhile."),
            item("Short press, X1 off", "Shows the charge once, in slow red pulses."),
            item("Short press, X1 on", "Shows the charge once too, and at once after it the light of what the X1 is doing. Also while it waits for the phone."),
            item("Double click", "Opens a sync, 60 s at most. The X1 must be on, or on the cable. While it already waits for the phone, it has a full 60 s again."),
            item("Held while the cable goes in", "Opens the bootloader's drive, for new firmware. If the X1 was logging, it closes the track file first."),
            para("The cable switches nothing on or off. An empty battery does: the X1 closes the track file and switches off, as the button does."),
        )),
        Section("The lights", listOf(
            para("Each pattern has its own count or pace, so you do not need the colour to tell them apart. " +
                "In the pictures, the dot is the light at its true pace. The strip is the same pattern laid out in time, and the line crossing it is now."),
            head("On"),
            para("The flashes repeat every 10 s on battery, as in the pictures, and every 3 s on the cable. While the battery is low, two lights take turns: " +
                "one group of flashes tells what the X1 is doing, the next that the battery is low, and so on. Only \"The track cannot be written\" takes the place of everything."),
            light(Pattern.WRITE_ERROR, "The track cannot be written", "Red, flashing without pause, five times a second, with a beep each second."),
            light(Pattern.BATTERY_LOW, "Battery low", "Red, one slow pulse as in the charge's light, in turn with the light of what the X1 is doing: on battery you see each every 20 s. From below 10 % until it is back at 13 %."),
            light(Pattern.SEARCHING, "Searching for satellites", "Green, one long flash, on the cable too. No position for 3.5 s."),
            light(Pattern.BEST, "Logging, best accuracy", "Blue, two short flashes. More than half of the positions since the last flash were good to 2.5 m, " +
                "by the receiver's own estimate."),
            light(Pattern.LOGGING, "Logging", "Green, one short flash."),
            head("Off, on the cable"),
            para("The charge shows as slow red pulses in groups, each pulse swelling and fading in a second. Count them:"),
            light(Pattern.CHARGE_1, "One pulse", "Below 20 %."),
            light(Pattern.CHARGE_2, "Two pulses", "From 20 %."),
            light(Pattern.CHARGE_3, "Three pulses", "From 40 %."),
            light(Pattern.CHARGE_4, "Four pulses", "From 60 %."),
            light(Pattern.CHARGE_5, "Five pulses", "From 80 %. A short press shows it; on the cable the next one takes its place."),
            light(Pattern.NAG, "Past 80 %: unplug it", "Red, flashing without pause, five times in 2 s. With the nag off it flashes too, until the X1 is full; with the nag on, until you unplug it."),
            light(Pattern.STEADY, "Full, with the nag off", "Green without a break. Only an X1 that is off shows this; one that is on flashes."),
            para("Off and unplugged, the X1 is dark."),
            head("Syncing"),
            para("These take the place of the lights above while the X1 is in touch with the phone."),
            light(Pattern.WAITING, "Waiting for the phone", "White, one short flash every second. With no phone it stops after 60 s; that is no error."),
            light(Pattern.LEAVING, "Waiting for the phone, switching off", "White, two short flashes every second, after the two short vibrations of a switch-off. " +
                "The X1 goes dark when that last sync is done, or after 60 s."),
            light(Pattern.RECEIVING, "The sync is running", "Blue and green in turn, about four times a second, never dark. When it stops, all went well."),
            light(Pattern.PUSH_ERROR, "The sync had an error", "Red, flashing four times a second for 3 s, then the light from before."),
            para("When the charge itself opens a sync (at 80 %, every 10 min past it, when full), the light does not change."),
        )),
        Section("The vibrations and the beeps", listOf(
            head("Vibrations"),
            para("The X1 vibrates only as it switches on or off, or when it is too empty to switch on."),
            item("One long", "Switched on, by the 3 s hold or the morning start."),
            item("Two short", "Switching off, by the 3 s hold or because the battery is empty. With the hold they come at the 3 s mark, so let go."),
            item("Three short", "The battery is empty; the X1 stays off."),
            para("A short press never vibrates, with the X1 on or off."),
            head("Beeps"),
            item("One each second", "The track cannot be written."),
            item("Two every minute", "The nag: the charge is past 80 %."),
            item("Five every 10 s", "The nag, past 85 %."),
            head("The nag"),
            para("It sounds only on the cable with the X1 off, never below 80 %, and only until you unplug it. Before it makes a noise the X1 asks the phone, " +
                "at 80 % and every 10 min after. It stays silent if the phone is in Do Not Disturb or the nag is unticked. If no phone answers, it sounds."),
            para("To stop it, unplug the X1. Or untick \"Charge: nag when over 80 %\", or tap Nag off on the notification; the X1 hears of it at its next sync, " +
                "so double-click it; a click among the beeps is taken. The nag ticks itself again once the X1 is full or unplugged. The red light goes on flashing until you unplug the X1; " +
                "with the nag off, only until it is full, and then it is green without a break."),
        )),
        Section("Syncing", listOf(
            head("When"),
            para("The X1 shows itself over Bluetooth for 60 s at most, and only then. A double click, the cable or a switch-on while it waits starts the 60 s again, " +
                "and a pairing begun in time has 30 s more. It does so:"),
            item("At the switch-on", "and once more just before it switches off."),
            item("At a double click", "with the X1 on, or on the cable."),
            item("At the cable", "when it goes in and when it comes out."),
            item("While charging", "at 80 % and every 10 min past it, with the X1 off; and when it is full."),
            item("At the morning start", "if you ticked it: the X1 switches itself on at the time you set, for the number of days you set. " +
                "It follows the phone's time zone. Each sync tells the X1 the zone's next clock change ahead, so the start stays at the same local time through it. " +
                "After travel to another zone it follows once the X1 has synced there. A change you make to the morning start reaches the X1 at the next sync. " +
                "The button and the cable never undo it. After new firmware, or a battery run flat, let the X1 find one position first: until then a look at the charge can undo it."),
            para("Each of these opens a window: the 60 s in which the app can sync. One that follows another at once, as when you unplug the X1 during a sync, is synced too."),
            head("What goes to the X1"),
            para("The time, the rounded place, the orbits it lacks, the battery table, the charging curve, the morning start with the next clock change, and whether it may make a noise. " +
                "The app first looks for newer orbits on the internet, for 10 s at most, then sends the newest it has."),
            head("What comes back"),
            para("Its battery, its last charge, and the battery log since the last sync. Never a track, never a position."),
            head("How long"),
            para("About a second when the X1 is up to date, 5 to 15 s for all the orbits, and the look on the internet before that."),
            head("The orbits"),
            para("With good orbits and the time, the X1 finds its position fast after a switch-on. The dial shows how long the orbits on the X1 last: one ring for each file. " +
                "Tap the list under it for the dates."),
            head("When it fails"),
            para("The X1 flashes red for 3 s. The phone shows a notification that says what happened and what to do, and the sync log a line with \"!\"."),
            item("The X1 did not answer in time, or the link was lost", "Double-click the X1 to try again."),
            item("The phone is no longer paired with the X1", "Unpair in the app, then pair again with the PIN."),
            item("No sync after a Force stop of the app", "Open the app once. Android starts nothing of an app stopped in its settings until then; swiping the app away is not that."),
            item("The X1 refused the sync", "If its firmware or the app is too old for the other, the message says which to update. Otherwise double-click the X1 to try again."),
            para("The X1 takes a set of orbits whole or not at all, so it still has the one from before. " +
                "If only the battery log was cut short, that too shows \"!\" and a notification, but the orbits stay taken: what came of the log is kept, and the next sync goes on from there."),
        )),
        Section("The battery", listOf(
            item("20 to 80 %", "The range to keep the battery in. The nag is there for the upper end."),
            item("The hours left", "How long the X1 can go on logging until it switches itself off, at 3.3 V: that is its 0 %. While the X1 is logging, the app counts them and the percent down from the last sync; " +
                "with the X1 off or on the cable, it counts nothing down. It warns you to charge when they are under 12 h, the X1 is off the cable and the last sync is under a day old. " +
                "With a forecast, the warning goes by the hours in the cold."),
            item("In the cold", "A cold battery gives less. The app takes the lowest temperature forecast for the next 12 h and shows those hours under the plain ones: " +
                "at 10 °C 95 % of them, at 0 °C 90 %, at −10 °C 80 %. It is careful rather than exact. The forecast is for the rounded place; a mountain above it is colder. " +
                "\"No forecast\" means it has none for the 12 h ahead."),
            item("The table", "Turns the battery's voltage into a percent and its hours. A new X1 starts with the one measured on a new X1, until the app has worked one out. The battery card says which one is in use."),
            item("How it is worked out", "By itself, after every sync, from the X1's battery log: how many hours of logging the voltage took to fall through each small step. " +
                "Each step is the average of its last 10 crossings, none older than 90 days. A step crossed only longer ago keeps its newest value, " +
                "scaled by how the others have changed since. A step never crossed is a new X1's, scaled as the measured ones differ; the battery card says which. " +
                "The first 30 min after unplugging or switching on are left out, as the voltage is still settling, and measurements in the cold are corrected to 20 °C."),
            item("The charging curve", "On the cable the charger lifts the voltage, so the table does not fit there. The X1 follows a curve instead: how long the charging takes from empty to full, and the cable's voltage on the way. " +
                "The app works it out with the table, from the charges in the battery log that gained 5 % or more with the X1 off. Each part of it is the average of the last 10 charges through it, none older than 90 days; " +
                "a part charged only longer ago keeps its latest charge. The app starts from the curve of a new X1, measured; until a charge has gone through a part, that one's is used. Below 76 % it is scaled as the other parts have changed; above, where charging slows down, it keeps the new X1's time, because that end gets longer with age while the rest gets shorter. So on an older battery that was never charged full with this app, the percent may run ahead near the top and wait at 99 % until the charger is done. One full charge puts it right. " +
                "The battery card shows the time from empty to full, marked ~ while no charge has gone through some part, and how far the curve lies above the table at 50 %. Both, with the hours from full, show the battery ageing."),
            item("A full run", "From full until the X1 switches itself off, with no cable in between, over one day or several. It is the only thing that measures the top and the bottom of the battery. " +
                "Do one for a new X1. A later one, once in a while, measures them again as the battery ages; daily use keeps the middle right by itself."),
            item("The health", "What the battery holds now, as a percent of a new one's 1100 mAh. It is computed, so a new battery may read a little under or over 100 %."),
            item("The cycles", "All charges added up as full ones. A charge of less than 5 % is not counted."),
            item("The battery log", "Voltage, temperature and state over the battery's life. ⋮ → Export all battery logs saves or shares them as one table (CSV), " +
                "from every X1 ever paired with this phone. ⋮ → Load battery logs takes the same file back, on this phone or another: it adds the lines missing here " +
                "and deletes none, so loading a file twice changes nothing. Keep the file as it was exported: one saved again by a spreadsheet may be refused. Its first column is the X1's Bluetooth address, which never changes; the X1's card in the app and the MAC file on its drive show it."),
        )),
        Section("The tracks", listOf(
            para("The tracks leave the X1 by the cable only. Plugged into a computer, it shows a USB drive, X1 LOGGER, that can be read but not changed."),
            item("The NMEA folder", "The tracks, X1_date_time.nmea, with everything: one position a second, each file named by its first one. All times are UTC. A new file begins at every switch-on and at 00:00 UTC. Keep these."),
            item("The GPX folder", "The same tracks again as GPX, for maps and photo programs: position, height and time. Copy the folder you need."),
            item("X1_battery.csv", "The battery log."),
            item("X1_MAC_ and the X1's Bluetooth address", "Tells which X1 this is, as the app and its export name it. The file is empty."),
            item("X1_PIN_ and six digits", "The PIN for pairing. The file is empty."),
            para("The drive shows the files as they were when the cable went in. The X1 goes on logging; plug it in again to see the rest. " +
                "It shows the newest 1000 tracks."),
            para("When the X1 is full, the oldest file goes, whole. Without a break it holds about 73 days lying still, 20 days walking or 16 days driving. " +
                "At 10 h a day, 2.4 times as long."),
        )),
        Section("What leaves the phone", listOf(
            item("To MediaTek", "Requests for its three orbit files, at every sync and every 6 h. No place is in them."),
            item("To the X1", "The phone's approximate place, rounded to about 10 km before it is used. The X1 keeps it in memory only and never writes it down."),
            item("To Open-Meteo", "The same rounded place, for the temperature forecast, after a sync and once an hour at most. By its own terms Open-Meteo keeps its server's logs, " +
                "places among them, for 90 days."),
            para("The tracks never reach the phone over Bluetooth: they leave the X1 by the cable only. The battery log stays on the phone unless you export it."),
            Block.Link("Weather data by Open-Meteo.com", "https://open-meteo.com/"),
            Block.Link("Its licence: CC BY 4.0", "https://creativecommons.org/licenses/by/4.0/"),
        )),
        Section("The protocol", listOf(
            para("For the curious. Bluetooth Low Energy: one service with two characteristics. The phone writes to push, and the X1 answers on result. " +
                "Both need an encrypted link paired with the PIN (LE Secure Connections). Nothing can be read from the X1 by asking."),
            para("This is version ${X1.VERSION}. App and X1 speak no other: firmware and app from 2.0.0 on."),
            head("In the order of a sync"),
            item("01, phone", "The header: version, time, rounded place, the orbit files held with their sizes and checksums, the morning start, the time zone's next clock change, whether noise is allowed, " +
                "and how much of the battery log the app has."),
            item("81, X1", "Which files it wants, its battery, its charge and what opened this sync, the checksums of the table and the charging curve it uses, where its battery log goes on, and its firmware's version."),
            item("02, phone", "A piece of a file, up to 238 bytes."),
            item("82, X1", "A file's result: taken, checksum wrong, too big or incomplete."),
            item("04, phone", "The battery table, sent only if the X1's is another."),
            item("86, X1", "The table's receipt: taken, or refused as damaged."),
            item("06, phone", "The charging curve, sent only if the X1's is another."),
            item("87, X1", "The curve's receipt, as the table's."),
            item("03, phone", "The phone's end."),
            item("85, X1", "The battery log, up to 29 lines in a message, with a checksum on each line and on the whole."),
            item("05, phone", "The log's receipt: everything before this line is checked and stored. What was lost or damaged is sent again."),
            item("83, X1", "Done. Both hang up."),
            item("84, X1", "In place of 81: refused, with the version of the protocol the X1 speaks and its firmware's."),
        )),
    )
}
