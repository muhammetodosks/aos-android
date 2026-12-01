package dev.aos.controlcenter

import android.widget.Toast
import dev.aos.controlcenter.core.AosSettings
import dev.aos.controlcenter.core.Fmt
import dev.aos.controlcenter.core.PowerMetrics
import dev.aos.controlcenter.core.SysFs
import java.util.Locale

/**
 * Power/thermal screen, plus the AOS framework settings it owns:
 * a power profile (Settings.System.aos_power_profile) and the status-bar
 * metric mask (aos_status_metrics).
 */
class PowerActivity : BaseActivity() {

    override val titleRes = R.string.screen_power

    override fun populate() {
        val canWrite = AosSettings.canWrite(this)

        section("AOS güç profili")
        row("Geçerli", AosSettings.profileLabel(AosSettings.powerProfile(this)))
        row("Anahtar", AosSettings.POWER_PROFILE, mono = true)
        row("Yazma izni", if (canWrite) "var" else "yok (WRITE_SETTINGS)")
        actionsRow(
            "Dengeli" to { setProfile(AosSettings.PROFILE_BALANCED) },
            "Performans" to { setProfile(AosSettings.PROFILE_PERFORMANCE) },
            "Tasarruf" to { setProfile(AosSettings.PROFILE_POWERSAVE) }
        )
        if (!canWrite) {
            actionsRow("Yazma izni ver" to { AosSettings.openWriteSettings(this) })
        }
        note("Değer Settings.System.aos_power_profile anahtarına yazılır; framework PowerManagerService uygular (aosd). İzin yoksa değer değişmez.")
        note("Not: stok Android'de özel anahtarlar SettingsProvider tarafından reddedilir; AOS derlemesinde bu anahtarların Settings.System.PUBLIC_SETTINGS listesine eklenmesi gerekir (framework patch).")

        val mask = AosSettings.statusMetrics(this) ?: 0
        section("Durum çubuğu metrikleri")
        row("aos_status_metrics", mask.toString())
        row("Açık", AosSettings.describeMetrics(mask))
        actionsRow(
            "CPU" to { toggleMetric(AosSettings.METRIC_CPU) },
            "RAM" to { toggleMetric(AosSettings.METRIC_RAM) },
            "Termal" to { toggleMetric(AosSettings.METRIC_THERMAL) },
            "Governor" to { toggleMetric(AosSettings.METRIC_GOVERNOR) }
        )
        note("Bit0 CPU, bit1 RAM, bit2 termal, bit3 governor. SystemUI durum çubuğu bu maskeyi okur; bilinmeyen bitler korunur.")

        section("Pil")
        val battery = PowerMetrics.battery(this)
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

    private fun setProfile(value: Int) {
        val ok = AosSettings.writePowerProfile(this, value)
        val message = if (ok) {
            "Güç profili: " + AosSettings.profileLabel(value)
        } else {
            failureMessage()
        }
        toast(message)
        refresh()
    }

    private fun toggleMetric(bit: Int) {
        val current = AosSettings.statusMetrics(this) ?: 0
        val next = current xor bit
        val ok = AosSettings.writeStatusMetrics(this, next)
        toast(if (ok) "aos_status_metrics = $next" else failureMessage())
        refresh()
    }

    private fun failureMessage(): String =
        if (!AosSettings.canWrite(this)) {
            "Yazılamadı: WRITE_SETTINGS izni yok"
        } else {
            "Yazılamadı: anahtar SettingsProvider tarafından kısıtlı (PUBLIC_SETTINGS)"
        }

    private fun toast(message: String) {
        Toast.makeText(this, message, Toast.LENGTH_SHORT).show()
    }
}
