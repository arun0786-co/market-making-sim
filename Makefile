CXX ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror -Isrc -Ithird_party
HEADERS := $(wildcard src/*.hpp) $(wildcard third_party/lob/*.hpp) tests/check.hpp

all: build/mmsim build/test_mm

build/mmsim: src/main.cpp $(HEADERS) | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/test_mm: tests/test_mm.cpp $(HEADERS) | build
	$(CXX) $(CXXFLAGS) $< -o $@

build:
	mkdir -p build

test: build/test_mm
	./build/test_mm

results: build/mmsim
	./build/mmsim model > results/model.md
	./build/mmsim calibrate > results/calibration.md
	./build/mmsim compare 300 > results/compare.md
	./build/mmsim path

clean:
	rm -rf build

.PHONY: all test results clean
