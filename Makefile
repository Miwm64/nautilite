.PHONY: all build clean run format format-check lint check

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

all: build

build:
	cmake -S . -B $(BUILD_DIR) -G "Unix Makefiles" \
		-DCMAKE_C_COMPILER=$(CC) \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DCMAKE_COMPILE_WARNING_AS_ERROR=$(WARNINGS_AS_ERRORS)
	cmake --build $(BUILD_DIR) --parallel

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