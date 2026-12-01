package dev.aos.controlcenter

import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.widget.TextView
import dev.aos.controlcenter.aosd.AosServiceClient
import dev.aos.controlcenter.core.CpuMetrics
import dev.aos.controlcenter.core.Device
import dev.aos.controlcenter.core.Fmt
import dev.aos.controlcenter.core.MemMetrics
import dev.aos.controlcenter.core.PowerMetrics
import dev.aos.controlcenter.core.SysFs

/** Dashboard: identity, uptime and a quick health summary. */
class MainActivity : BaseActivity() {

    override val titleRes = R.string.screen_dashboard

    private lateinit var client: AosServiceClient

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        client = AosServiceClient(applicationContext)
        if (savedInstanceState == null) {
            routeFromIntent(intent)
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        routeFromIntent(intent)
    }

    /**
     * Deep-link helper for the SystemUI "AOS Control" QS tile:
     * `--es aos.screen cpu` opens the CPU screen, and so on. Unknown values are
     * ignored, so an older/newer tile can never crash the app.
     */
    private fun routeFromIntent(intent: Intent?) {
        val screen = intent?.getStringExtra(EXTRA_SCREEN)?.trim()?.lowercase() ?: return
        val target = when (screen) {
            "panel", "dashboard", "main" -> null
            "cpu" -> CpuActivity::class.java
            "memory", "bellek", "ram" -> MemoryActivity::class.java
            "power", "thermal", "guc", "güç" -> PowerActivity::class.java
            "about", "hakkinda", "hakkında" -> AboutActivity::class.java
            else -> null
        } ?: return
        startActivity(Intent(this, target).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP))
    }

    override fun onStart() {
        super.onStart()
        client.bind {
            runOnUiThread {
                if (!isFinishing) {
                    (findViewById<TextView>(R.id.screen_subtitle)).text = subtitle()
                    refresh()
                }
            }
        }
    }

    override fun onStop() {
        super.onStop()
        client.unbind()
    }

    override fun populate() {
        val mem = MemMetrics.read()

        section("Cihaz")
        row("Üretici", Device.manufacturer())
        row("Model", Device.model())
        row("Donanım", Device.hardware())
        row("ABI", Device.abi())
        row("Build kimliği", Build.ID ?: SysFs.NO_ACCESS)

        section("Sistem")
        row("Android", Device.androidVersion())
        row("Güvenlik yaması", Device.securityPatch())
        row("Kernel", Device.kernel())
        row("Çalışma süresi", Fmt.uptime())
        row("Çekirdek / thread", CpuMetrics.coreCount().toString())

        section("Anlık durum")
        row("CPU governor", CpuMetrics.governorsSummary())
        row("Yük ortalaması", CpuMetrics.loadAverage())
        row("RAM", Fmt.percent(mem.usedPercent()) + "  (" + Fmt.kb(mem.used()) + " / " + Fmt.kb(mem.total()) + ")")
        row("Termal bölgeler", PowerMetrics.thermalZones().size.toString() + " bölge")

        section("aosd (AIDL)")
        row("Bağlantı", client.state.label)
        client.detail?.let { row("Ayrıntı", it, mono = true) }
        if (client.state == AosServiceClient.State.CONNECTED) {
            val metrics = client.metrics()
            if (metrics == null) {
                row("getMetrics()", "yanıt alınamadı")
            } else {
                row("getMetrics()", metrics.take(1200), mono = true)
            }
        } else {
            note("aosd bulunamadı; metrikler doğrudan /proc ve /sys dosyalarından okunuyor.")
        }
        note("Değerler her ekran açılışında ve 'Yenile' ile yeniden okunur.")
    }

    companion object {
        /**
         * Optional string extra for launcher-style starts (SystemUI QS tile):
         * "aos.screen" = panel | cpu | memory | power | about.
         * Unknown values are ignored.
         */
        const val EXTRA_SCREEN = "aos.screen"

        const val SCREEN_PANEL = "panel"
        const val SCREEN_CPU = "cpu"
        const val SCREEN_MEMORY = "memory"
        const val SCREEN_POWER = "power"
        const val SCREEN_ABOUT = "about"
    }
}
