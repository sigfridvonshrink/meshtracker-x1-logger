// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.app.job.JobInfo
import android.app.job.JobParameters
import android.app.job.JobScheduler
import android.app.job.JobService
import android.content.ComponentName
import android.content.Context
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch

// The orbit files: MediaTek's looked at in every window and every 6 hours when there is a network, mobile data
// allowed, and only those that changed downloaded (RUL-check_every_6_h, RUL-mobile_data_allowed, RUL-only_changed_downloaded).
object Downloads {
    const val EVERY_MS = 6 * 3_600_000L
    private const val JOB = 1

    // A file from the server takes the place of the one held only when it does not begin earlier (RUL-epo_never_older): a
    // cache that still serves yesterday's file and its MD5 together would else put the newer one back.
    fun goesForward(heldFirstHour: Long?, comeFirstHour: Long) = heldFirstHour == null || comeFirstHour >= heldFirstHour

    // All three; one that fails keeps the copy already held. True when all three were looked at. `fetch`: the server's.
    @Synchronized
    fun now(c: Context, fetch: (Kind, String?, Long) -> EpoFile? = { k, held, at -> EpoServer.fetch(k, held, at) }): Boolean {
        val store = Store(c)
        val problems = mutableListOf<String>()
        for (k in Kind.entries) {
            try {
                val held = store.epo.load(k)
                fetch(k, held?.md5, System.currentTimeMillis())?.takeIf { goesForward(held?.firstHour, it.firstHour) }?.let {
                    store.epo.save(it)
                    store.downloadedMillis = System.currentTimeMillis()
                }
            } catch (e: Exception) {
                problems += e.message ?: e.toString()
            }
        }
        val at = System.currentTimeMillis()
        store.attemptedMillis = at
        if (problems.isEmpty()) store.checkedMillis = at
        store.downloadProblem = problems.joinToString("; ").ifEmpty { null }
        return problems.isEmpty()
    }

    // A last look in the future (the phone's clock was ahead then) counts as none.
    fun due(c: Context) = (System.currentTimeMillis() - Store(c).checkedMillis).let { it < 0 || it >= EVERY_MS }

    fun schedule(c: Context) {
        val js = c.getSystemService(JobScheduler::class.java)
        if (js.getPendingJob(JOB) != null) return
        js.schedule(
            JobInfo.Builder(JOB, ComponentName(c, DownloadJob::class.java))
                .setPeriodic(EVERY_MS)
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setPersisted(true)
                .build(),
        )
    }
}

class DownloadJob : JobService() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun onStartJob(p: JobParameters): Boolean {
        Scan.start(this) // ended by Bluetooth switched off: started again every 6 h (RUL-fallback_scan_started_again)
        scope.launch {
            Watch.again(this@DownloadJob)
            val ok = Downloads.now(this@DownloadJob)
            jobFinished(p, !ok)
        }
        return true
    }

    override fun onStopJob(p: JobParameters) = true
}
