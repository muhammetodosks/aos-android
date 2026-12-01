package dev.aos.controlcenter

import android.content.pm.PackageInfo
import android.os.Build
import android.os.Bundle
import dev.aos.controlcenter.aosd.AosServiceClient
import dev.aos.controlcenter.core.AosSettings
import dev.aos.controlcenter.core.Device
import dev.aos.controlcenter.core.SysFs

/** About screen: app identity, AOS role and the AIDL contract. */
class AboutActivity : BaseActivity() {

    override val titleRes = R.string.screen_about

    override fun populate() {
        val info: PackageInfo? = try {
            @Suppress("DEPRECATION")
            packageManager.getPackageInfo(packageName, 0)
        } catch (t: Throwable) {
            null
        }

        section("Uygulama")
        row("Ad", getString(R.string.app_name))
        row("Paket", packageName)
        row("Sürüm", info?.versionName ?: SysFs.NO_ACCESS)
        row("Sürüm kodu", info?.let { it.longVersionCode.toString() } ?: SysFs.NO_ACCESS)
        row("minSdk / targetSdk", "30 / 34")
        row("Derleme türü", BuildConfig.BUILD_TYPE)
        row("İmza", if (BuildConfig.DEBUG) "debug" else "release")

        section("AOS")
        row("Katman", "Uygulama (Control Center)")
        row("Veri kaynakları", "/proc, /sys, AIDL")
        row("Servis sağlayıcı", "aosd (native daemon)")
        note("Bu uygulama AOS'un denetim merkezidir: CPU, bellek, güç ve termal durumu gösterir. aosd yoksa /proc ve /sys üzerinden okur.")

        section("AOS ayarları (Settings.System)")
        row("aos_power_profile", AosSettings.profileLabel(AosSettings.powerProfile(this)), mono = false)
        row(
            "aos_status_metrics",
            (AosSettings.statusMetrics(this) ?: 0).toString() + " · " +
                AosSettings.describeMetrics(AosSettings.statusMetrics(this))
        )
        row(
            "aos_lock_clock_format",
            AosSettings.lockClockFormat(this)?.ifEmpty { "boş (sistem varsayılanı)" }
                ?: "ayarlanmamış (sistem varsayılanı)"
        )
        row(
            "aos_qs_layout",
            AosSettings.qsLayout(this)?.ifEmpty { "boş (AOSP varsayılanı)" }
                ?: "ayarlanmamış (AOSP varsayılanı)"
        )
        note("Anahtarlar framework'te @hide; burada literal adlar kullanılır. Yazma işlemleri Güç ekranındadır ve WRITE_SETTINGS izni ister.")

        section("AIDL sözleşmesi")
        row("Arayüz", "dev.aos.controlcenter.IAosService")
        row("Metot", "String getMetrics()")
        row("Servis paketi", AosServiceClient.PACKAGE, mono = true)
        row("Servis sınıfı", AosServiceClient.SERVICE, mono = true)
        row("Action", AosServiceClient.ACTION, mono = true)
        note("Servis bulunamazsa bağlantı sessizce düşer; ekranlar 'servis yok' durumunda da dolar.")

        section("Cihaz")
        row("Üretici", Device.manufacturer())
        row("Model", Device.model())
        row("Android", Device.androidVersion())
        row("Kernel", Device.kernel())
        row("ABI", Device.abi())
    }
}
