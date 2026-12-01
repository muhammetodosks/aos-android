package dev.aos.controlcenter

import dev.aos.controlcenter.core.Fmt
import dev.aos.controlcenter.core.MemMetrics
import dev.aos.controlcenter.core.SysFs

/** Memory screen: /proc/meminfo, swap and zRAM. */
class MemoryActivity : BaseActivity() {

    override val titleRes = R.string.screen_memory

    override fun populate() {
        val mem = MemMetrics.read()

        section("RAM (/proc/meminfo)")
        row("Toplam (MemTotal)", Fmt.kb(mem.kb("MemTotal")))
        row("Kullanılabilir (MemAvailable)", Fmt.kb(mem.kb("MemAvailable")))
        row("Boş (MemFree)", Fmt.kb(mem.kb("MemFree")))
        row("Önbellek (Cached)", Fmt.kb(mem.kb("Cached")))
        row("Tampon (Buffers)", Fmt.kb(mem.kb("Buffers")))
        row("Paylaşılan (Shmem)", Fmt.kb(mem.kb("Shmem")))
        row("Kullanım", Fmt.percent(mem.usedPercent()))

        section("Swap")
        row("Swap toplam", Fmt.kb(mem.kb("SwapTotal")))
        row("Swap boş", Fmt.kb(mem.kb("SwapFree")))

        section("zRAM")
        val zram = MemMetrics.zram()
        if (zram.devices.isEmpty()) {
            if (SysFs.read("/proc/swaps") == null) {
                row("/proc/swaps", SysFs.NO_ACCESS)
            } else {
                row("zram aygıtı", "yok")
            }
        } else {
            for (device in zram.devices) {
                row(
                    device.name,
                    "swap " + Fmt.kb(device.swapSizeKb) + " · kullanılan " + Fmt.kb(device.usedKb)
                )
            }
            row("Sıkıştırma", zram.algorithm ?: SysFs.NO_ACCESS, mono = true)
            zram.mmStat?.let { note("mm_stat: $it") }
        }

        section("Bellek baskısı (PSI)")
        val pressure = MemMetrics.pressure()
        if (pressure == null) {
            row("/proc/pressure/memory", SysFs.NO_ACCESS)
        } else {
            note(pressure)
        }
        note("Değerler /proc/meminfo, /proc/swaps ve /sys/block/zram* üzerinden okunur.")
    }
}
