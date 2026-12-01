package dev.aos.controlcenter.core

/** Parsed /proc/meminfo, values in kB. */
data class MemInfo(val fields: Map<String, Long>) {
    fun kb(key: String): Long? = fields[key]

    fun total(): Long? = kb("MemTotal")

    fun available(): Long? = kb("MemAvailable")

    fun used(): Long? = total()?.let { totalKb -> available()?.let { availableKb -> totalKb - availableKb } }

    fun usedPercent(): Double? = total()?.takeIf { it > 0L }?.let { totalKb ->
        used()?.let { it * 100.0 / totalKb }
    }
}

data class ZramDevice(val name: String, val swapSizeKb: Long?, val usedKb: Long?)

data class ZramInfo(val devices: List<ZramDevice>, val algorithm: String?, val mmStat: String?)

object MemMetrics {

    fun read(): MemInfo {
        val fields = LinkedHashMap<String, Long>()
        for (line in SysFs.lines("/proc/meminfo")) {
            val parts = line.split(":")
            if (parts.size != 2) continue
            val value = parts[1].trim().split(Regex("\\s+")).firstOrNull()?.toLongOrNull() ?: continue
            fields[parts[0].trim()] = value
        }
        return MemInfo(fields)
    }

    fun zram(): ZramInfo {
        val devices = ArrayList<ZramDevice>()
        for (line in SysFs.lines("/proc/swaps").drop(1)) {
            val cols = line.trim().split(Regex("\\s+"))
            if (cols.size < 3) continue
            val name = cols[0]
            if (!name.contains("zram")) continue
            devices.add(
                ZramDevice(
                    name = name,
                    swapSizeKb = cols[2].toLongOrNull(),
                    usedKb = cols.getOrNull(3)?.toLongOrNull()
                )
            )
        }
        val blockName = devices.firstOrNull()?.name?.substringAfterLast('/')
        val algorithm = blockName?.let { SysFs.read("/sys/block/$it/comp_algorithm") }
        val mmStat = blockName?.let { SysFs.read("/sys/block/$it/mm_stat") }
        return ZramInfo(devices, algorithm, mmStat)
    }

    fun pressure(): String? = SysFs.read("/proc/pressure/memory")
}
