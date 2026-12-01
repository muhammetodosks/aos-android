# AOS — local developer entry points.
#
# Full AOSP/LineageOS builds do NOT run here (8 GB / 4 threads). They run in
# ci/aos-full-build.yml on a big runner. See docs/BUILD.md.

SHELL := /bin/bash
.DEFAULT_GOAL := help

.PHONY: help env prebuilt app patches-check ci-lint run-emulator

help: ## list targets
	@echo "AOS make targets:"
	@grep -E '^[a-zA-Z_-]+:.*?## .*$$' $(MAKEFILE_LIST) \
		| awk 'BEGIN {FS = ":.*?## "}; {printf "  %-14s %s\n", $$1, $$2}'
	@echo
	@echo "Env: AOS_PREBUILT_DIR, AOS_PREBUILT_URL, AOSP_TREE, AOS_AVD"

env: ## check RAM/cores/disk/java/git/repo/adb/emulator (PASS/WARN/FAIL)
	@./scripts/env-check.sh

prebuilt: ## verify (and optionally download) the prebuilt base image
	@./scripts/fetch-prebuilt.sh

app: ## build AOS Control Center APK (RAM-limited Gradle)
	@./scripts/build-app.sh

patches-check: ## lint patches; dry-run against $(AOSP_TREE) when set
	@./scripts/apply-patches.sh --lint-only
	@if [ -n "$(AOSP_TREE)" ]; then \
		./scripts/apply-patches.sh "$(AOSP_TREE)" --dry-run; \
	else \
		echo "AOSP_TREE not set — lint only. Example: make patches-check AOSP_TREE=/path/to/aosp"; \
	fi

ci-lint: ## bash -n, shellcheck, YAML parse, Makefile dry-run
	@set -e; \
	echo "== bash -n =="; \
	for f in scripts/*.sh; do bash -n "$$f"; echo "  OK $$f"; done; \
	echo "== shellcheck =="; \
	if command -v shellcheck >/dev/null 2>&1; then \
		shellcheck -x scripts/*.sh && echo "  OK shellcheck"; \
	else \
		echo "  SKIP shellcheck not installed"; \
	fi; \
	echo "== YAML =="; \
	python3 -c "import glob, yaml; files = sorted(glob.glob('ci/*.yml')); [yaml.safe_load(open(f)) for f in files]; print('  OK ' + ', '.join(files) if files else '  no ci/*.yml')"; \
	echo "== Makefile =="; \
	$(MAKE) -n env app patches-check >/dev/null && echo "  OK Makefile targets parse"

run-emulator: ## boot the ATD AVD headless, print fingerprint, shut down
	@./scripts/run-emulator.sh
