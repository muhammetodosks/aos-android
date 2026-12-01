package dev.aos.controlcenter.core

import android.os.Build

/** Build-level device identity, with a readable fallback for empty fields. */
object Device {

    fun manufacturer(): String = Build.MANUFACTURER ?: SysFs.NO_ACCESS

    fun model(): String = Build.MODEL ?: SysFs.NO_ACCESS

    fun summary(): String = "${manufacturer()} ${model()} · Android ${androidVersion()}"

    fun androidVersion(): String = "${Build.VERSION.RELEASE ?: "?"} (API ${Build.VERSION.SDK_INT})"

    fun securityPatch(): String = Build.VERSION.SECURITY_PATCH ?: SysFs.NO_ACCESS

    fun kernel(): String = System.getProperty("os.version") ?: SysFs.NO_ACCESS

    fun abi(): String =
        Build.SUPPORTED_ABIS?.joinToString(", ")?.ifEmpty { null } ?: SysFs.NO_ACCESS

    fun hardware(): String = Build.HARDWARE ?: SysFs.NO_ACCESS
}
