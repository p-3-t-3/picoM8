# raspiM8 — picoM8 machines on a bare-metal Raspberry Pi 3B+ (Circle).
#
#   make            build kernel8-32.img (Circle libraries on first run)
#   make sdcard     collect a bootable SD card image tree in sdcard-out/
#   make sdcard-selector  collect both kernels for the GPIO24 video switch
#   make firmware   download the Raspberry Pi boot firmware (once)
#   make clean      remove raspiM8 objects (Circle libraries stay)
#   make distclean  also clean the Circle libraries and downloads
#
# The machines, CPUs, peripherals and menus are compiled straight from the
# picoM8 tree this port lives in; nothing is copied. From PlatformIO the
# same targets are `pio run -t raspi` / `raspi_sdcard` / `raspi_clean`.

PICOM8     ?= ../..
CIRCLEHOME := circle
VIDEO      ?= hdmi
ifeq ($(VIDEO),hdmi)
BUILD      := build
TARGET     := kernel8-32
VIDEO_DEFINE := -DPICOM8_VGA_RGB_BITS=8
SD_CONFIG  := sdcard/config.txt
SD_OUTPUT  ?= sdcard-out
else ifeq ($(VIDEO),vga222)
BUILD      := build/vga222
TARGET     := kernel8-32-vga222
VIDEO_DEFINE := -DPICOM8_VGA_RGB_BITS=6 -DRASPIM8_VGA_RGB222=1
SD_CONFIG  := sdcard/config-vga222.txt
SD_OUTPUT  ?= sdcard-vga222-out
else
$(error VIDEO must be hdmi or vga222)
endif
SD_CMDLINE ?= sdcard/cmdline.txt
SELECTOR_OUTPUT ?= sdcard-selector-out

P := $(PICOM8)/src

# --- picoM8 sources shared as they are ---------------------------------
PICOM8_C := \
	core/machine_ram.c core/machines.c core/video.c core/esnap.c \
	cpu/z80/z80_core.c cpu/z80/z80_cycles.c cpu/z80/z80_tables.c \
	cpu/i8080/i8080_core.c \
	devices/ay8910.c devices/i8255.c devices/sn76489.c \
	devices/tms9918.c devices/tms9918_video.c devices/z80ctc.c \
	machines/ondra/ondra_bus.c machines/ondra/ondra_keyboard.c \
	machines/ondra/ondra_machine.c machines/ondra/ondra_menu.c machines/ondra/ondra_snapshot_codec.c \
	machines/ondra/ondra_video.c \
	machines/ondra/rom_tesla_v5_a.c machines/ondra/rom_tesla_v5_b.c \
	machines/pmd85/pmd85_bus.c machines/pmd85/pmd85_keyboard.c \
	machines/pmd85/pmd85_machine.c machines/pmd85/pmd85_menu.c \
	machines/pmd85/pmd85_video.c machines/pmd85/rom_monit1.c \
	machines/pmd85/mato_machine.c machines/pmd85/mato_keyboard.c \
	machines/pmd85/rom_mato.c \
	machines/sordm5/sordm5_bus.c machines/sordm5/sordm5_keyboard.c \
	machines/sordm5/sordm5_machine.c machines/sordm5/sordm5_menu.c \
	machines/sordm5/rom_sord_basic.c machines/sordm5/rom_sord_monitor.c \
	machines/msx1/msx1_bus.c machines/msx1/msx1_cartridge.c \
	machines/msx1/msx1_keyboard.c machines/msx1/msx1_machine.c \
	machines/msx1/msx1_menu.c machines/msx1/rom_cbios_msx1.c \
	machines/sapi1/sapi1_config.c machines/sapi1/sapi1_bus.c \
	machines/sapi1/sapi1_keyboard.c machines/sapi1/sapi1_video.c \
	machines/sapi1/sapi1_machine.c machines/sapi1/sapi1_menu.c \
	machines/sapi1/sapi1_tape.c machines/sapi1/sapi1_roms.c \
	machines/mz800/mz800_bus.c machines/mz800/mz800_keyboard.c \
	machines/mz800/mz800_machine.c machines/mz800/mz800_menu.c machines/mz800/mz800_video.c \
	machines/mz800/rom_mz800_cg.c machines/mz800/rom_mz800_ipl.c machines/mz800/rom_mz800_monitor.c \
	platform/fb_draw.c platform/tape_overlay.c platform/menu.c platform/machine_images.c platform/boot_media.c platform/sd_pick.c platform/usb_keyboard_input.c

PICOM8_CPP := \
	machines/ondra/bin_files.cpp machines/ondra/builtin_roms.cpp machines/ondra/ondra_snapshot.cpp \
	machines/ondra/tape_files.cpp \
	machines/pmd85/pmd85_module.cpp machines/pmd85/pmd85_storage.cpp \
	machines/pmd85/pmd85_tape.cpp \
	machines/sordm5/sordm5_storage.cpp \
	machines/msx1/msx1_storage.cpp \
	machines/sapi1/sapi1_storage.cpp \
	machines/mz800/mz800_tape.cpp \
	platform/sd_files.cpp platform/settings.cpp

# --- raspiM8's own platform layer ---------------------------------------
LOCAL_C   := libc_extra.c
LOCAL_CPP := main.cpp kernel.cpp compat_pico.cpp circle_audio.cpp circle_joystick.cpp \
	circle_flash.cpp circle_sd.cpp circle_usb.cpp circle_vga.cpp

OBJS := $(addprefix $(BUILD)/picom8/,$(PICOM8_C:.c=.o) $(PICOM8_CPP:.cpp=.o)) \
	$(addprefix $(BUILD)/local/,$(LOCAL_C:.c=.o) $(LOCAL_CPP:.cpp=.o))

LIBS := \
	$(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	$(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	$(CIRCLEHOME)/lib/usb/libusb.a \
	$(CIRCLEHOME)/lib/input/libinput.a \
	$(CIRCLEHOME)/lib/sound/libsound.a \
	$(CIRCLEHOME)/lib/fs/libfs.a \
	$(CIRCLEHOME)/lib/libcircle.a

CIRCLE_LIB_DIRS := lib lib/usb lib/input lib/sound lib/fs addon/SDCard addon/fatfs

# Our own dependency files (Circle's %.d rules assume objects next to the
# sources, which would litter the picoM8 tree).
CHECK_DEPS := 0

# compat/ first: it supplies pico.h, SD.h and friends in place of the
# Pico SDK and Arduino. Then picoM8's include roots, as in platformio.ini.
EXTRAINCLUDE := -I src -I src/compat -I $(P) -I $(P)/core -I $(P)/cpu/z80 \
	-I $(P)/devices -I $(P)/platform

# Pi platform configuration:
#   8-bit indexed framebuffer with an HDMI display palette;
#   no Pico-specific hot-code-in-SRAM placement;
#   filename/path buffers and directory lists sized for Pi memory.
DEFINE += -DNDEBUG \
	-DPICOM8_ENABLE_AUDIO=1 -DPICOM8_ENABLE_TAPE=1 \
	-DPICOM8_ENABLE_SCANLINES=1 \
	$(VIDEO_DEFINE) \
	-DSD_FILE_NAME_MAX=256 -DSD_FILE_PATH_MAX=320 \
	-DSD_FILE_LIST_MAX=512 \
	-DPICOM8_RUN_HOT_FROM_RAM=0 -DPICOM8_Z80_RUN_FROM_RAM=0 \
	-DRASPIM8=1

OPTIMIZE := -O3

all: $(TARGET).img

vga222:
	$(MAKE) VIDEO=vga222 all

sdcard-vga222:
	$(MAKE) VIDEO=vga222 sdcard

sdcard-vga222-test:
	$(MAKE) VIDEO=vga222 SD_OUTPUT=sdcard-vga222-test-out \
		SD_CMDLINE=sdcard/cmdline-vga222-test.txt sdcard

# Build sequentially: the two profiles share Circle libraries and firmware.
# Reuse the standalone display profiles so their tested settings stay in sync.
sdcard-selector:
	$(MAKE) VIDEO=hdmi SD_OUTPUT="$(SELECTOR_OUTPUT)" sdcard
	$(MAKE) VIDEO=vga222 SD_OUTPUT="$(SELECTOR_OUTPUT)" sdcard
	@cp sdcard/config.txt "$(SELECTOR_OUTPUT)/config-hdmi.txt"
	@cp sdcard/config-vga222.txt "$(SELECTOR_OUTPUT)/config-vga222.txt"
	@cp sdcard/config-selector.txt "$(SELECTOR_OUTPUT)/config.txt"
	@echo "  SD    $(SELECTOR_OUTPUT)/ -> GPIO24 low: HDMI, high: RGB222 VGA"

# Circle's Rules.mk (-)includes circle/Config.mk; keep it in sync with ours.
$(CIRCLEHOME)/Config.mk: Config.mk
	cp $< $@

include $(CIRCLEHOME)/Rules.mk

# picoM8's C is written for gnu11 (designated initialisers, for-loop
# declarations); Circle's default is gnu99.
C_STANDARD := -std=gnu11
PICOM8_WARN := -Wno-unused-parameter -Wno-attributes

$(BUILD)/picom8/%.o: $(P)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC    $*.c"
	@$(CC) $(CFLAGS) $(C_STANDARD) $(PICOM8_WARN) -MMD -MP -c -o $@ $<

$(BUILD)/picom8/%.o: $(P)/%.cpp
	@mkdir -p $(dir $@)
	@echo "  CPP   $*.cpp"
	@$(CPP) $(CPPFLAGS) $(PICOM8_WARN) -MMD -MP -c -o $@ $<

$(BUILD)/local/%.o: src/%.c
	@mkdir -p $(dir $@)
	@echo "  CC    src/$*.c"
	@$(CC) $(CFLAGS) $(C_STANDARD) -MMD -MP -c -o $@ $<

$(BUILD)/local/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	@echo "  CPP   src/$*.cpp"
	@$(CPP) $(CPPFLAGS) -MMD -MP -c -o $@ $<

# Circle libraries: built once with the same Config.mk, again only when
# Config.mk changes (then run 'make distclean' first).
CIRCLE_STAMP := build/circle-libs.stamp

$(LIBS): $(CIRCLE_STAMP)

$(CIRCLE_STAMP): $(CIRCLEHOME)/Config.mk
	@for d in $(CIRCLE_LIB_DIRS); do \
		$(MAKE) -C $(CIRCLEHOME)/$$d || exit 1; \
	done
	@mkdir -p $(dir $@)
	@touch $@

-include $(OBJS:.o=.d)

# --- SD card -------------------------------------------------------------
# Pi 3 boot firmware, same revision Circle's boot/Makefile pins (that one
# needs wget; macOS has curl).
FIRMWARE_REV := $(shell sed -n 's/^FIRMWARE ?= *//p' $(CIRCLEHOME)/boot/Makefile)
FIRMWARE_URL := https://github.com/raspberrypi/firmware/raw/$(FIRMWARE_REV)/boot
FIRMWARE     := bootcode.bin start.elf fixup.dat LICENCE.broadcom

firmware: $(addprefix firmware/,$(FIRMWARE))

firmware/%:
	@mkdir -p firmware
	@echo "  GET   $*"
	@curl -fsSL -o $@ $(FIRMWARE_URL)/$*

sdcard: $(TARGET).img firmware
	@mkdir -p $(SD_OUTPUT)
	@cp $(addprefix firmware/,$(FIRMWARE)) $(SD_OUTPUT)/
	@cp $(SD_CONFIG) $(SD_OUTPUT)/config.txt
	@cp $(SD_CMDLINE) $(SD_OUTPUT)/cmdline.txt
	@cp $(TARGET).img $(SD_OUTPUT)/
	@echo "  SD    $(SD_OUTPUT)/ -> copy its contents to a FAT32 card"

# Circle's clean (Rules.mk) only knows files in this directory.
EXTRACLEAN := $(OBJS) $(OBJS:.o=.d) $(CIRCLE_STAMP)

distclean: clean
	@for d in $(CIRCLE_LIB_DIRS); do $(MAKE) -C $(CIRCLEHOME)/$$d clean; done
	rm -rf $(BUILD) sdcard-out firmware $(CIRCLEHOME)/Config.mk

.PHONY: all firmware sdcard distclean vga222 sdcard-vga222 sdcard-vga222-test sdcard-selector
