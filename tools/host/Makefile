# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Copyright (c) 2026 Steve Crozier
# Builds the emulation core for the host PC so it can be tested without an ESP32.
CXX ?= g++
CXXFLAGS ?= -O2 -g -Wall -Wextra -std=c++17
CORE := ../../src/core
SRCS := host_main.cpp $(CORE)/escp_printer.cpp $(CORE)/font.cpp $(CORE)/raster.cpp \
        $(CORE)/image_writer.cpp $(CORE)/text_writer.cpp $(CORE)/testpage.cpp

lx80host: $(SRCS) $(wildcard $(CORE)/*.h)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

clean:
	rm -f lx80host

.PHONY: clean
