// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package org.json

// Android's org.json for the unit tests, where Android's own is a stub that keeps nothing: only what the app calls.
class JSONObject(private val m: MutableMap<String, Any?>) {
    constructor() : this(linkedMapOf())
    constructor(text: String) : this(Reader(text).whole<JSONObject>().m)

    fun put(k: String, v: Boolean) = apply { m[k] = v }
    fun put(k: String, v: Int) = apply { m[k] = v }
    fun put(k: String, v: Long) = apply { m[k] = v }
    fun put(k: String, v: Any?) = apply { m[k] = v }
    private fun need(k: String) = m[k] ?: throw RuntimeException("no $k")
    fun getInt(k: String) = (need(k) as Number).toInt()
    fun getLong(k: String) = (need(k) as Number).toLong()
    fun getBoolean(k: String) = need(k) as Boolean
    fun getString(k: String) = need(k).toString()
    fun getJSONArray(k: String) = need(k) as JSONArray
    fun optInt(k: String, d: Int) = (m[k] as? Number)?.toInt() ?: d
    fun optBoolean(k: String) = m[k] as? Boolean ?: false
    fun optString(k: String) = m[k]?.toString() ?: ""
    fun optJSONObject(k: String) = m[k] as? JSONObject
    override fun toString() = m.entries.joinToString(",", "{", "}") { (k, v) -> "${quoted(k)}:${text(v)}" }
}

class JSONArray(items: Collection<*>) {
    private val l = items.toList()
    constructor(text: String) : this(Reader(text).whole<JSONArray>().l)

    fun length() = l.size
    fun getJSONObject(i: Int) = l[i] as JSONObject
    fun getString(i: Int) = l[i].toString()
    override fun toString() = l.joinToString(",", "[", "]") { text(it) }
}

private fun quoted(s: String) = "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"") + "\""
private fun text(v: Any?) = if (v is String) quoted(v) else v.toString()

private class Reader(val s: String) {
    var i = 0
    inline fun <reified T> whole(): T = (value() as? T)?.takeIf { i == s.length } ?: throw RuntimeException("not JSON")
    fun value(): Any? = when (s[i]) {
        '{' -> linkedMapOf<String, Any?>().let { m -> list('}') { val k = string(); i++; m[k] = value() }; JSONObject(m) }
        '[' -> mutableListOf<Any?>().let { l -> list(']') { l += value() }; JSONArray(l) }
        '"' -> string()
        else -> { val from = i; while (i < s.length && s[i] !in ",]}") i++; s.substring(from, i).let { if (it == "true") true else if (it == "false") false else it.toLong() } }
    }
    fun list(end: Char, one: () -> Unit) { i++; while (s[i] != end) { one(); if (s[i] == ',') i++ }; i++ }
    fun string(): String { val b = StringBuilder(); i++; while (s[i] != '"') { if (s[i] == '\\') i++; b.append(s[i++]) }; i++; return b.toString() }
}
