# Host-only stubs used by `make check` / `make test`.
#
# These headers are NOT compiled into the device build: Android.bp lists only
# the daemon sources and links the real libbinder_ndk plus the AIDL module.
# They exist so `g++ -fsyntax-only -Istubs` can type-check the same translation
# units on a machine without an AOSP checkout.
#
# Keep them in sync with the AIDL file and with the libbinder_ndk APIs the
# daemon uses. If the AIDL interface gains a method, this stub must gain it too
# (the host test build will fail loudly otherwise).
