VITASDK ?= C:/vitasdk
PREFIX  := $(VITASDK)/bin/arm-vita-eabi-
CC      := $(PREFIX)gcc
AR      := $(PREFIX)ar
STRIP   := $(PREFIX)strip

ELF_CREATE := $(VITASDK)/bin/vita-elf-create
MAKE_FSELF := $(VITASDK)/bin/vita-make-fself

ifneq ($(wildcard third_party/sysroot-hardfp/arm-vita-eabi),)
  SYSROOT := third_party/sysroot-hardfp/arm-vita-eabi
  GCCLIB  := $(firstword $(wildcard third_party/sysroot-hardfp/lib/gcc/arm-vita-eabi/*))
else
  SYSROOT := $(VITASDK)/arm-vita-eabi
  GCCLIB  := $(firstword $(wildcard $(VITASDK)/lib/gcc/arm-vita-eabi/*))
endif
BUILD_DIR := build
TARGET    := $(BUILD_DIR)/modernflow

SRCS := $(wildcard src/*.c src/platform/*.c src/core/*.c src/scanner/*.c src/ui/*.c)
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRCS)) $(BUILD_DIR)/obj/stb_vorbis.o

CFLAGS := -O2 -Wall -Wno-unused-function -Wno-format-truncation -std=gnu11 \
          -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard \
          --sysroot=$(SYSROOT) \
          -Isrc -Ithird_party -Ithird_party/bearssl/inc -I$(SYSROOT)/include -I$(SYSROOT)/include/freetype2 \
          -D__vita__

LDFLAGS := --sysroot=$(SYSROOT) -B$(SYSROOT)/lib -B$(GCCLIB) -L$(SYSROOT)/lib -L$(GCCLIB) \
           -Wl,-z,nocopyreloc -Wl,-q -Wl,--wrap=setjmp -Wl,--wrap=longjmp \
           -Wl,--wrap=sceGxmReserveFragmentDefaultUniformBuffer \
           -Wl,--wrap=sceGxmReserveVertexDefaultUniformBuffer \
           -Wl,--wrap=sceGxmSetUniformDataF \
           -Wl,--wrap=sceGxmDraw

LIBS := \
	$(BUILD_DIR)/libbearssl.a third_party/valcover/libValCover_stub_weak.a \
	-lvita2d \
	-lfreetype -lbz2 -lpng16 -ljpeg -lturbojpeg \
	-lmpg123 -lz -lm -lpthread \
	-lSceSqlite_stub \
	-lSceHttp_stub -lSceSsl_stub -lSceNet_stub -lSceNetCtl_stub \
	-lSceIme_stub -lSceCommonDialog_stub \
	-lSceAppMgr_stub -lSceAppUtil_stub -lScePromoterUtil_stub \
	-lScePower_stub -lSceRtc_stub -lSceAudio_stub -lSceCamera_stub \
	-lSceCtrl_stub -lSceTouch_stub -lSceDisplay_stub \
	-lSceGxm_stub -lSceSysmodule_stub -lScePgf_stub \
	-lSceShellSvc_stub -lSceVshBridge_stub

.PHONY: all clean vpk

all: $(BUILD_DIR)/eboot.bin

vpk: $(BUILD_DIR)/eboot.bin
	python tools/pack_vpk.py

$(BUILD_DIR)/eboot.bin: $(TARGET).velf
	$(MAKE_FSELF) -a 0x2800000000000001 $< $@

$(TARGET).velf: $(TARGET).elf
	$(ELF_CREATE) $< $@ || { for pad in 1024 2048 3072 4096 6144 8192; do echo "const char mf_layout_pad[$$pad] __attribute__((used, section(\".rodata\"))) = {1};" > $(BUILD_DIR)/obj/pad.c && $(CC) $(CFLAGS) -c $(BUILD_DIR)/obj/pad.c -o $(BUILD_DIR)/obj/pad.o && $(CC) $(CFLAGS) $(OBJS) $(BUILD_DIR)/obj/pad.o $(LDFLAGS) $(LIBS) -o $(TARGET).elf && $(ELF_CREATE) $(TARGET).elf $@ && exit 0; done; exit 1; }

$(TARGET).elf: $(OBJS)
	@python -c "import os; os.makedirs('$(BUILD_DIR)', exist_ok=True)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LIBS) -o $@

$(BUILD_DIR)/obj/stb_vorbis.o: third_party/stb_vorbis.c
	@python -c "import os; os.makedirs(os.path.dirname('$@'), exist_ok=True)"
	$(CC) $(CFLAGS) -Wno-unused-variable -Wno-maybe-uninitialized -Wno-parentheses -DSTB_VORBIS_NO_PUSHDATA_API -c $< -o $@

$(BUILD_DIR)/obj/%.o: src/%.c
	@python -c "import os; os.makedirs(os.path.dirname('$@'), exist_ok=True)"
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	@python -c "import shutil, os; shutil.rmtree('$(BUILD_DIR)', ignore_errors=True); os.makedirs('$(BUILD_DIR)', exist_ok=True)"
