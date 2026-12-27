// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.companion.CompanionDeviceManager
import android.content.Context
import android.content.SharedPreferences
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

// One push, as the history keeps it. Nothing of the place but whether it was sent.
data class PushRecord(
    val atMillis: Long,
    val durationMillis: Long,
    val ok: Boolean,
    val files: List<String>, // the files sent, by kind label
    val bytes: Int,
    val timeSent: Boolean,
    val placeSent: Boolean,
    val detail: String, // "up to date", "3 files", or what failed
    val by: String = "", // what started it: PushService.BY_PRESENCE, BY_SCAN, BY_OPEN_APP, BY_PAIRING, BY_MORNING or BY_WINDOW_AFTER; "" before any was kept
    val battery: X1Battery? = null, // as the X1 told it at this push; null when the push failed before `81`
    val charge: X1Charge? = null, // likewise
    val cut: Boolean = false, // failed before its end: what became of its files is not known
) {
    fun json(): JSONObject = JSONObject()
        .put("at", atMillis).put("ms", durationMillis).put("ok", ok).put("files", JSONArray(files))
        .put("bytes", bytes).put("time", timeSent).put("place", placeSent).put("detail", detail).put("by", by).put("cut", cut)
        .also { o -> battery?.let { o.put("battery", it.json()) } }
        .also { o -> charge?.let { o.put("charge", it.json()) } }

    companion object {
        fun of(o: JSONObject) = PushRecord(
            o.getLong("at"), o.getLong("ms"), o.getBoolean("ok"),
            o.getJSONArray("files").let { a -> (0 until a.length()).map { a.getString(it) } },
            o.getInt("bytes"), o.getBoolean("time"), o.getBoolean("place"), o.getString("detail"), o.optString("by"),
            o.optJSONObject("battery")?.let { X1Battery.of(it) },
            o.optJSONObject("charge")?.let { X1Charge.of(it) },
            o.optBoolean("cut"),
        )
    }
}

// What the X1 holds, as far as the phone can know (RUL-app_dial_set_held, RUL-app_x1_holds_from_last_push): the set it kept at its last push.
data class HeldFile(val kind: Kind, val firstHour: Long, val lastHour: Long, val crc: Long) {
    val validUntilMillis get() = GpsTime.millisOf(lastHour + 6)
    val coverage get() = Coverage(kind, firstHour, lastHour)
}

// The charge's single notification (RUL-app_note_one_per_charge, RUL-app_reminder), as far as it has gone: the plug's time, its estimate of 80 % (0: none, or no
// reminder to be given), whether the X1 has since said 80 % or the unplugging, and whether the phone's own reminder was given.
data class ChargeState(val plugMillis: Long = 0, val etaMillis: Long = 0, val word: Boolean = false, val reminded: Boolean = false)

// What the phone keeps. `shared`: the user's settings, the orbits and the forecast. `prefs` and `dir`: one X1's own data
// (RUL-own_log_apart, RUL-own_charges_apart, RUL-own_sync_log_apart), the X1 paired last unless told otherwise. X1s are numbered as they were first paired; the first keeps the place
// used before there were several, so what the app held then is its own. A Store stays with its X1 whatever is paired later.
class Store(private val c: Context, x1: Int? = null) {
    private val shared = c.getSharedPreferences("x1push", Context.MODE_PRIVATE)
    val x1 = x1 ?: shared.getInt("x1", 1)
    private val prefs = if (this.x1 == 1) shared else c.getSharedPreferences("x1push-${this.x1}", Context.MODE_PRIVATE)
    private val dir = if (this.x1 == 1) c.filesDir else File(c.filesDir, "x1-${this.x1}").apply { mkdirs() }
    private val historyFile get() = File(dir, "history.json")
    // Its Bluetooth address, by which its records are told from another's; "unknown" until one was paired.
    val address get() = addresses(shared).getOrNull(x1 - 1) ?: "unknown"
    val epo = EpoStore(File(c.filesDir, "epo"))

    var lastSeenMillis: Long
        get() = prefs.getLong("seen", 0)
        set(v) = prefs.edit().putLong("seen", v).apply()

    var downloadedMillis: Long
        get() = shared.getLong("downloaded", 0)
        set(v) = shared.edit().putLong("downloaded", v).apply()

    // When all three were last looked at on MediaTek's server, changed or not.
    var checkedMillis: Long
        get() = shared.getLong("checked", 0)
        set(v) = shared.edit().putLong("checked", v).apply()

    // When they were last tried, reached or not: the time of `downloadProblem`.
    var attemptedMillis: Long
        get() = shared.getLong("attempted", 0)
        set(v) = shared.edit().putLong("attempted", v).apply()

    // The cold (RUL-cold_24_h_kept, RUL-cold_asked_once_an_hour): the last forecast, and when Open-Meteo last answered.
    var forecast: Forecast?
        get() = Forecast.of(shared.getString("forecast", null))
        set(v) = shared.edit().putString("forecast", v?.text()).apply()
    var forecastAskedMillis: Long
        get() = shared.getLong("forecastAsked", 0)
        set(v) = shared.edit().putLong("forecastAsked", v).apply()

    var downloadProblem: String?
        get() = shared.getString("downloadProblem", null)
        set(v) = shared.edit().putString("downloadProblem", v).apply()

    // "Charge: nag when over 80 %" (RUL-app_nag_default_ticked, RUL-app_nag_ticks_itself), ticked by default; when it last changed, for its ticking itself again.
    val nagOn: Boolean get() = shared.getBoolean("nagOn", true)

    val nagChangedMillis: Long get() = shared.getLong("nagChanged", 0)

    fun setNag(on: Boolean, atMillis: Long) = shared.edit().putBoolean("nagOn", on).putLong("nagChanged", atMillis).apply()

    // When Android's watching for the X1 was last begun anew, 0 when that failed, and the failures in a row (RUL-watching_again_at_app_open, RUL-watching_refused_twice_told).
    val watchedMillis: Long get() = shared.getLong("watched", 0)
    val watchFails: Int get() = shared.getInt("watchFails", 0)

    fun watched(atMillis: Long, fails: Int) = shared.edit().putLong("watched", atMillis).putInt("watchFails", fails).apply()

    // When a push was last told as impossible for want of "Nearby devices" (RUL-nearby_missing_told_hourly).
    var blockedMillis: Long
        get() = shared.getLong("blocked", 0)
        set(v) = shared.edit().putLong("blocked", v).apply()

    var chargeState: ChargeState
        get() = ChargeState(prefs.getLong("chargePlug", 0), prefs.getLong("chargeEta", 0), prefs.getBoolean("chargeWord", false), prefs.getBoolean("chargeReminded", false))
        set(v) = prefs.edit().putLong("chargePlug", v.plugMillis).putLong("chargeEta", v.etaMillis).putBoolean("chargeWord", v.word)
            .putBoolean("chargeReminded", v.reminded).apply()

    // When the phone first heard the X1's cycles: the date they count from.
    var cyclesSinceMillis: Long
        get() = prefs.getLong("cyclesSince", 0)
        set(v) = prefs.edit().putLong("cyclesSince", v).apply()

    var morning: MorningSetting
        get() = MorningSetting(
            shared.getBoolean("morningOn", false),
            shared.getInt("morningMinute", Morning.DEFAULT_MINUTE),
            shared.getInt("morningLastDay", 0),
            shared.getInt("morningDays", Morning.DEFAULT_DAYS),
            shared.getLong("morningChanged", 0),
        )
        set(v) = shared.edit().putBoolean("morningOn", v.on).putInt("morningMinute", v.startMinute).putInt("morningLastDay", v.lastDay)
            .putInt("morningDays", v.days).putLong("morningChanged", v.changedMillis).apply()

    // When the last push that worked started: the X1 holds the morning start as it was set then.
    var lastOkPushMillis: Long
        get() = prefs.getLong("lastOkPush", 0)
        set(v) = prefs.edit().putLong("lastOkPush", v).apply()

    // When the last push whose header the X1 took started (its answer came): the X1 holds the morning start as it was set
    // then, also when that push failed later on (RUL-app_morning_taken_with_header).
    var morningTakenMillis: Long
        get() = maxOf(prefs.getLong("morningTaken", 0), lastOkPushMillis)
        set(v) = prefs.edit().putLong("morningTaken", v).apply()

    var held: List<HeldFile>
        get() = Kind.entries.mapNotNull { k ->
            if (!prefs.contains("held${k.id}first")) null
            else HeldFile(k, prefs.getLong("held${k.id}first", 0), prefs.getLong("held${k.id}last", 0), prefs.getLong("held${k.id}crc", 0))
        }
        set(v) {
            val e = prefs.edit()
            for (k in Kind.entries) e.remove("held${k.id}first").remove("held${k.id}last").remove("held${k.id}crc")
            for (h in v) e.putLong("held${h.kind.id}first", h.firstHour).putLong("held${h.kind.id}last", h.lastHour).putLong("held${h.kind.id}crc", h.crc)
            e.apply()
        }

    fun history(): List<PushRecord> = synchronized(LOCK) {
        try {
            val a = JSONArray(historyFile.readText())
            (0 until a.length()).map { PushRecord.of(a.getJSONObject(it)) }
        } catch (e: Exception) {
            emptyList()
        }
    }

    // The last push that told the X1's battery, and the last that told its charge: kept for good, whatever the history drops (RUL-app_battery_last_told_kept).
    fun lastBattery(): PushRecord? = last("lastBattery") ?: history().firstOrNull { it.battery != null }
    fun lastCharge(): PushRecord? = last("lastCharge") ?: history().firstOrNull { it.charge != null }

    private fun last(key: String): PushRecord? = try {
        prefs.getString(key, null)?.let { PushRecord.of(JSONObject(it)) }
    } catch (_: Exception) {
        null
    }

    // Newest first; the last 7 days only, for the 7-day figures and the sync log. False when the storage did not take it
    // (full, say): the push is then not in the log, and nothing is thrown, so that a push's end never stops the app.
    fun add(r: PushRecord): Boolean = synchronized(LOCK) {
        if (r.battery != null) prefs.edit().putString("lastBattery", r.json().toString()).apply()
        if (r.charge != null) prefs.edit().putString("lastCharge", r.json().toString()).apply()
        val week = r.atMillis - WEEK_MS
        val kept = (listOf(r) + history()).filter { it.atMillis >= week }
        writeWhole(historyFile, JSONArray(kept.map { it.json() }).toString())
    }

    // A file replaced whole: written beside it, brought to the storage, then renamed over it, so that a cut leaves the old
    // one. False when the storage refused.
    private fun writeWhole(f: File, text: String): Boolean = try {
        val tmp = File(dir, f.name + ".tmp")
        java.io.FileOutputStream(tmp).use { it.write(text.toByteArray()); it.fd.sync() }
        tmp.renameTo(f)
    } catch (_: java.io.IOException) {
        false
    }

    fun charges(): List<ChargeRecord> = synchronized(LOCK) {
        readArray(chargesFile).map { ChargeRecord.of(it) }
    }

    // Keeps a charge not kept yet; true when it was new.
    fun addCharge(r: ChargeRecord): Boolean = synchronized(LOCK) {
        val kept = charges()
        if (!Charge.isNew(r, kept)) return false
        val all = (kept + r).sortedBy { it.unpluggedMillis }.filter { it.unpluggedMillis >= r.unpluggedMillis - Charge.KEEP_MS }
        writeArray(chargesFile, all.map { it.json() }) // not kept: it comes again at the next push, the X1 telling its last charge each time
    }

    private val chargesFile get() = File(dir, "charges.json")
    private fun readArray(f: File): List<JSONObject> = try {
        val a = JSONArray(f.readText())
        (0 until a.length()).map { a.getJSONObject(it) }
    } catch (e: Exception) {
        emptyList()
    }

    private fun writeArray(f: File, items: List<JSONObject>) = writeWhole(f, JSONArray(items).toString())

    // ---- the battery log and what is worked out from it (RUL-app_log_kept_for_good, RUL-app_table_from_whole_log, RUL-app_health_percent, RUL-load_facts_from_log_alone) ----

    val log = BattStore(File(dir, "batterylog"))

    // The X1's firmware version as last told; null before that.
    var firmware: String?
        get() = prefs.getString("firmware", null)
        set(v) = prefs.edit().putString("firmware", v).apply()

    // Tables by their CRC-16, 0 the X1's own: the one the X1 last said it uses, the last sent to it, and those this phone gave
    // it, known as its own for good: only this phone can tell them.
    var x1Table: Int
        get() = prefs.getInt("x1Table", 0)
        set(v) = prefs.edit().putInt("x1Table", v).apply()
    var sentTable: Int
        get() = prefs.getInt("sentTable", 0)
        set(v) = prefs.edit().putInt("sentTable", v).apply()
    val givenTables: Set<Int> get() = prefs.getString("givenTables", null)?.split(",")?.map { it.toInt() }?.toSet() ?: emptySet() // the oldest first

    fun gaveTable(crc: Int) = synchronized(LOCK) {
        prefs.edit().putString("givenTables", (givenTables - crc + crc).toList().takeLast(GIVEN_KEPT).joinToString(",")).apply()
    }

    // The charging curve the X1 last said it uses, by its CRC-16; 0 its own.
    var x1Curve: Int
        get() = prefs.getInt("x1Curve", 0)
        set(v) = prefs.edit().putInt("x1Curve", v).apply()

    // What was last worked out from the log: only so as not to do it at every look.
    var facts: BatteryFacts
        get() = BatteryFacts.of(try { factsFile.readText() } catch (_: Exception) { null })
        set(v) { synchronized(LOCK) { writeWhole(factsFile, v.text()) } } // not kept: worked out again at the next look

    private val factsFile get() = File(dir, "battery-facts.txt")

    // Logs were loaded for this X1 (RUL-load_lines_to_own_x1): the table may be this phone's to replace.
    var loaded: Boolean
        get() = prefs.getBoolean("loaded", false)
        set(v) = prefs.edit().putBoolean("loaded", v).apply()

    // At the unpairing: only what the X1 tells again at its next push. Its own data stays (RUL-own_unpairing_forgets_only, RUL-own_unpairing_deletes_none).
    fun forgetX1() {
        x1Table = 0
        x1Curve = 0
        held = emptyList()
        lastSeenMillis = 0
        lastOkPushMillis = 0
        morningTakenMillis = 0
    }

    companion object {
        // The history is one file, and a Store is made wherever one is needed: every writer and reader takes this.
        private val LOCK = Any()
        const val GIVEN_KEPT = 64 // the tables given that are remembered
        const val WEEK_MS = 7 * 86_400_000L

        // The X1 with this Bluetooth address, fixed in its chip, known again or given a new number; taken as the one
        // paired, but at a load.
        fun of(c: Context, address: String, paired: Boolean = true): Store = synchronized(LOCK) {
            val p = c.getSharedPreferences("x1push", Context.MODE_PRIVATE)
            val known = addresses(p)
            val a = address.uppercase()
            val n = known.indexOf(a).let { if (it >= 0) it + 1 else known.size + 1 }
            if (n > known.size) p.edit().putString("x1s", (known + a).joinToString(",")).apply()
            if (paired && p.getInt("x1", 1) != n) p.edit().putInt("x1", n).apply()
            Store(c, n)
        }

        fun known(c: Context, address: String): Store? =
            addresses(c.getSharedPreferences("x1push", Context.MODE_PRIVATE)).indexOf(address.uppercase()).let { if (it < 0) null else Store(c, it + 1) }

        // By its pairing; with none to be found, the X1 paired last.
        fun ofPairing(c: Context, associationId: Int): Store =
            c.getSystemService(CompanionDeviceManager::class.java).myAssociations.firstOrNull { it.id == associationId }
                ?.deviceMacAddress?.let { of(c, it.toString()) } ?: Store(c)

        // Every X1 ever paired, the first first.
        fun all(c: Context): List<Store> =
            (1..addresses(c.getSharedPreferences("x1push", Context.MODE_PRIVATE)).size.coerceAtLeast(1)).map { Store(c, it) }

        private fun addresses(p: SharedPreferences) = p.getString("x1s", null)?.split(",") ?: emptyList()
    }
}
