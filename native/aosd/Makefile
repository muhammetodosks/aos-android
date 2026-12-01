# AOS aosd — host-side verification (no AOSP tree required).
#
#   make check       type-check every daemon translation unit (incl. binder)
#   make test        build and run the host unit/integration tests
#   make check-aidl  structural validation of IAosService.aidl
#   make all         check + test + check-aidl
#
# These are the only commands claimed as verified in native/aosd/README.md.
# They do NOT prove the Soong build works; that requires an AOSP tree (CI).
#
# Requires: g++ >= 9 (C++17), make, python3.

CXX      ?= g++
PYTHON   ?= python3
CXXSTD   := -std=c++17
WARN     := -Wall -Wextra -Werror -Wpedantic -Wshadow
CPPFLAGS := -DAOS_HOST_BUILD -Istubs -I.
CXXFLAGS := $(CXXSTD) $(WARN) $(CPPFLAGS)

# Everything that ships on device, compiled the same way.
DAEMON_SRCS := \
	main.cpp \
	metrics.cpp \
	config.cpp \
	controller.cpp \
	system_io.cpp \
	binder_service.cpp \
	log.cpp

# Sources linked into the host test binary (no binder, no main()).
LIB_SRCS := metrics.cpp config.cpp controller.cpp system_io.cpp log.cpp

OUT_DIR  := out
TEST_BIN := $(OUT_DIR)/aosd_host_test
HOST_BIN := $(OUT_DIR)/aosd-host
AIDL     := aidl/com/aos/IAosService.aidl

.PHONY: all check syntax test check-aidl host clean
all: check test check-aidl

# --- 0. Runnable host binary (binder stubbed) ----------------------------
# For CLI/parser evidence only; see stubs/binder_ndk_stub.cpp.
host: $(HOST_BIN)

$(HOST_BIN): $(DAEMON_SRCS) stubs/binder_ndk_stub.cpp $(wildcard *.h) stubs/binder_ndk.h \
             stubs/aidl/com/aos/IAosService.h
	@mkdir -p $(OUT_DIR)
	$(CXX) $(CXXFLAGS) $(DAEMON_SRCS) stubs/binder_ndk_stub.cpp -o $@

# --- 1. Syntax / type check of the real device sources ---------------------
check: syntax

syntax:
	@echo "== g++ $(CXXSTD) -fsyntax-only ($(words $(DAEMON_SRCS)) translation units)"
	$(CXX) $(CXXFLAGS) -fsyntax-only $(DAEMON_SRCS)
	@echo "== syntax check OK"

# --- 2. Host unit + integration tests -------------------------------------
test: $(TEST_BIN)
	@echo "== running host tests"
	./$(TEST_BIN)

$(TEST_BIN): tests/host/aosd_host_test.cpp $(LIB_SRCS) $(wildcard *.h) stubs/binder_ndk.h
	@mkdir -p $(OUT_DIR)
	$(CXX) $(CXXFLAGS) -Itests/host tests/host/aosd_host_test.cpp $(LIB_SRCS) -o $@

# --- 3. AIDL structural check ---------------------------------------------
check-aidl:
	@echo "== validating $(AIDL)"
	$(PYTHON) tests/host/check_aidl.py $(AIDL)

clean:
	rm -rf $(OUT_DIR)
