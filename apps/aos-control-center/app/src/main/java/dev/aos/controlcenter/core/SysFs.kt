package dev.aos.controlcenter.core

import java.io.File

/**
 * Defensive reader for /proc and /sys.
 *
 * The Control Center runs as an unprivileged app, so every read may fail with
 * EACCES or a SELinux denial. All helpers return null/empty instead of throwing;
 * the UI renders "erişim yok" for null values.
 */
object SysFs {

    const val NO_ACCESS = "erişim yok"

    fun read(path: String): String? = try {
        val file = File(path)
        if (!file.exists() || !file.canRead()) {
            null
        } else {
            file.readText().trim().ifEmpty { null }
        }
    } catch (t: Throwable) {
        null
    }

    fun readLong(path: String): Long? = read(path)?.toLongOrNull()

    fun lines(path: String): List<String> = try {
        val file = File(path)
        if (!file.exists() || !file.canRead()) emptyList() else file.readLines()
    } catch (t: Throwable) {
        emptyList()
    }

    fun orNoAccess(value: String?): String = value ?: NO_ACCESS

    fun isDir(path: String): Boolean = try {
        File(path).isDirectory
    } catch (t: Throwable) {
        false
    }

    fun list(path: String): List<String> = try {
        File(path).list()?.toList().orEmpty()
    } catch (t: Throwable) {
        emptyList()
    }
}
