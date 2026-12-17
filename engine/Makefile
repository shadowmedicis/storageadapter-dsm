# Engine build. Native by default; cross-compiles when CC/CXX/CFLAGS/LDFLAGS come from spksrc.
CC       ?= gcc
CXX      ?= g++
BUILD    ?= build
VERSION  ?= 0.1.0
# BETA=1: diagnostic file and detailed debug log (beta packages, development); BETA=0: stable
BETA     ?= 1
CFLAGS   ?= -O2
CXXFLAGS ?= -O2
XZ       := third_party/xz-embedded
XZFLAGS  := -std=gnu99 -I$(XZ) -DXZ_USE_CRC64 -DXZ_DEC_ANY_CHECK -DXZ_DEC_X86
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-psabi -Isrc -I$(XZ) -DXZ_USE_CRC64 -DSTA_PACKAGE_VERSION=\"$(VERSION)\" -DSTA_BETA=$(BETA)
# DEV=1 adds the hooks of the development harness (simulated sysfs, no DSM login); never in a package
ifeq ($(DEV),1)
CXXFLAGS += -DSTA_DEV
endif
LDFLAGS  += -static-libstdc++ -static-libgcc

SRC  = main util sha256 zip tools install sysfs storcli vendors health helper settings firmware monitor cgi dump rootcmd
CSRC = xz_crc32 xz_crc64 xz_dec_stream xz_dec_lzma2 xz_dec_bcj
OBJ  = $(SRC:%=$(BUILD)/src/%.o) $(CSRC:%=$(BUILD)/xz/%.o)

all: $(BUILD)/sta

$(BUILD)/sta: $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ) $(LDFLAGS)

$(BUILD)/src/%.o: src/%.cpp $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/xz/%.o: $(XZ)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(XZFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
