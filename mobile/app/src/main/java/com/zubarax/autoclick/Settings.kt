package com.zubarax.autoclick

import android.content.Context
import android.content.SharedPreferences
import kotlin.properties.ReadWriteProperty
import kotlin.reflect.KProperty

data class TapPoint(val x: Int, val y: Int)

/** Everything the app remembers, backed by SharedPreferences. */
class Settings(context: Context) {

    private val sp: SharedPreferences =
        context.applicationContext.getSharedPreferences("autoclick", Context.MODE_PRIVATE)

    private inner class IntPref(val key: String, val def: Int) : ReadWriteProperty<Any?, Int> {
        override fun getValue(thisRef: Any?, property: KProperty<*>) = sp.getInt(key, def)
        override fun setValue(thisRef: Any?, property: KProperty<*>, value: Int) =
            sp.edit().putInt(key, value).apply()
    }

    private inner class BoolPref(val key: String, val def: Boolean) : ReadWriteProperty<Any?, Boolean> {
        override fun getValue(thisRef: Any?, property: KProperty<*>) = sp.getBoolean(key, def)
        override fun setValue(thisRef: Any?, property: KProperty<*>, value: Boolean) =
            sp.edit().putBoolean(key, value).apply()
    }

    var hours: Int by IntPref("hours", 0)
    var mins: Int by IntPref("mins", 0)
    var secs: Int by IntPref("secs", 0)
    var ms: Int by IntPref("ms", 200)

    /** random +/- spread added to every interval */
    var jitter: Int by IntPref("jitter", 0)

    /** how long the finger stays down */
    var tapMs: Int by IntPref("tapMs", 40)

    var doubleTap: Boolean by BoolPref("doubleTap", false)
    var infinite: Boolean by BoolPref("infinite", true)
    var repeats: Int by IntPref("repeats", 50)

    var panelVisible: Boolean by BoolPref("panelVisible", true)
    var panelX: Int by IntPref("panelX", 24)
    var panelY: Int by IntPref("panelY", 320)

    var points: List<TapPoint>
        get() = sp.getString("points", "").orEmpty()
            .split(";")
            .filter { it.isNotBlank() }
            .mapNotNull { chunk ->
                val parts = chunk.split(",")
                val x = parts.getOrNull(0)?.toIntOrNull()
                val y = parts.getOrNull(1)?.toIntOrNull()
                if (x != null && y != null) TapPoint(x, y) else null
            }
        set(value) {
            sp.edit()
                .putString("points", value.joinToString(";") { "${it.x},${it.y}" })
                .apply()
        }

    /** total interval between taps, clamped to something a gesture can actually keep up with */
    val intervalMs: Int
        get() {
            val total = hours * 3_600_000L + mins * 60_000L + secs * 1_000L + ms
            val floor = (tapMs + 20).toLong()
            return total.coerceIn(floor, 24L * 3_600_000L).toInt()
        }
}
