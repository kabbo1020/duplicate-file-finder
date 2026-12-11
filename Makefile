CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

duplicate-file-finder: src/main.cpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp

test:
	bash tests/run_tests.sh

clean:
	rm -f duplicate-file-finder

.PHONY: test clean
