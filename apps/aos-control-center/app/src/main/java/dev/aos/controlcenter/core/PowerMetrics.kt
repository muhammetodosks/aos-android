package dev.aos.controlcenter.core

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager

data class ThermalZone(val name: String, val type: String?, val milliC: Long?)

data class PowerSupply(
    val name: String,
    val type: String?,
    val status: String?,
    val capacity: Int?,
    val tempTenths: Int?,
    val voltageUv: Long?
)

data class BatteryState(
    val level: Int?,
    val scale: Int,
    val percent: Int?,
    val status: String?,
    val health: String?,
    val tempTenths: Int?,
    val voltageMv: Int?,
    val plugged: String?
)

object PowerMetrics {

    fun thermalZones(): List<ThermalZone> {
        val root = "/sys/class/thermal"
        val entries = SysFs.list(root)
            .filter { it.startsWith("thermal_zone") }
            .sortedBy { it.removePrefix("thermal_zone").toIntOrNull() ?: Int.MAX_VALUE }
        return entries.map { entry ->
            val base = "$root/$entry"
            ThermalZone(
                name = entry,
                type = SysFs.read("$base/type"),
                milliC = SysFs.readLong("$base/temp")
            )
        }
    }

    fun powerSupplies(): List<PowerSupply> {
        val root = "/sys/class/power_supply"
        return SysFs.list(root).sorted().map { name ->
            val base = "$root/$name"
            PowerSupply(
                name = name,
                type = SysFs.read("$base/type"),
                status = SysFs.read("$base/status"),
                capacity = SysFs.read("$base/capacity")?.toIntOrNull(),
                tempTenths = SysFs.read("$base/temp")?.toIntOrNull(),
                voltageUv = SysFs.readLong("$base/voltage_now")
            )
        }
    }

    fun battery(context: Context): BatteryState? {
        val intent = try {
            context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        } catch (t: Throwable) {
            null
        } ?: return null

        val level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
        val scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, -1)
        val percent = if (level >= 0 && scale > 0) (level * 100 / scale) else null

        return BatteryState(
            level = if (level >= 0) level else null,
            scale = scale,
            percent = percent,
            status = statusLabel(intent.getIntExtra(BatteryManager.EXTRA_STATUS, -1)),
            health = healthLabel(intent.getIntExtra(BatteryManager.EXTRA_HEALTH, -1)),
            tempTenths = intent.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, Int.MIN_VALUE)
                .takeUnless { it == Int.MIN_VALUE },
            voltageMv = intent.getIntExtra(BatteryManager.EXTRA_VOLTAGE, -1).takeIf { it > 0 },
            plugged = pluggedLabel(intent.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0))
        )
    }

    private fun statusLabel(status: Int): String? = when (status) {
        BatteryManager.BATTERY_STATUS_CHARGING -> "şarj oluyor"
        BatteryManager.BATTERY_STATUS_DISCHARGING -> "deşarj"
        BatteryManager.BATTERY_STATUS_FULL -> "dolu"
        BatteryManager.BATTERY_STATUS_NOT_CHARGING -> "şarj olmuyor"
        BatteryManager.BATTERY_STATUS_UNKNOWN -> null
        else -> null
    }

    private fun healthLabel(health: Int): String? = when (health) {
        BatteryManager.BATTERY_HEALTH_GOOD -> "iyi"
        BatteryManager.BATTERY_HEALTH_OVERHEAT -> "aşırı ısınma"
        BatteryManager.BATTERY_HEALTH_DEAD -> "ölü"
        BatteryManager.BATTERY_HEALTH_OVER_VOLTAGE -> "aşırı voltaj"
        BatteryManager.BATTERY_HEALTH_UNSPECIFIED_FAILURE -> "arıza"
        BatteryManager.BATTERY_HEALTH_COLD -> "soğuk"
        else -> null
    }

    private fun pluggedLabel(plugged: Int): String? = when (plugged) {
        BatteryManager.BATTERY_PLUGGED_AC -> "AC"
        BatteryManager.BATTERY_PLUGGED_USB -> "USB"
        BatteryManager.BATTERY_PLUGGED_WIRELESS -> "kablosuz"
        0 -> "yok"
        else -> null
    }
}
