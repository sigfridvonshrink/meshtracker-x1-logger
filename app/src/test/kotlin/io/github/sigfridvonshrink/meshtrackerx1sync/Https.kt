// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.net.URL
import java.net.URLConnection
import java.net.URLStreamHandler

// https as `answer` gives it while there is one, else Java's own: the factory can be set once only, for all the tests of a run,
// so the tests that stand in for a server share this one.
object Https {
    @Volatile var answer: ((URL) -> URLConnection)? = null
    private val own = URL("https://example.org/") // made before the factory: it keeps Java's own handler
    init {
        URL.setURLStreamHandlerFactory { protocol ->
            if (protocol != "https") null
            else object : URLStreamHandler() {
                override fun openConnection(u: URL): URLConnection = answer?.invoke(u) ?: URL(own, u.toExternalForm()).openConnection()
            }
        }
    }
}
