# Thin convenience wrapper around the CMake build.
#
# make deps
#     download external libraries (pinned by commit hash, see scripts/deps.json)
#
# make
#     build everything (Release) into build/
#
# make debug
#     build with debug info / no optimization
#
# make run-cli ARGS="data --query '{...}'"
#
# make run-segment ARGS="score.krn --length 4"
#     the same for chorale-segment, which prepares a score (MusicXML
#     conversion, grand staff split -- four-voice **kern passes through)
#     and cuts it into segments, each with the query that searches the
#     corpus for it
#
# make run-check ARGS="score.krn"
#     the same for chorale-check, which prepares a score the same
#     way and checks it for errors in the setting (parallel fifths and octaves, for now)
#
# make test
#     build and run the tests/ suite (see tests/test_framework.hpp). Runs
#     each test binary directly instead of through ctest, so you get its
#     own output with none of ctest's own reporter scaffolding around it
#
# make run-tests
#     the same test run, but without building first -- for when you know
#     build/ is current and want to skip the cmake round trip
#
# make run-tests-if-changed
#     run-tests, but only if a test binary, chorale-search or a fixture
#     is newer than the last passing run (build/.tests-passed)
#
# make run-test-diminutions
#     check the queries of queries/diminutions.json against the chorales
#     annotated in ../annotations/bach-diminutions.json and, as a test of
#     its own, against the passages of
#     ../annotations/bach-diminution-test-cases.json, outside of the suite
#
# make clean
#     remove build/. Leaves external/ alone on purpose, so the next build
#     needs no network -- fetch-deps.sh sees its .fetched marker and skips
#
# make clean-deps
#     remove external/, forcing the next `make deps` to download again.
#     Rarely needed: changing a pin in deps.json already invalidates the
#     marker by itself. This is for a half-extracted or corrupt state
#
# make distclean
#     clean + clean-deps, i.e. back to a freshly cloned tree

SHELL     := /bin/bash
BUILD_DIR := build
JOBS      ?= $(shell nproc 2>/dev/null || echo 4)

.PHONY: all deps debug clean clean-deps distclean run-cli run-segment run-check test run-tests run-tests-if-changed run-test-diminutions
.DEFAULT_GOAL := all

deps:
	./scripts/fetch-deps.sh

all: deps
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD_DIR) -j$(JOBS)

debug: deps
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD_DIR) -j$(JOBS)

clean:
	rm -rf $(BUILD_DIR)

clean-deps:
	rm -rf external

distclean: clean clean-deps

run-cli: all
	./$(BUILD_DIR)/chorale-search $(ARGS)

run-segment: all
	./$(BUILD_DIR)/chorale-segment $(ARGS)

run-check: all
	./$(BUILD_DIR)/chorale-check $(ARGS)

test: all
	$(MAKE) run-tests

# The test run without a build in front of it. The root Makefile uses this so
# it can do its single `make -C chorale-search` up front and still run the
# suite, instead of triggering a second configure+build through `test`.
run-tests:
	$(run_test_suite)

run-test-diminutions:
	cd $(BUILD_DIR) && { ./test_diminutions; annotated=$$?; ./test_diminution_test_cases && exit $$annotated; }

TESTS_PASSED := $(BUILD_DIR)/.tests-passed

# Evaluated in the sub-make after the build, so the binaries it lists are the fresh ones.
TEST_INPUTS = $(wildcard $(BUILD_DIR)/test_* $(BUILD_DIR)/chorale-search) tests/fixtures $(wildcard tests/fixtures/*)

run-tests-if-changed: $(TESTS_PASSED)

$(TESTS_PASSED): $(TEST_INPUTS)
	$(run_test_suite)

define run_test_suite
@status=0; \
while IFS= read -r cmd; do \
	(cd $(BUILD_DIR) && eval "$$cmd") || status=1; \
done < <(ctest --test-dir $(BUILD_DIR) --show-only=json-v1 | jq -r '.tests[] | (.command | join(" "))'); \
if [ $$status -eq 0 ]; then touch $(TESTS_PASSED); fi; \
exit $$status
endef
