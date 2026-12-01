package dev.aos.controlcenter.core

import android.os.SystemClock
import java.util.Locale

/** Human-readable formatting. Always uses Locale.US to keep numbers stable. */
object Fmt {

    fun kb(value: Long?): String = if (value == null) SysFs.NO_ACCESS else bytes(value * 1024L)

    fun bytes(value: Long): String {
        val v = value.toDouble()
        return when {
            v >= 1024.0 * 1024.0 * 1024.0 -> String.format(Locale.US, "%.2f GiB", v / (1024.0 * 1024.0 * 1024.0))
            v >= 1024.0 * 1024.0 -> String.format(Locale.US, "%.1f MiB", v / (1024.0 * 1024.0))
            v >= 1024.0 -> String.format(Locale.US, "%.1f KiB", v / 1024.0)
            else -> String.format(Locale.US, "%.0f B", v)
        }
    }

    fun mhz(khz: Long?): String = when {
        khz == null -> SysFs.NO_ACCESS
        khz >= 1000L -> String.format(Locale.US, "%d MHz", khz / 1000L)
        else -> String.format(Locale.US, "%d kHz", khz) // emulator/sysfs placeholder
    }

    fun celsiusMilli(milli: Long?): String =
        if (milli == null || milli <= -1000L) SysFs.NO_ACCESS
        else String.format(Locale.US, "%.1f °C", milli / 1000.0)

    fun celsiusTenths(tenths: Int?): String =
        if (tenths == null || tenths <= -1000) SysFs.NO_ACCESS
        else String.format(Locale.US, "%.1f °C", tenths / 10.0)

    fun uptime(): String {
        val seconds = (SysFs.read("/proc/uptime")
            ?.split(" ")
            ?.firstOrNull()
            ?.toDoubleOrNull()
            ?: (SystemClock.elapsedRealtime() / 1000.0)).toLong()
        return duration(seconds)
    }

    fun duration(totalSeconds: Long): String {
        val s = totalSeconds.coerceAtLeast(0L)
        return String.format(
            Locale.US,
            "%dd %02dh %02dm %02ds",
            s / 86400,
            (s % 86400) / 3600,
            (s % 3600) / 60,
            s % 60
        )
    }

    fun percent(value: Double?): String =
        if (value == null) SysFs.NO_ACCESS else String.format(Locale.US, "%.1f %%", value)
}
