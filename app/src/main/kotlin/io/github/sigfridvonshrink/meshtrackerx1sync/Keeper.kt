// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.time.LocalDate
import java.time.format.DateTimeFormatter
import java.util.Locale

// Which table the X1 is to have (RUL-msg_04_when_sent), decided apart from Android: null, leave it the one it uses.
object TableChoice {
    // A log with steps never crossed leaves alone a table this phone did not give: another phone's, or this one's before the
    // app was installed again, is better than a new X1's in those steps **. Not once logs were loaded here: they are
    // what that table came from. `given`: every table this phone gave the X1, since at a start it goes back to the one it
    // kept, not the one it last used (RUL-table_kept_in_flash, RUL-table_written_once_a_day, RUL-table_written_for_a_change).
    fun toSend(t: BatteryTable?, told: Int, given: Set<Int>, loaded: Boolean): ByteArray? {
        if (t == null || (t.estimated && told != 0 && told !in given && !loaded)) return null
        return t.message.takeIf { crcOf(it) != told }
    }

    fun crcOf(message: ByteArray) = Crc.crc16(message, message.size - 2)
}

// The battery log, the table and the charging curve, between the X1 and what the phone keeps.
class BatteryKeeper(private val store: Store) : BatterySide {
    override fun held() = store.log.held()

    override fun open(log: X1Log) {
        store.firmware = log.firmware
        store.log.open(log.id, log.from)
    }

    override fun store(position: Long, raw: ByteArray) = store.log.append(position, raw)

    override fun table(told: Int): ByteArray? {
        val t = store.facts.table
        if (t != null && TableChoice.crcOf(t.message) == told) store.gaveTable(told) // the same, whoever gave it
        return TableChoice.toSend(t, told, store.givenTables, store.loaded)?.also { store.sentTable = TableChoice.crcOf(it) }
    }

    // A table sent is one given once the X1 says it uses it: in its receipt or, that lost, at its next push.
    override fun tableTold(crc: Int) {
        store.x1Table = crc
        if (crc != 0 && crc == store.sentTable) store.gaveTable(crc)
    }

    override fun curve(told: Int) = CurveChoice.toSend(store.facts, told, store.x1Table)

    override fun curveTold(crc: Int) { store.x1Curve = crc }

    // Everything the log tells, worked out again (RUL-app_table_from_whole_log, RUL-log_curve_worked_out): after each push, after a load, and when the app opens. One run at a
    // time, from the reading of the log to the keeping of the result: what is kept last was read last.
    fun work(facts: (List<Segment>) -> BatteryFacts = Learning::facts) = synchronized(WORK) { store.facts = facts(store.log.segments()) }

    private companion object { val WORK = Any() }
}

// The battery card's lines on the table and the cell (RUL-app_health_percent, RUL-app_health_table_in_use, RUL-app_health_last_full_run).
object TableWords {
    private fun day(utc: Long) = Format.localDay(utc).format(DateTimeFormatter.ofPattern("d MMM yyyy", Locale.getDefault()))

    fun lines(t: BatteryTable?, x1Table: Int, given: Set<Int>, loaded: Boolean): List<String> {
        val others = "on the X1, from another phone or an earlier installation"
        if (t == null) return listOf("Table: " + if (x1Table == 0) "a new X1's, until the battery log has measured enough" else others)
        val same = TableChoice.crcOf(t.message) == x1Table
        val kept = !same && TableChoice.toSend(t, x1Table, given, loaded) == null
        val gaps = t.gaps()
        return listOf(
            "Health: about ${Learning.health(t.curve)} % of a new cell's ${Learning.CELL_MAH} mAh" + if (t.estimated) ", partly estimated" else "",
            "Table: " + if (kept) "$others; kept until a full run here, or its logs are loaded" else "from the battery log" + if (same) "" else " · reaches the X1 at its next sync",
            if (!t.fullRun) "No full run yet" else "Last full run: " + if (t.fullRunUtc != 0L) day(t.fullRunUtc) else "date not known",
        ) + if (gaps.isEmpty()) emptyList() else listOf("Estimated: ${gaps.take(4).joinToString(", ")}${if (gaps.size > 4) " and ${gaps.size - 4} more" else ""}")
    }
}
