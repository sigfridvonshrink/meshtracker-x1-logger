// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

// TST-how_to: The how-to's pictures against the firmware's own patterns, and its text against the messages. Verifies RUL-app_howto_says_the_specs, RUL-app_howto_light_pictures, RUL-app_howto_protocol.
// The how-to (RUL-app_howto_says_the_specs, RUL-app_howto_light_pictures, RUL-app_howto_protocol): its pictures against the firmware's own patterns, and its text against the messages.
class HowToTest {
    private val blocks = HowTo.sections.flatMap { it.blocks }

    // The repository's root is above the app's module, wherever the test is started from.
    private fun firmware(name: String): String =
        generateSequence(File("").absoluteFile) { it.parentFile }.map { File(it, "firmware/src/$name") }.first { it.isFile }.readText()

    @Test fun timesAreTheFirmwares() {
        val s = firmware("core/signals.cpp")
        fun named(n: String) = Regex("\\b$n = (\\d+)").find(s)!!.groupValues[1].toInt()
        assertEquals(named("FLASH_ON"), Pattern.FLASH_ON); assertEquals(named("FLASH_EVERY"), Pattern.FLASH_EVERY)
        assertEquals(named("LONG_ON"), Pattern.LONG_ON); assertEquals(named("PULSE"), Pattern.PULSE)
        assertEquals(named("PULSE_EVERY"), Pattern.PULSE_EVERY); assertEquals(named("GROUP_GAP"), Pattern.GROUP_GAP)
        // Each pattern's own line, as the firmware has it: changed there, this fails until the picture and the text follow.
        for (line in listOf(
            "t % (plugged ? 3000 : 10000)",
            "case Show::Searching: return in < LONG_ON ? Light{0, 255, 0} : Light{0, 0, 0};",
            "case Show::Logging: return flashes(in, 1) ? Light{0, 255, 0}",
            "case Show::Best: return flashes(in, 2) ? Light{0, 0, 255}",
            "case Show::BatteryLow: return pulse(in);",
            "return g >= step * PULSE_EVERY ? Light{0, 0, 0} : pulse(p);",
            "static Light pulse(uint32_t p) { return p >= PULSE ? Light{0, 0, 0} : Light{(uint8_t)((p < PULSE / 2 ? p : PULSE - p) * 255 / (PULSE / 2)), 0, 0}; }",
            "case Show::WriteError: return t % ${Pattern.WRITE_ERROR_EVERY} < ${Pattern.WRITE_ERROR_EVERY / 2} ? Light{255, 0, 0}",
            "case Show::Full: return {0, 255, 0};",
            "case Show::Nag: return t % ${Pattern.NAG_EVERY} < ${Pattern.NAG_EVERY / 2} ? Light{255, 0, 0}",
            "case PushShow::Waiting: return t % ${Pattern.WAITING_EVERY} < ${Pattern.WAITING_ON} ? Light{255, 255, 255}",
            "case PushShow::Leaving: return t % ${Pattern.WAITING_EVERY} < ${3 * Pattern.WAITING_ON} && t % ${2 * Pattern.WAITING_ON} < ${Pattern.WAITING_ON} ? Light{255, 255, 255}",
            "case PushShow::Receiving: return t / ${Pattern.HALF_PUSH} % 2 ? Light{0, 0, 255} : Light{0, 255, 0};",
            "case PushShow::Error: return t % ${2 * Pattern.HALF_PUSH} < ${Pattern.HALF_PUSH} ? Light{255, 0, 0}",
            "const uint16_t kVibrateOn[] = {LONG, 0}, kVibrateOff[] = {SHORT, SHORT, 0}, kVibrateNo[] = {SHORT, SHORT, SHORT, 0};",
        )) assertTrue(line, s.contains(line))
        assertTrue(firmware("push.cpp").contains("WINDOW_MS = 60000, ERROR_MS = ${Pattern.PUSH_ERROR_MS}"))
        assertTrue(firmware("core/battery.h").contains("ASK_EVERY_S = 600, PAIR_EVERY_S = 60, FIVE_EVERY_S = 10;"))
        assertTrue(firmware("core/battery.h").contains("MARK = 80, LOUD = 85;"))
    }

    @Test fun countsAndPaces() {
        fun lamps(p: Pattern) = p.stretches().groupingBy { it.lamp }.eachCount()
        assertEquals(mapOf(Lamp.GREEN to 1), lamps(Pattern.SEARCHING)); assertEquals(mapOf(Lamp.GREEN to 1), lamps(Pattern.LOGGING))
        assertEquals(mapOf(Lamp.BLUE to 2), lamps(Pattern.BEST)); assertEquals(mapOf(Lamp.RED to 1), lamps(Pattern.BATTERY_LOW))
        for (ms in 0L until Pattern.BATTERY_LOW.spanMs step 5) assertEquals(if (ms < Pattern.CHARGE_1.spanMs) Pattern.CHARGE_1.at(ms) else Glow(Lamp.DARK, 0f), Pattern.BATTERY_LOW.at(ms)) // the charge's one pulse
        assertEquals(800, Pattern.SEARCHING.stretches().single().let { it.endMs - it.startMs })
        assertEquals(60, Pattern.LOGGING.stretches().single().let { it.endMs - it.startMs })
        assertEquals(mapOf(Lamp.RED to 10), lamps(Pattern.WRITE_ERROR)); assertEquals(mapOf(Lamp.RED to 5), lamps(Pattern.NAG))
        for (n in 1..5) {
            val p = Pattern.entries[Pattern.CHARGE_1.ordinal + n - 1]
            assertEquals(n, p.stretches().size); assertEquals(n * Pattern.PULSE_EVERY + Pattern.GROUP_GAP, p.spanMs)
            assertEquals(1f, p.at(Pattern.PULSE / 2L).level, 1e-6f)
        }
        assertEquals(mapOf(Lamp.WHITE to 4), lamps(Pattern.WAITING)); assertEquals(mapOf(Lamp.WHITE to 8), lamps(Pattern.LEAVING)) // one a second, and two
        assertEquals(mapOf(Lamp.GREEN to 8, Lamp.BLUE to 8), lamps(Pattern.RECEIVING)) // four times a second each
        assertEquals(mapOf(Lamp.RED to 12), lamps(Pattern.PUSH_ERROR)); assertTrue(Pattern.PUSH_ERROR.stretches().all { it.endMs <= 3000 })
        assertEquals(2000, Pattern.STEADY.stretches().single().endMs)
        assertEquals("10 s", Pattern.LOGGING.spanWords); assertEquals("2 s", Pattern.WRITE_ERROR.spanWords); assertEquals("3.8 s", Pattern.CHARGE_1.spanWords)
        for (p in Pattern.entries) for (t in 0L until p.spanMs step 5) assertEquals(p.at(t), p.at(t + p.spanMs))
    }

    @Test fun everyLightOnceWithItsColourInWords() {
        val lights = blocks.filterIsInstance<Block.Light>()
        assertEquals(Pattern.entries.toSet(), lights.map { it.pattern }.toSet()); assertEquals(Pattern.entries.size, lights.size)
        for (l in lights) if (!l.pattern.swells) for (lamp in l.pattern.stretches().map { it.lamp }.distinct())
            assertTrue("${l.name}: ${lamp.word}", l.text.lowercase().contains(lamp.word))
        val pulses = listOf("One", "Two", "Three", "Four", "Five")
        assertEquals(pulses.map { "$it pulse${if (it == "One") "" else "s"}" }, lights.filter { it.pattern in Pattern.CHARGE_1..Pattern.CHARGE_5 }.map { it.name })
        assertTrue(Pattern.BATTERY_LOW.swells); assertTrue("one slow pulse" in lights.single { it.pattern == Pattern.BATTERY_LOW }.text)
    }

    // What two texts say the same: the needs of the Set-up card (RUL-app_howto_start_here, Start here), and the one light without a break.
    @Test fun needsAndLightsAgree() {
        val start = HowTo.sections.first().blocks.filterIsInstance<Block.Item>().map { it.lead }
        for (n in listOf(Need.NEARBY, Need.NOTIFICATIONS, Need.PLACE)) assertTrue(n.title, start.any { it.startsWith(n.title) })
        val text = blocks.filterIsInstance<Block.Para>().joinToString("\n") { it.text }
        val unbroken = blocks.filterIsInstance<Block.Light>().filter { "without a break" in it.text }
        assertEquals(listOf(Pattern.STEADY), unbroken.map { it.pattern })
        assertEquals(listOf(Pattern.STEADY), Pattern.entries.filter { p -> p.stretches().let { it.size == 1 && it[0].endMs - it[0].startMs == p.spanMs } })
        assertTrue("Each pattern has its own count or pace, so you do not need the colour to tell them apart." in text)
        assertTrue("While the battery is low, two lights take turns" in text)
        assertTrue("in turn with the light of what the X1 is doing" in blocks.filterIsInstance<Block.Light>().single { it.pattern == Pattern.BATTERY_LOW }.text)
        assertTrue("with the nag off, only until it is full, and then it is green without a break" in text)
    }

    // The button's short press shows and never vibrates: the one sentence that names both says so.
    @Test fun aShortPressNeverVibrates() {
        val said = blocks.mapNotNull { when (it) { is Block.Para -> it.text; is Block.Item -> "${it.lead}: ${it.text}"; is Block.Light -> "${it.name}: ${it.text}"; else -> null } }
            .flatMap { it.split(". ") }.filter { "short press" in it.lowercase() && "vibrat" in it.lowercase() }
        assertEquals(listOf("A short press never vibrates, with the X1 on or off."), said)
    }

    // One long, two short, three short, at power events alone: the how-to names no other, and the firmware has no other.
    @Test fun threeVibrationsAndNoOther() {
        val s = HowTo.sections.single { it.title == "The vibrations and the beeps" }.blocks
        val beeps = s.indexOf(Block.Head("Beeps"))
        assertEquals(listOf("One long", "Two short", "Three short"), s.take(beeps).filterIsInstance<Block.Item>().map { it.lead })
        assertTrue(Block.Para("The X1 vibrates only as it switches on or off, or when it is too empty to switch on.") in s.take(beeps))
        assertTrue(s.drop(beeps).none { "vibrat" in it.toString().lowercase() })
        assertEquals(listOf("kVibrateNo", "kVibrateOff", "kVibrateOn"), Regex("\\bvibrate\\((\\w+)\\)").findAll(firmware("main.cpp")).map { it.groupValues[1] }.toList().sorted())
    }

    // TST-howto_open_meteo_credit: The how-to's first link reads "Weather data by Open-Meteo.com" and leads to Open-Meteo's site. Verifies RUL-app_howto_open_meteo_credit.
    @Test fun sections() {
        assertEquals(
            listOf("Start here", "The button", "The lights", "The vibrations and the beeps", "Syncing", "The battery", "The tracks", "What leaves the phone", "The protocol"),
            HowTo.sections.map { it.title },
        )
        val codes = HowTo.sections.last().blocks.filterIsInstance<Block.Item>().map { it.lead.substringBefore(",").toInt(16) }
        assertEquals(setOf(0x01, 0x02, 0x03, X1.TABLE, X1.LOG_RECEIPT, X1.WANT, X1.RESULT_MSG, X1.DONE, X1.REFUSED, X1.LOG, X1.TABLE_RECEIPT, X1.CURVE, X1.CURVE_RECEIPT), codes.toSet())
        assertEquals(codes.size, codes.toSet().size)
        assertEquals("Weather data by Open-Meteo.com" to "https://open-meteo.com/", blocks.filterIsInstance<Block.Link>().first().let { it.text to it.url })
    }
}
