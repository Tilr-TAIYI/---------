CXX ?= g++
CPPFLAGS ?=
CXXFLAGS ?= -std=c++17 -O3 -DNDEBUG -fPIC -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic
SOFLAGS ?= -shared -Wl,--no-undefined -Wl,-z,defs -Wl,-z,now -Wl,-z,relro

.PHONY: all balanced fast selected test clean

all: player-balanced.so player-fast.so

balanced: player-balanced.so

fast: player-fast.so

selected: player.so

player-balanced.so: player.cpp game_api.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOFLAGS) -o $@ player.cpp

player-fast.so: player.cpp game_api.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSTRATEGY_FAST=1 $(SOFLAGS) -o $@ player.cpp

player.so: player-balanced.so
	cp player-balanced.so player.so

test-balanced: tests/test_player.cpp player.cpp game_api.h
	$(CXX) $(CPPFLAGS) $(filter-out -DNDEBUG,$(CXXFLAGS)) -DGOLDRUSH_TESTING=1 -I. -o $@ tests/test_player.cpp player.cpp

test-fast: tests/test_player.cpp player.cpp game_api.h
	$(CXX) $(CPPFLAGS) $(filter-out -DNDEBUG,$(CXXFLAGS)) -DGOLDRUSH_TESTING=1 -DSTRATEGY_FAST=1 -I. -o $@ tests/test_player.cpp player.cpp

test: test-balanced test-fast
	./test-balanced
	./test-fast

clean:
	rm -f player-balanced.so player-fast.so player.so test-balanced test-fast
