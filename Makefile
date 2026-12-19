# Linux / macOS / MSYS2 icin
CXX ?= g++
FLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc -pthread
CORE = $(wildcard src/*/*.cpp)
all: build/parkflow build/tests
build/parkflow: src/main.cpp $(CORE) $(wildcard src/*/*.h)
	mkdir -p build && $(CXX) $(FLAGS) src/main.cpp $(CORE) -o $@
build/tests: tests/tests.cpp tests/test_cpu.cpp tests/test_final.cpp $(CORE) $(wildcard src/*/*.h)
	mkdir -p build && $(CXX) $(FLAGS) tests/tests.cpp tests/test_cpu.cpp tests/test_final.cpp $(CORE) -o $@
test: build/tests
	./build/tests
run: build/parkflow
	./build/parkflow serve
.PHONY: all test run 
