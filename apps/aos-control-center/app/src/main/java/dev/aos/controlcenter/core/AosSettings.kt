package dev.aos.controlcenter.core

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.Settings

/**
 * AOS framework settings contract (Settings.System keys).
 *
 * The public SDK does not expose the constants (they are @hide in the framework),
 * so the literal key strings are used here. See patches/framework/README.md:
 *
 *  - aos_power_profile    int   0 balanced (default), 1 performance, 2 powersave
 *  - aos_status_metrics   int   bit0 CPU, bit1 RAM, bit2 thermal, bit3 governor
 *  - aos_lock_clock_format string SimpleDateFormat pattern, empty = system default
 *  - aos_qs_layout         string JSON array, empty = AOSP default
 *
 * Writes require the WRITE_SETTINGS app-op; every call degrades to false instead
 * of throwing when the user has not granted it (or the key is not supported).
 */
object AosSettings {

    const val POWER_PROFILE = "aos_power_profile"
    const val STATUS_METRICS = "aos_status_metrics"
    const val LOCK_CLOCK_FORMAT = "aos_lock_clock_format"
    const val QS_LAYOUT = "aos_qs_layout"

    const val PROFILE_BALANCED = 0
    const val PROFILE_PERFORMANCE = 1
    const val PROFILE_POWERSAVE = 2

    const val METRIC_CPU = 1
    const val METRIC_RAM = 2
    const val METRIC_THERMAL = 4
    const val METRIC_GOVERNOR = 8

    private val KNOWN_METRICS = METRIC_CPU or METRIC_RAM or METRIC_THERMAL or METRIC_GOVERNOR

    fun canWrite(context: Context): Boolean = try {
        Settings.System.canWrite(context)
    } catch (t: Throwable) {
        false
    }

    fun powerProfile(context: Context): Int? = readInt(context, POWER_PROFILE)

    fun statusMetrics(context: Context): Int? = readInt(context, STATUS_METRICS)

    fun lockClockFormat(context: Context): String? = readString(context, LOCK_CLOCK_FORMAT)

    fun qsLayout(context: Context): String? = readString(context, QS_LAYOUT)

    /** Rejects values outside 0..2 before touching Settings. */
    fun writePowerProfile(context: Context, value: Int): Boolean {
        if (value < PROFILE_BALANCED || value > PROFILE_POWERSAVE) return false
        return writeInt(context, POWER_PROFILE, value)
    }

    fun writeStatusMetrics(context: Context, mask: Int): Boolean =
        writeInt(context, STATUS_METRICS, mask)

    fun profileLabel(value: Int?): String = when (value) {
        null -> "ayarlanmamış (varsayılan: dengeli)"
        PROFILE_BALANCED -> "dengeli"
        PROFILE_PERFORMANCE -> "performans"
        PROFILE_POWERSAVE -> "tasarruf"
        else -> "geçersiz ($value) — çerçeve dengeliye düşürür"
    }

    fun describeMetrics(mask: Int?): String {
        if (mask == null) return "ayarlanmamış (0)"
        val enabled = buildList {
            if (mask and METRIC_CPU != 0) add("CPU")
            if (mask and METRIC_RAM != 0) add("RAM")
            if (mask and METRIC_THERMAL != 0) add("termal")
            if (mask and METRIC_GOVERNOR != 0) add("governor")
        }
        return if (enabled.isEmpty()) "kapalı" else enabled.joinToString(", ")
    }

    fun unknownMetricBits(mask: Int): Int = mask and KNOWN_METRICS.inv()

    /** Opens the system screen where the user grants WRITE_SETTINGS. */
    fun openWriteSettings(activity: Activity) {
        val intent = Intent(
            Settings.ACTION_MANAGE_WRITE_SETTINGS,
            Uri.parse("package:${activity.packageName}")
        )
        try {
            activity.startActivity(intent)
        } catch (t: Throwable) {
            // no settings activity on this build — the UI keeps the permission note
        }
    }

    private fun readInt(context: Context, key: String): Int? = try {
        Settings.System.getInt(context.contentResolver, key)
    } catch (t: Settings.SettingNotFoundException) {
        null
    } catch (t: Throwable) {
        null
    }

    private fun readString(context: Context, key: String): String? = try {
        Settings.System.getString(context.contentResolver, key)
    } catch (t: Throwable) {
        null
    }

    private fun writeInt(context: Context, key: String, value: Int): Boolean = try {
        Settings.System.putInt(context.contentResolver, key, value)
    } catch (t: Throwable) {
        false
    }
}
