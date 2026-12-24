CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
ui: main.cpp scanner.hpp schematic.hpp player.hpp language.hpp patch.hpp sample.hpp pattern.hpp
	$(CXX) $(CXXFLAGS) -pthread -o $@ $<

test-language: test.cpp player.hpp language.hpp patch.hpp sample.hpp pattern.hpp
	$(CXX) $(CXXFLAGS) -pthread -o $@ $<

.PHONY: test
test: test-language
	./test-language
