.PHONY: all build clean run format format-check lint check test test-smoke test-sanitize test-build

BUILD_TYPE ?= Debug
BUILD_DIR ?= build/$(CC)-$(BUILD_TYPE)

CLANG ?= clang
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy

WARNINGS_AS_ERRORS ?= OFF

SOURCES := $(wildcard *.c *.h \
                      src/*.c src/*.h \
                      src/*/*.c src/*/*.h \
                      include/nautilite/*.h)

TEST_DIR ?= $(BUILD_DIR)-test
SANITIZE_DIR ?= $(BUILD_DIR)-sanitize

all: build

define cmake_build
	cmake -S . -B $(1) -G "Unix Makefiles" \
		-DCMAKE_C_COMPILER=$(CC) \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DCMAKE_COMPILE_WARNING_AS_ERROR=$(WARNINGS_AS_ERRORS) $(2)
	cmake --build $(1) --parallel
endef

build:
	$(call cmake_build,$(BUILD_DIR))

test-build:
	$(call cmake_build,$(TEST_DIR),-DBUILD_TESTING=ON -DENABLE_SANITIZERS=OFF)

test: test-build
	ctest --test-dir $(TEST_DIR) --output-on-failure --no-tests=error $(CTEST_ARGS)

test-smoke: test-build
	ctest --test-dir $(TEST_DIR) --output-on-failure --no-tests=error -L smoke $(CTEST_ARGS)

test-sanitize:
	$(call cmake_build,$(SANITIZE_DIR),-DBUILD_TESTING=ON -DENABLE_SANITIZERS=ON)
	ctest --test-dir $(SANITIZE_DIR) --output-on-failure --no-tests=error $(CTEST_ARGS)

clean:
	cmake -E rm -rf build

format:
	$(CLANG_FORMAT) -i $(SOURCES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)

lint:
	cmake -S . -B build/lint -G "Unix Makefiles" \
		-DCMAKE_C_COMPILER=$(CLANG) \
		-DCMAKE_C_CLANG_TIDY=$(CLANG_TIDY)
	cmake --build build/lint --clean-first --parallel

check: format-check lint build

run: build
	@$(BUILD_DIR)/nautilite $(ARGS)

.PHONY: test-integration test-privileged

PYTHON ?= python3
test-integration: MARKERS = not privileged
test-privileged: MARKERS = privileged
test-integration test-privileged: build
	NAUTILITE_BIN="$(abspath $(BUILD_DIR)/nautilite)" $(PYTHON) -m pytest -m "$(MARKERS)" $(PYTEST_ARGS)
