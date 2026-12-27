// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.ZoneOffset

// What each section of the how-to has to tell, and the one word for a push in all the texts that need no phone.
class MoreHowToTest {
    private fun said(b: Block) = when (b) {
        is Block.Head -> b.text
        is Block.Para -> b.text
        is Block.Item -> "${b.lead}: ${b.text}"
        is Block.Light -> "${b.name}: ${b.text}"
        is Block.Link -> b.text
    }

    private fun blocks(title: String) = HowTo.sections.single { it.title == title }.blocks
    private fun text(b: List<Block>) = b.joinToString("\n") { said(it) }
    private fun leads(b: List<Block>) = b.filterIsInstance<Block.Item>().map { it.lead }
    private fun item(title: String, lead: String) = blocks(title).filterIsInstance<Block.Item>().single { it.lead == lead }.text

    // What stands under a heading, up to the next.
    private fun under(title: String, head: String): List<Block> {
        val b = blocks(title); val at = b.indexOf(Block.Head(head)); assertTrue(head, at >= 0)
        return b.drop(at + 1).takeWhile { it !is Block.Head }
    }

    private fun assertSays(text: String, vararg parts: String) { for (p in parts) assertTrue("\"$p\" in: $text", p in text) }

    // TST-howto_start_here_tells: Start here tells the pairing by the cable, the PIN's file and its change at every try, the first sync, the first full run and the logs kept through a change of phone. Verifies RUL-app_howto_start_here.
    @Test fun startHere() {
        val b = blocks("Start here")
        for (n in listOf(Need.NEARBY, Need.NOTIFICATIONS, Need.PLACE)) assertTrue(n.title, leads(b).any { it.startsWith(n.title) })
        assertTrue(leads(b).any { it.startsWith(Need.PLACE.title) && it.endsWith("all the time") })
        assertSays(item("Start here", "1. Pair"), "Plug the X1 into a computer", "USB drive", "X1_PIN_ and six digits", "The PIN is new at every start of the X1 and after every pairing tried")
        assertSays(item("Start here", "3. The first sync"), "follows the pairing at once")
        assertSays(item("Start here", "4. The first full run"), "Do that once", "charge the X1 to full", "let it log until it switches itself off")
        val phone = b.filterIsInstance<Block.Para>().single { "new phone" in it.text }.text
        assertSays(phone, "Export all battery logs before", "Load battery logs after")
    }

    // TST-howto_button_every_press: The button's section has the 3 s hold and the short press, each with the X1 off and on, the double click and the hold while the cable goes in, and says what each does. Verifies RUL-app_howto_button.
    @Test fun theButton() {
        assertEquals(
            listOf("Hold 3 s, X1 off", "Hold 3 s, X1 on", "Short press, X1 off", "Short press, X1 on", "Double click", "Held while the cable goes in"),
            leads(blocks("The button")),
        )
        assertSays(item("The button", "Hold 3 s, X1 off"), "Switches on")
        assertSays(item("The button", "Hold 3 s, X1 on"), "switches off")
        assertSays(item("The button", "Short press, X1 off"), "Shows the charge once")
        assertSays(item("The button", "Short press, X1 on"), "Shows the charge once")
        assertSays(item("The button", "Double click"), "Opens a sync")
        assertSays(item("The button", "Held while the cable goes in"), "bootloader's drive")
    }

    private val paces = mapOf(
        Pattern.WRITE_ERROR to "without pause, five times a second",
        Pattern.BATTERY_LOW to "one slow pulse",
        Pattern.SEARCHING to "one long flash",
        Pattern.BEST to "two short flashes",
        Pattern.LOGGING to "one short flash",
        Pattern.CHARGE_1 to "One pulse", Pattern.CHARGE_2 to "Two pulses", Pattern.CHARGE_3 to "Three pulses", Pattern.CHARGE_4 to "Four pulses", Pattern.CHARGE_5 to "Five pulses",
        Pattern.NAG to "without pause, five times in 2 s",
        Pattern.STEADY to "without a break",
        Pattern.WAITING to "one short flash every second",
        Pattern.LEAVING to "two short flashes every second",
        Pattern.RECEIVING to "in turn, about four times a second, never dark",
        Pattern.PUSH_ERROR to "four times a second for 3 s",
    )

    // TST-howto_lights_count_and_pace: Every state of the light, the sync's and the charge's pulses among them, stands in the lights' section with its own count or pace in words. Verifies RUL-app_howto_lights.
    @Test fun everyLightsCountAndPace() {
        assertEquals(Pattern.entries.toSet(), paces.keys)
        val lights = blocks("The lights").filterIsInstance<Block.Light>()
        assertEquals(Pattern.entries.size, lights.size)
        for ((p, words) in paces) assertSays(said(lights.single { it.pattern == p }), words)
        assertEquals(paces.size, paces.values.toSet().size)
        assertSays(text(under("The lights", "On")), "every 10 s on battery", "every 3 s on the cable") // the groups' own pace
        assertSays(text(under("The lights", "Off, on the cable")), "slow red pulses in groups, each pulse swelling and fading in a second")
    }

    // TST-howto_lights_without_colour: No two lights of different colours are lit at the same times, and each light's words still tell a count or a pace with the colours taken out. Verifies RUL-app_howto_lights_not_colour.
    @Test fun neverByColourAlone() {
        fun lamps(p: Pattern) = p.stretches().map { it.lamp }.toSet()
        fun times(p: Pattern) = p.spanMs to p.stretches().map { it.startMs to it.endMs }
        for (p in Pattern.entries) for (q in Pattern.entries) if (lamps(p) != lamps(q)) assertFalse("$p and $q", times(p) == times(q))
        val colours = Regex("\\b(red|green|blue|white)\\b", RegexOption.IGNORE_CASE)
        val count = Regex("\\b(one|two|three|four|five)\\b.*\\b(flash|flashes|pulse|pulses|times)\\b|without a break", RegexOption.IGNORE_CASE)
        for (l in blocks("The lights").filterIsInstance<Block.Light>()) assertTrue(l.name, count.containsMatchIn(said(l).replace(colours, "")))
    }

    // TST-howto_each_count_and_its_meaning: The three vibrations and the three beeps each stand with their count and what it says. Verifies RUL-app_howto_vibrations_beeps.
    @Test fun vibrationsAndBeeps() {
        val s = "The vibrations and the beeps"
        assertEquals(listOf("One long", "Two short", "Three short"), leads(under(s, "Vibrations")))
        assertSays(item(s, "One long"), "Switched on"); assertSays(item(s, "Two short"), "Switching off"); assertSays(item(s, "Three short"), "The battery is empty", "stays off")
        assertEquals(listOf("One each second", "Two every minute", "Five every 10 s"), leads(under(s, "Beeps")))
        assertSays(item(s, "One each second"), "The track cannot be written"); assertSays(item(s, "Two every minute"), "The nag", "past 80 %"); assertSays(item(s, "Five every 10 s"), "The nag", "past 85 %")
    }

    // TST-howto_nag_when_and_how_to_stop: Under The nag stand when it sounds, when it stays silent and the ways to stop it. Verifies RUL-app_howto_nag.
    @Test fun theNag() {
        val (sounds, stop) = under("The vibrations and the beeps", "The nag").map { said(it) }
        assertSays(sounds, "only on the cable with the X1 off", "never below 80 %", "only until you unplug it", "silent if the phone is in Do Not Disturb or the nag is unticked")
        assertSays(stop, "To stop it, unplug the X1", "untick \"Charge: nag when over 80 %\"", "tap Nag off on the notification")
    }

    // TST-howto_what_opens_a_window: Under When stand the window's 60 s and every cause that opens one. Verifies RUL-app_howto_sync_windows.
    @Test fun whatOpensAWindow() {
        val b = under("Syncing", "When")
        assertSays(text(b), "over Bluetooth for 60 s at most")
        assertEquals(listOf("At the switch-on", "At a double click", "At the cable", "While charging", "At the morning start"), leads(b))
        assertSays(item("Syncing", "At the switch-on"), "just before it switches off")
        assertSays(item("Syncing", "At the cable"), "when it goes in and when it comes out")
        assertSays(item("Syncing", "While charging"), "at 80 % and every 10 min past it", "when it is full")
    }

    // TST-howto_what_goes_each_way: Under What goes to the X1 stand the seven things sent, and under What comes back its battery and the battery log. Verifies RUL-app_howto_sync_each_way.
    @Test fun whatGoesEachWay() {
        assertSays(
            text(under("Syncing", "What goes to the X1")),
            "The time", "the rounded place", "the orbits", "the battery table", "the charging curve", "the morning start", "whether it may make a noise",
        )
        assertSays(text(under("Syncing", "What comes back")), "Its battery", "the battery log")
    }

    // TST-howto_a_failed_sync: Under When it fails stand the X1's red flashing for 3 s, the phone's notification and the sync log's "!". Verifies RUL-app_howto_sync_failed.
    @Test fun aFailedSync() =
        assertSays(text(under("Syncing", "When it fails")), "The X1 flashes red for 3 s", "The phone shows a notification", "the sync log a line with \"!\"")

    // TST-howto_battery_tells: The battery's section has the 20 to 80 %, the hours left, how the table is worked out, the full run and when to do it, the health and the logs. Verifies RUL-app_howto_battery.
    @Test fun theBattery() {
        val s = "The battery"
        val asked = listOf("20 to 80 %", "The hours left", "How it is worked out", "A full run", "The health", "The battery log")
        assertEquals(asked, leads(blocks(s)).filter { it in asked })
        assertSays(item(s, "20 to 80 %"), "The range to keep the battery in")
        assertSays(item(s, "The hours left"), "go on logging until it switches itself off")
        assertSays(item(s, "How it is worked out"), "from the X1's battery log", "average of its last 10 crossings")
        assertSays(item(s, "A full run"), "From full until the X1 switches itself off", "Do one for a new X1", "once in a while")
        assertSays(item(s, "The health"), "percent of a new one's 1100 mAh")
        assertSays(item(s, "The battery log"), "Export all battery logs", "Load battery logs")
    }

    // TST-howto_tracks_tells: The tracks' section says they leave by the cable only, names each folder and file of the drive, and says that the oldest file goes when it is full. Verifies RUL-app_howto_tracks.
    @Test fun theTracks() {
        val b = blocks("The tracks")
        assertSays(text(b), "The tracks leave the X1 by the cable only", "When the X1 is full, the oldest file goes, whole")
        assertEquals(listOf("The NMEA folder", "The GPX folder", "X1_battery.csv", "X1_MAC_ and the X1's Bluetooth address", "X1_PIN_ and six digits"), leads(b))
    }

    // TST-howto_what_leaves_the_phone: What leaves the phone is told for MediaTek, the X1 and Open-Meteo, with the place rounded to about 10 km and Open-Meteo's logs kept for 90 days. Verifies RUL-app_howto_leaves_phone.
    @Test fun whatLeavesThePhone() {
        val s = "What leaves the phone"
        assertEquals(listOf("To MediaTek", "To the X1", "To Open-Meteo"), leads(blocks(s)))
        assertSays(item(s, "To MediaTek"), "orbit files")
        assertSays(item(s, "To the X1"), "approximate place, rounded to about 10 km")
        assertSays(item(s, "To Open-Meteo"), "The same rounded place", "By its own terms Open-Meteo keeps its server's logs, places among them, for 90 days")
    }

    // TST-howto_protocol_version: The protocol's section names version 4, the one the app speaks, and says that no other is spoken. Verifies RUL-app_howto_protocol.
    @Test fun theProtocolsVersion() {
        assertEquals(4, X1.VERSION)
        assertSays(text(blocks("The protocol")), "This is version 4. App and X1 speak no other")
    }

    // TST-sync_is_the_one_word: No text of the how-to, the needs, the failures, the charge, the table or the screen's words says push, but for the how-to's one naming of the characteristic (the words written in the Ui files and Notify.kt are seen on the phone only). Verifies RUL-app_one_word_sync.
    @Test fun syncIsTheOneWord() {
        val push = Regex("push", RegexOption.IGNORE_CASE)
        val howTo = HowTo.sections.flatMap { s -> listOf(s.title) + s.blocks.map { said(it) } }
        assertEquals(1, howTo.sumOf { push.findAll(it).count() })
        assertSays(howTo.single { push in it }, "one service with two characteristics. The phone writes to push, and the X1 answers on result")

        val c = X1Charge(X1Charge.CAUSE_AT_80, 52, 0, 84, 180, 0, 255, 0, 65535); val r = ChargeRecord(0, 52, 81, 89, 5, true)
        val failed = PushRecord(0, 5, false, emptyList(), 0, false, false, "")
        val morning = MorningSetting(on = true, lastDay = 20_000, changedMillis = 2)
        val table = BatteryTable(Curve.fresh, BooleanArray(Curve.fresh.steps.size), false, 0, false, 0, false)
        val others = Need.entries.flatMap { listOf(it.title, it.why) } + Why.entries.flatMap { listOf(it.words, Failure.of(PushFailure(it, "x")).notice, Failure.of(PushFailure(it, "x")).detail) } +
            listOf(Failure.NOT_ALLOWED.notice, Failure.text("x").notice, Words.state(true), Words.state(false), Words.NOT_FOUND, Words.notPaired("cancelled"), Words.notPaired("x")) +
            listOf("no scan permission", "Bluetooth off", "refused").map { Words.wake(it)!! } + Words.watch(Watch.TELL_AT)!! +
            Words.morningWaits(morning.copy(on = false), morning, 1, 1, ZoneOffset.UTC) +
            listOf(failed, failed.copy(ok = true, timeSent = true, placeSent = true, files = listOf("Galileo")), failed.copy(battery = X1Battery(3900, 60, 8, 170))).flatMap { listOf(Words.time(it), Words.place(it), Words.files(it)) } +
            listOf(Words.downloaded(true, true, null), Words.downloaded(true, false, null), Words.downloaded(false, false, "timeout"), Words.lastAttempt("unable to resolve host", "21:34")) +
            listOf(Charge.NAG_OFF_TEXT, Charge.plugTitle(0, "52 %", ZoneOffset.UTC), Charge.plugTitle(null, "85 %", ZoneOffset.UTC), Charge.plugText(c, 0, 0), Charge.unplugTitle(r, 164), Charge.summary(r, true), Charge.logTitle(r, "21:34")) +
            listOf(true to true, false to true, true to false).map { (noise, nag) -> Charge.at80Text(c, noise, nag) } +
            TableWords.lines(null, 0, emptySet(), false) + TableWords.lines(null, 5, emptySet(), false) + TableWords.lines(table, 0, emptySet(), false) + TableWords.lines(table, 5, emptySet(), false)
        for (t in others) assertFalse(t, push in t)
        assertTrue(others.count { Regex("\\bsync").containsMatchIn(it) } >= 5) // it is named, and by that word
    }
}
