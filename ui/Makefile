CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
ui: main.cpp player.hpp language.hpp pattern.hpp
	$(CXX) $(CXXFLAGS) -pthread -o $@ $<

test-language: test.cpp player.hpp language.hpp pattern.hpp
	$(CXX) $(CXXFLAGS) -pthread -o $@ $<

.PHONY: test
test: test-language
	./test-language
