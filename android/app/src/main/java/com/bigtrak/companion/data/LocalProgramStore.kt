package com.bigtrak.companion.data

import android.content.Context
import com.bigtrak.companion.model.BigTrakJson
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.SavedProgram

class LocalProgramStore(context: Context) {
    private val prefs = context.getSharedPreferences("bigtrak_programs", Context.MODE_PRIVATE)

    fun sanitizeName(raw: String): String =
        raw.lowercase()
            .filter { it.isLetterOrDigit() || it == '_' || it == '-' }
            .take(24)

    fun listNames(): List<String> =
        prefs.all.keys.sorted()

    fun save(rawName: String, program: List<CommandStep>): Boolean {
        val clean = sanitizeName(rawName)
        if (clean.isEmpty() || program.isEmpty()) return false
        val encoded = BigTrakJson.codec.encodeToString(
            SavedProgram.serializer(),
            SavedProgram(clean, program)
        )
        prefs.edit().putString(clean, encoded).apply()
        return true
    }

    fun load(name: String): SavedProgram? {
        val clean = sanitizeName(name)
        val raw = prefs.getString(clean, null) ?: return null
        return try {
            BigTrakJson.codec.decodeFromString(SavedProgram.serializer(), raw)
        } catch (_: Exception) {
            null
        }
    }

    fun delete(name: String) {
        prefs.edit().remove(sanitizeName(name)).apply()
    }
}
