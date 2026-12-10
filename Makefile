# Chronos OS Simulator — `make`, `make test`, `make run`, `make clean`
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
BUILD    := build

LIB_SRC  := $(wildcard core/*.cpp scheduler/*.cpp memory/*.cpp io/*.cpp metrics/*.cpp render/*.cpp utils/*.cpp)
LIB_OBJ  := $(LIB_SRC:%.cpp=$(BUILD)/%.o)

.PHONY: all test run demo clean

all: chronos

chronos: $(LIB_OBJ) $(BUILD)/src/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

chronos_tests: $(LIB_OBJ) $(BUILD)/tests/engine_tests.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

test: chronos_tests
	./chronos_tests

run: chronos
	./chronos

demo: chronos
	./chronos --run 0 --compare

clean:
	rm -rf $(BUILD) chronos chronos_tests

-include $(LIB_OBJ:.o=.d) $(BUILD)/src/main.d $(BUILD)/tests/engine_tests.d
