package dev.aos.controlcenter

import dev.aos.controlcenter.core.Fmt
import dev.aos.controlcenter.core.PowerMetrics
import dev.aos.controlcenter.core.SysFs
import java.util.Locale

/** Power/thermal screen: battery, thermal zones and power supplies. */
class PowerActivity : BaseActivity() {

    override val titleRes = R.string.screen_power

    override fun populate() {
        val battery = PowerMetrics.battery(this)

        section("Pil")
        if (battery == null) {
            row("Pil durumu", SysFs.NO_ACCESS)
        } else {
            row("Seviye", battery.percent?.let { "$it %" } ?: SysFs.NO_ACCESS)
            row("Durum", battery.status ?: SysFs.NO_ACCESS)
            row("Sağlık", battery.health ?: SysFs.NO_ACCESS)
            row("Sıcaklık", Fmt.celsiusTenths(battery.tempTenths))
            row(
                "Voltaj",
                battery.voltageMv?.let { String.format(Locale.US, "%.3f V", it / 1000.0) }
                    ?: SysFs.NO_ACCESS
            )
            row("Güç kaynağı", battery.plugged ?: SysFs.NO_ACCESS)
        }

        section("Termal bölgeler (/sys/class/thermal)")
        val zones = PowerMetrics.thermalZones()
        if (zones.isEmpty()) {
            row(
                "/sys/class/thermal",
                if (SysFs.isDir("/sys/class/thermal")) SysFs.NO_ACCESS else "yok"
            )
        } else {
            for (zone in zones) {
                val label = zone.type ?: zone.name
                row("$label (${zone.name})", Fmt.celsiusMilli(zone.milliC))
            }
        }

        section("Güç kaynakları (/sys/class/power_supply)")
        val supplies = PowerMetrics.powerSupplies()
        if (supplies.isEmpty()) {
            row(
                "/sys/class/power_supply",
                if (SysFs.isDir("/sys/class/power_supply")) SysFs.NO_ACCESS else "yok"
            )
        } else {
            for (supply in supplies) {
                val parts = listOfNotNull(
                    supply.type,
                    supply.status,
                    supply.capacity?.let { "$it %" },
                    supply.tempTenths?.let { Fmt.celsiusTenths(it) },
                    supply.voltageUv?.let { String.format(Locale.US, "%.3f V", it / 1_000_000.0) }
                )
                row(supply.name, parts.joinToString(" · ").ifEmpty { SysFs.NO_ACCESS })
            }
        }

        note("Pil bilgisi ACTION_BATTERY_CHANGED üzerinden, termal veriler sysfs'ten okunur. Yetkisiz düğümler 'erişim yok' olarak gösterilir.")
    }
}
