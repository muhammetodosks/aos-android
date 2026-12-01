package dev.aos.controlcenter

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
}
