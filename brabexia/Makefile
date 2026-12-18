CXX ?= g++
PKG_CONFIG ?= pkg-config
LUA_PKG ?= lua5.1
CPPFLAGS += $(shell $(PKG_CONFIG) --cflags libxml-2.0 $(LUA_PKG))
CXXFLAGS ?= -O2
CXXFLAGS += -std=gnu++11 -pthread
LDLIBS += $(shell $(PKG_CONFIG) --libs libxml-2.0 $(LUA_PKG)) -pthread

SOURCES := $(wildcard source/*.cpp)
TARGET := otserv

ifeq ($(WINDOWS),1)
CPPFLAGS += -DWIN32
LDLIBS += -lws2_32
TARGET := otserv-source.exe
endif

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES) $(wildcard source/*.h)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f otserv otserv-source.exe
