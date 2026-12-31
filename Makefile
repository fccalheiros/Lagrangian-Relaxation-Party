# Linux build (g++ or clang++). Usage: make [-j N], make clean
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -DNDEBUG -Wall
LDFLAGS  ?=
CPPFLAGS += -MMD -MP

BUILD_DIR := build/linux

# make USE_GUROBI=1 builds with the Gurobi found in GUROBI_HOME.
# GUROBI_LIB follows the installed version.
USE_GUROBI ?= 0
GUROBI_LIB ?= gurobi130
ifeq ($(USE_GUROBI),1)
ifeq ($(wildcard $(GUROBI_HOME)/include/gurobi_c.h),)
$(error USE_GUROBI=1, but gurobi_c.h was not found in GUROBI_HOME="$(GUROBI_HOME)")
endif
BUILD_DIR := build/linux-gurobi
CPPFLAGS  += -DUSE_GUROBI -I$(GUROBI_HOME)/include
LDLIBS    += -L$(GUROBI_HOME)/lib -l$(GUROBI_LIB) -Wl,-rpath,$(GUROBI_HOME)/lib
endif

TARGET    := $(BUILD_DIR)/Mestrado

# RGPCut.cpp is a local, git-ignored file that is not part of the build.
SOURCES := $(filter-out ambiente/RGPCut.cpp,$(wildcard ambiente/*.cpp ambiente/MILP/*.cpp)) VSFiles/Mestrado.cpp
OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/obj/%.o,$(SOURCES))

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) -pthread $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJECTS:.o=.d)

.PHONY: all clean
