// AIDL stub for the (future) AOS native daemon.
// aosd (C++) will publish this interface under package dev.aos.aosd; the
// Control Center binds to it opportunistically and falls back to reading
// /proc and /sys directly when the service is not installed.
package dev.aos.controlcenter;

interface IAosService {
    /**
     * Returns a JSON document with daemon-collected metrics:
     * { "version": int, "uptime_s": long, "cpu": {...}, "memory": {...}, "thermal": [...] }
     */
    String getMetrics();
}
