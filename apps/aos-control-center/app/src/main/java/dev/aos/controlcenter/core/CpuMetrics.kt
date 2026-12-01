package dev.aos.controlcenter.core

/** Per-core CPU state gathered from /sys/devices/system/cpu. */
data class CoreInfo(
    val index: Int,
    val online: Boolean,
    val governor: String?,
    val curKhz: Long?,
    val minKhz: Long?,
    val maxKhz: Long?,
    val availableGovernors: String?
)

object CpuMetrics {

    private const val CPU_ROOT = "/sys/devices/system/cpu"

    fun coreCount(): Int {
        val present = SysFs.read("$CPU_ROOT/present")
        val parsed = present?.split('-')?.lastOrNull()?.toIntOrNull()?.plus(1)
        return parsed ?: Runtime.getRuntime().availableProcessors()
    }

    fun cores(): List<CoreInfo> = (0 until coreCount()).map { index ->
        val dir = "$CPU_ROOT/cpu$index"
        val onlineRaw = SysFs.read("$dir/online")
        val online = when {
            onlineRaw == null -> index == 0 // cpu0 has no online node and is always up
            else -> onlineRaw == "1"
        }
        val freqDir = "$dir/cpufreq"
        CoreInfo(
            index = index,
            online = online,
            governor = SysFs.read("$freqDir/scaling_governor"),
            curKhz = SysFs.readLong("$freqDir/scaling_cur_freq"),
            minKhz = SysFs.readLong("$freqDir/cpuinfo_min_freq"),
            maxKhz = SysFs.readLong("$freqDir/cpuinfo_max_freq"),
            availableGovernors = SysFs.read("$freqDir/scaling_available_governors")
        )
    }

    fun governorsSummary(cores: List<CoreInfo> = cores()): String {
        val governors = cores.mapNotNull { it.governor }.distinct()
        return when {
            governors.isEmpty() -> SysFs.NO_ACCESS
            governors.size == 1 -> governors.first()
            else -> governors.joinToString(", ")
        }
    }

    fun loadAverage(): String =
        SysFs.read("/proc/loadavg")?.split(" ")?.take(3)?.joinToString("  ") ?: SysFs.NO_ACCESS

    fun cpufreqReadable(): Boolean = SysFs.isDir("$CPU_ROOT/cpu0/cpufreq")
}
