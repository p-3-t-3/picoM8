# =====================================================================
# Makefile — picoM8 jako libretro jádra (jeden stroj = jedno jádro).
# ---------------------------------------------------------------------
#   make MACHINE=ondra          Ondra SPO 186 (výchozí)
#   make MACHINE=sordm5         SORD M5
#   make ... CROSS=aarch64-linux-gnu-
#                               Odroid GO Super (RK3326, ROCKNIX)
#   make MACHINE=... clean
#
# Výsledek: picom8_<stroj>_libretro.so. Kvůli RetroArchu na ROCKNIXu,
# který drží dříve načtenou verzi stejného jména, se do zařízení nahrává
# s verzí ve jméně (viz README).
#
# Zdrojáky strojů se berou ze sdíleného src/ v kořeni repozitáře, stejně
# jako u ports/raspi.
# =====================================================================
SRC     ?= ../../src
CROSS   ?=
CC      := $(CROSS)gcc
MACHINE ?= ondra

# CFLAGS/LDFLAGS z příkazové řádky jen doplňují povinné přepínače
# (např. make CFLAGS="-O0 -g"), -fPIC a -shared se ztratit nemůžou.
CFLAGS  ?= -O2
LDFLAGS ?=
ALL_CFLAGS  := $(CFLAGS) -std=gnu11 -fPIC -fvisibility=hidden \
               -Wall -Wextra -Wno-unused-parameter
ALL_LDFLAGS := $(LDFLAGS) -shared -Wl,--version-script=link.T

# macOS (ladění na Macu): ld od Applu nezná --version-script, exportuje se
# stejná množina retro_* přes -exported_symbol.
ifeq ($(CROSS),)
ifeq ($(shell uname -s),Darwin)
ALL_LDFLAGS := $(LDFLAGS) -dynamiclib -Wl,-exported_symbol,_retro_*
endif
endif

ifneq ($(findstring aarch64,$(CROSS)),)
ALL_CFLAGS  += -mcpu=cortex-a35
endif

DEFS := -DPICOM8_ENABLE_AUDIO=1 \
        -DPICOM8_ENABLE_TAPE=0 \
        -DPICOM8_Z80_RUN_FROM_RAM=0 \
        -DPICOM8_RUN_HOT_FROM_RAM=0

# compat/ první: náhrada pico.h z Pico SDK.
INCS := -Icompat -I. \
        -I$(SRC)/core -I$(SRC)/platform -I$(SRC)/devices \
        -I$(SRC)/cpu -I$(SRC)/cpu/z80

COMMON_SRCS := \
    $(SRC)/core/video.c \
    $(SRC)/core/machine_ram.c \
    $(SRC)/platform/fb_draw.c \
    $(SRC)/platform/machine_images.c \
    $(SRC)/cpu/z80/z80_core.c \
    $(SRC)/cpu/z80/z80_tables.c \
    $(SRC)/cpu/z80/z80_cycles.c

RETRO_SRCS := \
    libretro_core.c \
    retro_buttons.c \
    retro_es.c \
    retro_audio.c \
    retro_keyboard.c \
    retro_menu.c

# --- stroje ----------------------------------------------------------
ifeq ($(MACHINE),ondra)
VERSION      := 0.15
INCS         += -I$(SRC)/machines/ondra
MACHINE_SRCS := \
    $(SRC)/machines/ondra/ondra_bus.c \
    $(SRC)/machines/ondra/ondra_machine.c \
    $(SRC)/machines/ondra/ondra_video.c \
    $(SRC)/machines/ondra/ondra_keyboard.c
RETRO_SRCS   += retro_ondra.c roms/rom_vili_v27_a.c roms/rom_vili_v27_b.c
else ifeq ($(MACHINE),sordm5)
VERSION      := 0.5
INCS         += -I$(SRC)/machines/sordm5
MACHINE_SRCS := \
    $(SRC)/machines/sordm5/sordm5_bus.c \
    $(SRC)/machines/sordm5/sordm5_machine.c \
    $(SRC)/machines/sordm5/sordm5_keyboard.c \
    $(SRC)/machines/sordm5/rom_sord_monitor.c \
    $(SRC)/machines/sordm5/rom_sord_basic.c \
    $(SRC)/devices/tms9918.c \
    $(SRC)/devices/tms9918_video.c \
    $(SRC)/devices/z80ctc.c
RETRO_SRCS   += retro_sordm5.c
# PSG writes are placed at their T-state in the frame (retro_audio.h).
DEFS         += -DSORDM5_TIMED_AUDIO=1
else
$(error Neznámý MACHINE=$(MACHINE), známé: ondra sordm5)
endif

DEFS   += -DPICOM8_VERSION=\"$(VERSION)\"
TARGET := picom8_$(MACHINE)_libretro.so

# VDP s HDMI paletou: každá barva TMS9918A dostane vlastní index
# (0xE0–0xEF) a jádro ji vykreslí v plných barvách místo RGB222.
OBJDIR := obj/$(MACHINE)
$(OBJDIR)/src/devices/tms9918.o: DEFS += -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8

OBJS := $(patsubst $(SRC)/%.c,$(OBJDIR)/src/%.o,$(COMMON_SRCS) $(MACHINE_SRCS)) \
        $(patsubst %.c,$(OBJDIR)/%.o,$(RETRO_SRCS))

all: $(TARGET)

# Balíček pro zařízení: .so a .info s verzí ve jméně souboru i v názvu
# jádra, aby šlo v RetroArchu poznat, která verze se spouští.
DIST := picom8_$(MACHINE)_v$(subst .,,$(VERSION))_libretro
dist: $(TARGET)
	@mkdir -p dist
	$(CROSS)strip -o dist/$(DIST).so $(TARGET)
	sed -e '/^display_name/s/picoM8/picoM8 $(VERSION)/' \
	    -e '/^corename/s/"$$/ $(VERSION)"/' \
	    picom8_$(MACHINE)_libretro.info > dist/$(DIST).info

# Testy bez RetroArchu (jen pro počítač).
TEST_INCS := -Icompat -I. -I$(SRC)/core -I$(SRC)/platform -I$(SRC)/devices \
             -I$(SRC)/cpu -I$(SRC)/cpu/z80 -I$(SRC)/machines/sordm5
test:
	@mkdir -p obj/test
	$(CC) -O1 $(TEST_INCS) -DPICOM8_RUN_HOT_FROM_RAM=0 -DPICOM8_Z80_RUN_FROM_RAM=0 test/z80_reset.c \
		$(wildcard $(SRC)/cpu/z80/z80_*.c) -o obj/test/z80_reset
	$(CC) -O1 $(TEST_INCS) test/sord_joy.c \
		$(SRC)/machines/sordm5/sordm5_keyboard.c retro_keyboard.c -o obj/test/sord_joy
	obj/test/z80_reset
	obj/test/sord_joy

$(TARGET): $(OBJS) link.T
	$(CC) $(ALL_LDFLAGS) -o $@ $(OBJS) -lm

$(OBJDIR)/src/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(ALL_CFLAGS) $(DEFS) $(INCS) -c $< -o $@

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(ALL_CFLAGS) $(DEFS) $(INCS) -c $< -o $@

clean:
	rm -rf $(OBJDIR) $(TARGET)

.PHONY: all dist test clean
