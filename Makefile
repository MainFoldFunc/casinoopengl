CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Isrc
LDLIBS ?= -lglfw -lGL -lasound -lz -lpthread -lm

TARGET := build/app
SRCS := $(wildcard src/*.cpp) $(wildcard src/game/*.cpp)
OBJS := $(patsubst src/%.cpp,build/obj/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

.PHONY: all assets run selftest shots live clean

all: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDLIBS)

build/obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

assets:
	python3 tools/gen_assets.py

run: all
	./$(TARGET)

selftest: all
	./$(TARGET) --selftest

shots: all
	./$(TARGET) --shots screenshots --seed 1

live: all
	python3 tools/playthrough.py --binary $(TARGET) --out build/live

clean:
	rm -rf build
