# make test: configure, build and run every host test (with sanitizers).
CMAKE ?= cmake
BUILD ?= build

.PHONY: test build clean

build:
	$(CMAKE) -S . -B $(BUILD) -G Ninja -DCMAKE_BUILD_TYPE=Debug
	$(CMAKE) --build $(BUILD)

test: build
	cd $(BUILD) && ctest --output-on-failure

clean:
	rm -rf $(BUILD)
