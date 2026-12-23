# Linux build (g++ or clang++). Usage: make [-j N], make clean
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -DNDEBUG -Wall
LDFLAGS  ?=
CPPFLAGS += -MMD -MP

BUILD_DIR := build/linux
TARGET    := $(BUILD_DIR)/Mestrado

# RGPCut.cpp is a local, git-ignored file that is not part of the build.
SOURCES := $(filter-out ambiente/RGPCut.cpp,$(wildcard ambiente/*.cpp)) VSFiles/Mestrado.cpp
OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/obj/%.o,$(SOURCES))

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) -pthread $(LDFLAGS) -o $@ $^

$(BUILD_DIR)/obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJECTS:.o=.d)

.PHONY: all clean
