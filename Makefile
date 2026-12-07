.PHONY: clean build run

clean:
	@rm -rf build/*
	@ echo "Clean successful"

build:
	cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug -j
	@ echo "Build successful"

run: build
	@ ./build/debug/nautilite ${ARGS}