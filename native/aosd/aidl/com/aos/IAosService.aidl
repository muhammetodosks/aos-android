/*
 * Copyright (C) 2026 The AOS Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 */

package com.aos;

/**
 * AOS system control surface, implemented by the native daemon /system/bin/aosd.
 *
 * This is a system-internal (unstable) AIDL interface: it is not part of the
 * VINTF stable set and is not reachable from vendor processes.
 *
 * Payload convention: metrics and thermal data are returned as compact JSON
 * documents. Schema:
 *
 *   getMetrics() -> {
 *     "schema": 1,
 *     "mem":     { "total_kb", "free_kb", "available_kb", "buffers_kb",
 *                  "cached_kb", "swap_total_kb", "swap_free_kb",
 *                  "zram_swap_used_kb" },
 *     "cpu":     { "busy_pct": double|null, "total_jiffies", "idle_jiffies",
 *                  "policies": [ { "policy", "governor", "cur_khz",
 *                                  "min_khz", "max_khz",
 *                                  "available_governors" } ] },
 *     "zram":    { "present", "disksize_bytes", "orig_data_bytes",
 *                  "mem_used_bytes", "compr_data_bytes", "ratio" },
 *     "thermal": { "zones": [ { "zone", "type", "temp_mc" } ], "max_c_mc" },
 *     "load":    { "one", "five", "fifteen" },
 *     "uptime_s": double
 *   }
 *
 *   getThermal() -> { "zones": [...], "max_c_mc": int }
 *
 * JSON (instead of a Parcelable) keeps the wire format identical to
 * /data/system/aos/config.json, avoids cross-language Parcelable versioning and
 * lets the Kotlin client degrade gracefully when fields are added. The daemon
 * caps payload size and escapes all strings, so the document is always valid.
 *
 * Security: setGovernor/setZramSize/applyProfile are privileged operations.
 * aosd rejects callers whose UID is not root or system (EX_SECURITY); the
 * framework is expected to sit in front of this interface and enforce
 * android.permission.AOS_CONTROL for applications. Do not rely on SELinux
 * alone here: binder calls from an allowed domain still need a permission
 * check, which is why the UID gate lives in the daemon.
 *
 * @hide
 */
interface IAosService {
    /** Full system snapshot as JSON, see the schema above. */
    String getMetrics();

    /** Thermal snapshot as JSON; cheap enough to poll (2 file reads/zone). */
    String getThermal();

    /**
     * Select a cpufreq governor.
     * @param target    "all" or a policy index: "policy0", "policy:0" or "cpu3".
     * @param governor  Must appear in scaling_available_governors.
     * @return true when every targeted policy accepted the governor.
     */
    boolean setGovernor(in String target, in String governor);

    /**
     * Resize /dev/block/zram0.
     * @param sizeMb 64..16384 MiB. Fails with a busy error if the device holds
     *               active swap and zram.swapon is not enabled in config.json.
     */
    boolean setZramSize(int sizeMb);

    /**
     * Apply a named profile from config.json ("powersave", "balanced",
     * "performance", or any user-defined profile).
     */
    boolean applyProfile(in String profile);
}
