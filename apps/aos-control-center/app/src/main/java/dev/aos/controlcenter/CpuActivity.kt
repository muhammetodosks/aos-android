package dev.aos.controlcenter

import dev.aos.controlcenter.core.CpuMetrics
import dev.aos.controlcenter.core.Fmt
import dev.aos.controlcenter.core.SysFs

/** CPU screen: governor, per-core frequencies and load. */
class CpuActivity : BaseActivity() {

    override val titleRes = R.string.screen_cpu

    override fun populate() {
        val cores = CpuMetrics.cores()

        section("Özet")
        row("Çekirdek sayısı", CpuMetrics.coreCount().toString())
        row("Governor", CpuMetrics.governorsSummary(cores))
        row("Yük ortalaması (1/5/15 dk)", CpuMetrics.loadAverage())
        row("cpufreq kökü", if (CpuMetrics.cpufreqReadable()) "okunabilir" else SysFs.NO_ACCESS)

        section("Çekirdekler")
        for (core in cores) {
            val governor = core.governor ?: SysFs.NO_ACCESS
            val value = when {
                !core.online -> "çevrimdışı"
                core.curKhz == null && core.maxKhz == null -> SysFs.NO_ACCESS
                else -> Fmt.mhz(core.curKhz) + " / " + Fmt.mhz(core.maxKhz)
            }
            row("cpu${core.index} · $governor", value)
        }

        val governorLists = cores.mapNotNull { it.availableGovernors }.distinct()
        section("Kullanılabilir governor'lar")
        if (governorLists.isEmpty()) {
            row("scaling_available_governors", SysFs.NO_ACCESS)
        } else {
            for (list in governorLists) note(list)
        }

        section("Kaynaklar")
        row("cpufreq dizini", "/sys/devices/system/cpu/cpu*/cpufreq", mono = true)
        row("/proc/loadavg", SysFs.read("/proc/loadavg") ?: SysFs.NO_ACCESS, mono = true)
        note("Frekanslar kHz olarak okunur, MHz olarak gösterilir. Çevrimdışı çekirdeklerde cpufreq düğümleri bulunmaz.")
    }
}
