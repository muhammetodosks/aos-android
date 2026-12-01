/*
 * HOST-ONLY STUB implementation — lets `make host` link a runnable aosd for
 * CLI/parser verification on a machine without libbinder_ndk. The resulting
 * binary is NOT the device daemon: binder registration always fails, so only
 * --once/--print-thermal/--validate-config/--write-default and --no-binder
 * daemon runs are meaningful.
 */
#include <binder_ndk.h>

#include <unistd.h>

binder_status_t AServiceManager_addService(AIBinder* /*binder*/,
                                           const char* /*instance*/) {
    return STATUS_UNKNOWN_ERROR;
}

void ABinderProcess_setThreadPoolMaxThreadCount(uint32_t /*num_threads*/) {}

void ABinderProcess_joinThreadPool() {}

uid_t AIBinder_getCallingUid() { return ::getuid(); }
