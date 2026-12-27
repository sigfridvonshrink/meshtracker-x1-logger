// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.zip.CRC32

// GPS hours: the unit of the EPO records and of the header's first hour. GPS time runs 18 s ahead of UTC.
object GpsTime {
    private const val EPOCH = 315964800L // 1980-01-06, the start of GPS time, in Unix seconds
    private const val LEAP = 18L
    fun hourOf(unixMillis: Long) = (unixMillis / 1000 + LEAP - EPOCH) / 3600
    fun millisOf(gpsHour: Long) = (gpsHour * 3600 + EPOCH - LEAP) * 1000
}

// One orbit file, checked: its records' hours known, its CRC-32 computed on the phone (RUL-xfer_crc_by_phone).
class EpoFile(val kind: Kind, val data: ByteArray) {
    val crc: Long = CRC32().apply { update(data) }.value
    val md5: String by lazy { md5(data) }
    private val hours: List<Long> = recordHours(kind, data)
    val firstHour: Long = hours.firstOrNull() ?: 0
    val lastHour: Long = hours.maxOrNull() ?: 0

    // Each record serves the 6 hours from its own: the file is good until its last record's end.
    val validUntilMillis: Long get() = GpsTime.millisOf(lastHour + 6)
    val fromMillis: Long get() = GpsTime.millisOf(firstHour)

    companion object {
        const val RECORD = 72

        fun md5(data: ByteArray) = MessageDigest.getInstance("MD5").digest(data).joinToString("") { "%02x".format(it) }

        // Records of 72 bytes, each opening with its GPS hour (3 bytes); Galileo and BDS open with an ionosphere record.
        fun recordHours(kind: Kind, data: ByteArray): List<Long> {
            val start = if (kind == Kind.GR) 0 else RECORD
            return (start until data.size step RECORD).map {
                (data[it].toLong() and 0xff) or ((data[it + 1].toLong() and 0xff) shl 8) or ((data[it + 2].toLong() and 0xff) shl 16)
            }
        }
    }
}

// The sense check (RUL-epo_whole_records, RUL-epo_sets_in_order, RUL-epo_sets_as_days): whole records, the hours 6 apart and spanning the file's days, and not yet run out.
object EpoCheck {
    fun problem(kind: Kind, data: ByteArray, nowMillis: Long): String? {
        if (data.isEmpty() || data.size % EpoFile.RECORD != 0) return "${data.size} bytes: not whole records"
        if (data.size > kind.cap) return "${data.size} bytes: larger than the X1 takes"
        val hours = EpoFile.recordHours(kind, data)
        if (hours.isEmpty()) return "no records"
        val first = hours.first()
        val distinct = hours.toSortedSet()
        // In order, set after set with none missing: the X1 reads a file's span from its first and last record.
        if (hours.zipWithNext().any { (a, b) -> b != a && b != a + 6 }) return "sets not in order, 6 hours apart"
        if (distinct.size != kind.days * 4) return "${distinct.size} sets of 6 hours, not ${kind.days * 4}"
        val now = GpsTime.hourOf(nowMillis)
        if (first > now + 24) return "starts more than a day ahead"
        if (distinct.last() + 6 <= now) return "already run out"
        return null
    }
}

// MediaTek's server (RUL-app_fetches_epo_files), over https: a file's .MD5 first, the file only when it differs from the one held, and its
// MD5 checked before anything is kept (RUL-md5_files_fetched, RUL-only_changed_downloaded, RUL-epo_over_https, RUL-epo_md5_checked, RUL-epo_md5_mismatch_dropped).
object EpoServer {
    private const val BASE = "https://wepodownload.mediatek.com/"

    // A fixed User-Agent: Android's own would name the phone's model and build.
    fun request(name: String) = (URL(BASE + name).openConnection() as HttpURLConnection).apply {
        setRequestProperty("User-Agent", "X1Sync")
        connectTimeout = 10_000
        readTimeout = 15_000
        instanceFollowRedirects = false
    }

    // At most `max` bytes: an answer longer is dropped, never read whole into memory.
    private fun get(name: String, max: Int): ByteArray {
        val c = request(name)
        var whole = false
        try {
            if (c.responseCode != 200) throw java.io.IOException("$name: HTTP ${c.responseCode}")
            return c.inputStream.use { s ->
                val out = java.io.ByteArrayOutputStream()
                val buf = ByteArray(8192)
                while (true) {
                    val n = s.read(buf)
                    if (n < 0) break
                    out.write(buf, 0, n)
                    if (out.size() > max) throw java.io.IOException("$name: more than $max bytes")
                }
                out.toByteArray()
            }.also { whole = true }
        } finally {
            if (!whole) c.disconnect() // else kept open: the next file goes over the same connection
        }
    }

    // The server's file when it is another than the one held (its MD5; null: none held); null when it is the same.
    fun fetch(kind: Kind, held: String?, nowMillis: Long, get: (String, Int) -> ByteArray = ::get): EpoFile? {
        val md5 = String(get(kind.file.substringBeforeLast('.') + ".MD5", 256)).trim().split(Regex("\\s+")).first().lowercase()
        if (!Regex("[0-9a-f]{32}").matches(md5)) throw java.io.IOException("${kind.file}: no MD5 on the server")
        if (md5 == held) return null
        val f = EpoFile(kind, get(kind.file, kind.cap))
        if (f.md5 != md5) throw java.io.IOException("${kind.file}: MD5 differs")
        EpoCheck.problem(kind, f.data, nowMillis)?.let { throw java.io.IOException("${kind.file}: $it") }
        return f
    }
}

// The files kept on the phone: written whole to a temporary name and renamed, so that none is ever half there.
class EpoStore(private val dir: File) {
    init {
        dir.mkdirs()
    }

    // A file not of whole records (never written so: save() renames a whole one) is as none.
    fun load(kind: Kind): EpoFile? = try {
        File(dir, kind.file).takeIf { it.isFile && it.length() > 0 && it.length() % EpoFile.RECORD == 0L && it.length() <= kind.cap }
            ?.let { EpoFile(kind, it.readBytes()) }
    } catch (e: Exception) {
        null
    }

    fun all(): List<EpoFile> = Kind.entries.mapNotNull { load(it) }

    fun save(f: EpoFile) {
        val tmp = File(dir, f.kind.file + ".tmp")
        tmp.writeBytes(f.data)
        if (!tmp.renameTo(File(dir, f.kind.file))) throw java.io.IOException("could not keep ${f.kind.file}")
    }
}
