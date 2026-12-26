SRC := ../../src
# Sdilene Z80 jadro includuje "picom8_sections.h" primo, proto je src/core
# na include path.
CFLAGS := -O2 -Wall -Wextra -I. -I$(SRC)/core -I$(SRC)/platform -I$(SRC)/cpu/z80 \
          -DPICOM8_HOST_BUILD

OBJS := host_main.c \
        $(SRC)/core/video.c \
        $(SRC)/core/machine_ram.c \
        $(SRC)/cpu/z80/z80_core.c $(SRC)/cpu/z80/z80_cycles.c $(SRC)/cpu/z80/z80_tables.c \
        $(SRC)/machines/ondra/ondra_bus.c \
        $(SRC)/machines/ondra/ondra_video.c \
        $(SRC)/machines/ondra/ondra_machine.c \
        $(SRC)/platform/machine_images.c \
        $(SRC)/machines/ondra/rom_tesla_v5_a.c \
        $(SRC)/machines/ondra/rom_tesla_v5_b.c \
        $(SRC)/machines/ondra/ondra_keyboard.c \
        $(SRC)/platform/usb_keyboard_input.c

all: picoM8host menushot

emulation_profile_test: emulation_profile_test.c $(SRC)/platform/emulation_profile.c \
                         $(SRC)/platform/emulation_profile_menu.c $(SRC)/platform/emulation_profile.h
	$(CC) $(CFLAGS) -DPICOM8_PROFILE_8080=1 -o $@ emulation_profile_test.c \
		$(SRC)/platform/emulation_profile.c $(SRC)/platform/emulation_profile_menu.c
emulation_profile_navigation_test: emulation_profile_navigation_test.c $(SRC)/platform/menu.c \
                                    $(SRC)/platform/fb_draw.c $(SRC)/platform/emulation_profile.h
	$(CC) $(CFLAGS) -DPICOM8_PROFILE_8080=1 -o $@ emulation_profile_navigation_test.c \
		$(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c
emulation_profile_navigation_scanlines_test: emulation_profile_navigation_test.c $(SRC)/platform/menu.c \
                                              $(SRC)/platform/fb_draw.c $(SRC)/platform/emulation_profile.h
	$(CC) $(CFLAGS) -DPICOM8_PROFILE_8080=1 -DPICOM8_ENABLE_SCANLINES=1 \
		-o $@ emulation_profile_navigation_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c
test-emulation-profile: emulation_profile_test emulation_profile_navigation_test emulation_profile_navigation_scanlines_test
	./emulation_profile_test
	./emulation_profile_navigation_test
	./emulation_profile_navigation_scanlines_test
.PHONY: test-emulation-profile

i8080_core_test: i8080_core_test.c $(SRC)/cpu/i8080/i8080_core.c $(SRC)/cpu/i8080/i8080.h \
                  $(SRC)/core/hot_sections.h
	$(CC) $(CFLAGS) -o $@ i8080_core_test.c $(SRC)/cpu/i8080/i8080_core.c
test-i8080-core: i8080_core_test
	./i8080_core_test
.PHONY: test-i8080-core

beeper_timing_test: beeper_timing_test.c $(SRC)/devices/sn76489.c $(SRC)/devices/sn76489.h \
                    $(SRC)/devices/ay8910.c
	$(CC) -I../../ports/raspi/src/compat $(CFLAGS) -o $@ beeper_timing_test.c $(SRC)/devices/ay8910.c
test-beeper-timing: beeper_timing_test
	./beeper_timing_test
.PHONY: test-beeper-timing

audio_batch_test: audio_batch_test.c beeper_timing_test.c $(SRC)/devices/sn76489.c \
                   $(SRC)/devices/sn76489.h $(SRC)/devices/ay8910.c
	$(CC) -I../../ports/raspi/src/compat $(CFLAGS) -DPICOM8_AUDIO_BATCH=1 \
		-o $@ audio_batch_test.c $(SRC)/devices/ay8910.c -lm
test-audio-batch: audio_batch_test
	./audio_batch_test
.PHONY: test-audio-batch

sn76489_test: sn76489_test.c $(SRC)/devices/sn76489.c $(SRC)/devices/sn76489.h \
              $(SRC)/devices/ay8910.c
	$(CC) -I../../ports/raspi/src/compat $(CFLAGS) -o $@ sn76489_test.c $(SRC)/devices/ay8910.c
test-sn76489: sn76489_test
	./sn76489_test
.PHONY: test-sn76489

ay8910_test: ay8910_test.c $(SRC)/devices/ay8910.c $(SRC)/devices/ay8910.h
	$(CC) $(CFLAGS) -o $@ ay8910_test.c
test-ay8910: ay8910_test
	./ay8910_test
.PHONY: test-ay8910

tms9918_test: tms9918_test.c $(SRC)/devices/tms9918.c $(SRC)/devices/tms9918.h \
              $(SRC)/devices/tms9918_hdmi_palette.h
	$(CC) $(CFLAGS) -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8 -o $@ tms9918_test.c
test-tms9918: tms9918_test
	./tms9918_test
.PHONY: test-tms9918

TAPE_OVERLAY_SRCS := tape_overlay_test.c $(SRC)/platform/tape_overlay.c $(SRC)/platform/fb_draw.c \
    $(SRC)/core/video.c $(SRC)/core/machine_ram.c \
    $(SRC)/machines/ondra/ondra_video.c $(SRC)/machines/pmd85/pmd85_video.c \
    $(SRC)/machines/sapi1/sapi1_video.c $(SRC)/machines/sapi1/sapi1_roms.c
tape_overlay_test: $(TAPE_OVERLAY_SRCS) $(SRC)/platform/tape_overlay.h \
                   $(SRC)/platform/fb_draw.c $(SRC)/platform/fb_draw.h $(SRC)/core/machine.h \
                   $(SRC)/core/video.c $(SRC)/core/video.h \
                   $(SRC)/machines/ondra/ondra.h $(SRC)/machines/pmd85/pmd85.h \
                   $(SRC)/machines/sapi1/sapi1.h
	$(CC) $(CFLAGS) -o $@ $(TAPE_OVERLAY_SRCS)
test-tape-overlay: tape_overlay_test
	./tape_overlay_test
.PHONY: test-tape-overlay

SAPI1_REFERENCE ?= $(HOME)/Vyvoj/webulators/sapi1
SAPI1_SRCS := $(addprefix $(SRC)/machines/sapi1/,sapi1_config.c sapi1_bus.c \
    sapi1_keyboard.c sapi1_video.c sapi1_machine.c sapi1_tape.c sapi1_roms.c)
SAPI1_OBJS := $(patsubst $(SRC)/%.c,.sapi1-test/%.o,$(SAPI1_SRCS)) \
    .sapi1-test/cpu/i8080/i8080_core.o .sapi1-test/core/machine_ram.o .sapi1-test/core/video.o \
    .sapi1-test/platform/machine_images.o
.sapi1-test/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(SRC) -MMD -MP -c -o $@ $<
-include $(SAPI1_OBJS:.o=.d) .sapi1-test/machines/sapi1/sapi1_menu.d

sapi1_test: sapi1_test.c $(SAPI1_SRCS) $(SRC)/machines/sapi1/sapi1.h \
            $(SRC)/cpu/i8080/i8080_core.c $(SRC)/cpu/i8080/i8080.h
	@mkdir -p .sapi1-test
	$(CC) $(CFLAGS) -o $@ sapi1_test.c $(SAPI1_SRCS) $(SRC)/platform/machine_images.c \
		$(SRC)/cpu/i8080/i8080_core.c $(SRC)/core/machine_ram.c \
		$(SRC)/core/video.c $(SRC)/platform/usb_keyboard_input.c

test-sapi1: sapi1_test
	./sapi1_test "$(SAPI1_REFERENCE)"

sapi1_storage_test: sapi1_storage_test.cpp $(SAPI1_OBJS) \
                    .sapi1-test/machines/sapi1/sapi1_menu.o \
                    $(SRC)/machines/sapi1/sapi1_storage.cpp $(SRC)/platform/sd_files.cpp \
                    settings_stub.c ondra_test_support.h
	$(CXX) -I../../ports/raspi/src/compat $(CFLAGS) -I$(SRC) -Iraspi_stubs -std=c++11 \
		-o $@ sapi1_storage_test.cpp $(SRC)/machines/sapi1/sapi1_storage.cpp \
		$(SRC)/platform/sd_files.cpp $(SRC)/platform/sd_pick.c settings_stub.c $(SAPI1_OBJS) \
		.sapi1-test/machines/sapi1/sapi1_menu.o

test-sapi1-storage: sapi1_storage_test
	./sapi1_storage_test "$(SAPI1_REFERENCE)"

.PHONY: test-sapi1 test-sapi1-storage

SAPI1_VIDEO_SRCS := sapi1_video_test.c $(SRC)/machines/sapi1/sapi1_video.c \
                    $(SRC)/machines/sapi1/sapi1_roms.c $(SRC)/core/video.c
sapi1_video_rgb222_test: $(SAPI1_VIDEO_SRCS) $(SRC)/machines/sapi1/sapi1.h $(SRC)/platform/vga_color.h
	$(CC) $(CFLAGS) -DPICOM8_VGA_RGB_BITS=6 -o $@ $(SAPI1_VIDEO_SRCS)
sapi1_video_rgb332_test: $(SAPI1_VIDEO_SRCS) $(SRC)/machines/sapi1/sapi1.h $(SRC)/platform/vga_color.h
	$(CC) $(CFLAGS) -DPICOM8_VGA_RGB_BITS=8 -o $@ $(SAPI1_VIDEO_SRCS)
test-sapi1-video: sapi1_video_rgb222_test sapi1_video_rgb332_test
	./sapi1_video_rgb222_test
	./sapi1_video_rgb332_test
.PHONY: test-sapi1-video

ESNAP_FLAGS := -I../../ports/raspi/src/compat $(CFLAGS) -I$(SRC) \
             -DPICOM8_ENABLE_AUDIO=1 -DPICOM8_ENABLE_TAPE=1
ESNAP_C := core/machine_ram.c core/video.c core/esnap.c cpu/z80/z80_core.c cpu/z80/z80_cycles.c \
         cpu/z80/z80_tables.c machines/ondra/ondra_bus.c machines/ondra/ondra_machine.c \
         machines/ondra/ondra_video.c machines/ondra/ondra_keyboard.c \
         machines/ondra/ondra_snapshot_codec.c machines/ondra/rom_tesla_v5_a.c \
         machines/ondra/rom_tesla_v5_b.c devices/sn76489.c devices/ay8910.c \
         platform/machine_images.c
ESNAP_OBJS := $(addprefix .esnap-obj/,$(ESNAP_C:.c=.o))
.esnap-obj/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(ESNAP_FLAGS) -MMD -MP -c -o $@ $<
-include $(ESNAP_OBJS:.o=.d)
ondra_snapshot_test: ondra_snapshot_test.cpp ondra_test_support.h $(ESNAP_OBJS) \
                     $(SRC)/machines/ondra/ondra_snapshot.cpp $(SRC)/platform/sd_files.cpp \
                     ../../ports/raspi/src/circle_flash.cpp
	$(CXX) $(ESNAP_FLAGS) -Iraspi_stubs -std=c++11 -o $@ ondra_snapshot_test.cpp \
		$(SRC)/machines/ondra/ondra_snapshot.cpp $(SRC)/platform/sd_files.cpp \
		../../ports/raspi/src/circle_flash.cpp $(ESNAP_OBJS) -lm
ondra_bin_test: ondra_bin_test.cpp ondra_test_support.h $(ESNAP_OBJS) \
                $(SRC)/machines/ondra/bin_files.cpp $(SRC)/platform/sd_files.cpp
	$(CXX) $(ESNAP_FLAGS) -Iraspi_stubs -std=c++11 -o $@ ondra_bin_test.cpp \
		$(SRC)/machines/ondra/bin_files.cpp $(SRC)/platform/sd_files.cpp $(ESNAP_OBJS) -lm

test-ondra-bins: ondra_bin_test
	./ondra_bin_test "$(ESNAP_REFERENCE)"

pi_snapshot_pause_test: pi_snapshot_pause_test.cpp ../../ports/raspi/src/circle_vga.cpp \
                        ../../ports/raspi/src/circle_vga.h $(SRC)/platform/vga.h \
                        raspi_stubs/circle/bcmframebuffer.h
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8 -DPICOM8_ENABLE_SCANLINES=1 \
		-Iraspi_stubs -I$(SRC) -o $@ pi_snapshot_pause_test.cpp ../../ports/raspi/src/circle_vga.cpp
test-ondra-snapshots: ondra_snapshot_test pi_snapshot_pause_test
	./ondra_snapshot_test
	./pi_snapshot_pause_test
ESNAP_REFERENCE ?= ../../../ondraspo186
test-ondra-web-snapshots: test-ondra-snapshots
	node ondra_snapshot_web_test.js $(ESNAP_REFERENCE) \
		.ondra-esnap-test/ondra/esnaps/native.esnap .ondra-esnap-test/web-resaved.esnap
	./ondra_snapshot_test .ondra-esnap-test/web-resaved.esnap
	./ondra_snapshot_test .ondra-esnap-test/web-resaved.esnap.changed.esnap

vga_line_map_test: vga_line_map_test.c $(SRC)/platform/vga_line_map.h $(SRC)/platform/vga_timing.h
	$(CC) $(CFLAGS) -o $@ $<

vga_xga_timing_test: vga_xga_timing_test.c $(SRC)/platform/vga_timing.h $(SRC)/platform/vga.pio.h
	$(CC) $(CFLAGS) -o $@ $<

vga_rgb_setup_test: vga_rgb_setup_test.c $(SRC)/platform/vga_rgb_setup.h \
                    $(SRC)/platform/vga_timing.h vga_stubs/hardware/pio.h
	$(CC) $(CFLAGS) -Ivga_stubs -o $@ $<

menu_scanlines_test: menu_view_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c \
                     $(SRC)/platform/menu.h $(SRC)/platform/vga.h pico/stdlib.h
	$(CC) $(CFLAGS) -DPICOM8_ENABLE_SCANLINES=1 -o $@ \
		menu_view_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c

vga_wide_pack_test: vga_wide_pack_test.c $(SRC)/platform/vga_wide_pack.h
	$(CC) $(CFLAGS) -o $@ vga_wide_pack_test.c

test-scanlines: vga_line_map_test menu_scanlines_test vga_xga_timing_test vga_rgb_setup_test vga_wide_pack_test
	./vga_line_map_test
	./menu_scanlines_test
	./vga_xga_timing_test
	./vga_wide_pack_test
	./vga_rgb_setup_test

ONDRA_ROM_FLAGS := $(CFLAGS) -I$(SRC) -Iraspi_stubs -I../../ports/raspi/src/compat
ondra_rom_loader_test.o: $(SRC)/machines/ondra/builtin_roms.cpp ondra_rom_test_alloc.h
	$(CXX) $(ONDRA_ROM_FLAGS) -std=c++11 -include ondra_rom_test_alloc.h -c -o $@ $<

ondra_rom_a_test.o: $(SRC)/machines/ondra/rom_tesla_v5_a.c
	$(CC) $(CFLAGS) -c -o $@ $<

ondra_rom_b_test.o: $(SRC)/machines/ondra/rom_tesla_v5_b.c
	$(CC) $(CFLAGS) -c -o $@ $<

ondra_rom_test: ondra_rom_test.cpp ondra_rom_loader_test.o ondra_rom_a_test.o ondra_rom_b_test.o \
                $(SRC)/platform/sd_files.cpp ../../ports/raspi/src/circle_flash.cpp
	$(CXX) $(ONDRA_ROM_FLAGS) -std=c++11 -o $@ ondra_rom_test.cpp \
		ondra_rom_loader_test.o $(SRC)/platform/sd_files.cpp \
		../../ports/raspi/src/circle_flash.cpp \
		ondra_rom_a_test.o ondra_rom_b_test.o

test-ondra-roms: ondra_rom_test
	./ondra_rom_test

USB_AUTO_SRCS := usb_keyboard_auto_test.cpp $(SRC)/platform/usb_keyboard_host.cpp \
                 $(SRC)/platform/usb_keyboard_detect_screen.cpp
USB_AUTO_STUBS := $(shell find usb_stubs -type f)

usb_auto_hcd_test.o: $(SRC)/platform/tinyusb_host_auto_hcd.c $(USB_AUTO_STUBS)
	$(CC) $(CFLAGS) -Iusb_stubs -c -o $@ $<

usb_keyboard_auto_test: $(USB_AUTO_SRCS) usb_auto_hcd_test.o $(USB_AUTO_STUBS) \
                        $(SRC)/platform/usb_keyboard_host.h \
                        $(SRC)/platform/usb_keyboard_detect_screen.h
	$(CXX) $(CFLAGS) -std=c++11 -Iusb_stubs \
		-o $@ $(USB_AUTO_SRCS) usb_auto_hcd_test.o

test-usb-auto: usb_keyboard_auto_test
	./usb_keyboard_auto_test

matrix_keyboard_test.o: $(SRC)/platform/matrix_keyboard.c $(SRC)/platform/matrix_keyboard.h \
                        matrix_stubs/pico/stdlib.h matrix_stubs/hardware/gpio.h
	$(CC) -Imatrix_stubs $(CFLAGS) -DPICOM8_KEYBOARD_MATRIX=1 -c -o $@ $<

matrix_keyboard_test: matrix_keyboard_test.c matrix_keyboard_test.o \
                      $(SRC)/platform/usb_keyboard_host.cpp $(SRC)/platform/usb_keyboard_host.h \
                      $(SRC)/platform/usb_keyboard_input.c $(SRC)/platform/usb_keyboard_input.h
	$(CC) -Imatrix_stubs $(CFLAGS) -c -o matrix_keyboard_test_input.o $(SRC)/platform/usb_keyboard_input.c
	$(CC) -Imatrix_stubs $(CFLAGS) -c -o matrix_keyboard_test_main.o matrix_keyboard_test.c
	$(CXX) -Imatrix_stubs $(CFLAGS) -DPICOM8_KEYBOARD_MATRIX=1 -o $@ \
		$(SRC)/platform/usb_keyboard_host.cpp matrix_keyboard_test.o \
		matrix_keyboard_test_input.o matrix_keyboard_test_main.o

test-matrix-keyboard: matrix_keyboard_test
	./matrix_keyboard_test

.PHONY: test-matrix-keyboard

# Full HDMI colour mapping through the actual shared VDP renderer.
vdp_palette_test: vdp_palette_test.c $(SRC)/devices/tms9918.c \
                  $(SRC)/devices/tms9918_video.c $(SRC)/core/video.c \
                  $(SRC)/core/video.h $(SRC)/devices/tms9918.h \
                  $(SRC)/devices/tms9918_hdmi_palette.h
	$(CC) $(CFLAGS) -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8 -o $@ \
		vdp_palette_test.c $(SRC)/devices/tms9918.c \
		$(SRC)/devices/tms9918_video.c $(SRC)/core/video.c

test-vdp-palette: vdp_palette_test
	./vdp_palette_test

# Exercise the real Circle scaler with a host-only display driver.
hdmi_border_test: hdmi_border_test.cpp ../../ports/raspi/src/circle_vga.cpp \
                  ../../ports/raspi/src/circle_vga.h $(SRC)/core/video.h \
                  $(SRC)/devices/tms9918_hdmi_palette.h $(SRC)/platform/vga.h \
                  raspi_stubs/circle/bcmframebuffer.h raspi_stubs/circle/util.h
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8 -DPICOM8_ENABLE_SCANLINES=1 \
		-Iraspi_stubs -I$(SRC) -o $@ hdmi_border_test.cpp \
		../../ports/raspi/src/circle_vga.cpp

test-hdmi-border: hdmi_border_test
	./hdmi_border_test

rgb222_vdp_test.o: $(SRC)/devices/tms9918.c $(SRC)/devices/tms9918.h \
                   $(SRC)/platform/vga_color.h
	$(CC) $(CFLAGS) -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=6 -c -o $@ $(SRC)/devices/tms9918.c

rgb222_vga_test: rgb222_vga_test.cpp rgb222_vdp_test.o \
                 ../../ports/raspi/src/circle_vga.cpp ../../ports/raspi/src/circle_vga.h \
                 raspi_stubs/circle/bcmframebuffer.h raspi_stubs/circle/util.h \
                 $(SRC)/platform/vga.h $(SRC)/platform/vga_color.h
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=6 -DPICOM8_ENABLE_SCANLINES=1 \
		-Iraspi_stubs -I$(SRC) -o $@ rgb222_vga_test.cpp \
		../../ports/raspi/src/circle_vga.cpp rgb222_vdp_test.o

rgb222_scanlines_test: hdmi_border_test.cpp ../../ports/raspi/src/circle_vga.cpp \
                       ../../ports/raspi/src/circle_vga.h $(SRC)/platform/vga.h \
                       raspi_stubs/circle/bcmframebuffer.h raspi_stubs/circle/util.h
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=6 -DPICOM8_ENABLE_SCANLINES=1 \
		-Iraspi_stubs -I$(SRC) -o $@ hdmi_border_test.cpp ../../ports/raspi/src/circle_vga.cpp

test-rgb222-vga: rgb222_vga_test rgb222_scanlines_test
	./rgb222_vga_test
	./rgb222_scanlines_test

boot_media_test: boot_media_test.c $(SRC)/platform/boot_media.c settings_stub.c $(SRC)/platform/sd_pick.h \
                 $(SRC)/platform/boot_media.h $(SRC)/platform/menu.h $(SRC)/platform/sd_files.h
	$(CC) $(CFLAGS) -o $@ boot_media_test.c $(SRC)/platform/boot_media.c settings_stub.c

test-boot-media: boot_media_test
	./boot_media_test

KEYBOARD_TEST_SRCS := keyboard_hotkey_test.c $(SRC)/platform/usb_keyboard_input.c \
    $(SRC)/machines/ondra/ondra_keyboard.c $(SRC)/machines/msx1/msx1_keyboard.c \
    $(SRC)/machines/sordm5/sordm5_keyboard.c $(SRC)/machines/pmd85/pmd85_keyboard.c

keyboard_hotkey_test: $(KEYBOARD_TEST_SRCS) $(SRC)/platform/hid_keys.h \
                      $(SRC)/platform/usb_keyboard_input.h
	$(CC) $(CFLAGS) -o $@ $(KEYBOARD_TEST_SRCS)

test-keyboard-hotkeys: keyboard_hotkey_test
	./keyboard_hotkey_test

JOYSTICK_TEST_SRCS := joystick_input_test.c $(SRC)/platform/usb_keyboard_input.c \
    $(SRC)/machines/sordm5/sordm5_keyboard.c \
    $(SRC)/machines/msx1/msx1_keyboard.c $(SRC)/machines/msx1/msx1_bus.c \
    $(SRC)/machines/msx1/msx1_cartridge.c $(SRC)/machines/msx1/rom_cbios_msx1.c \
    $(SRC)/devices/ay8910.c $(SRC)/devices/tms9918.c $(SRC)/devices/tms9918_video.c \
    $(SRC)/cpu/z80/z80_core.c $(SRC)/cpu/z80/z80_cycles.c $(SRC)/cpu/z80/z80_tables.c \
    $(SRC)/core/machine_ram.c $(SRC)/core/video.c

joystick_input_test: $(JOYSTICK_TEST_SRCS) $(SRC)/platform/joystick.h $(SRC)/devices/ay8910.h
	$(CC) $(CFLAGS) -DRASPIM8=1 -o $@ $(JOYSTICK_TEST_SRCS)

joystick_gpio_test: joystick_gpio_test.cpp ../../ports/raspi/src/circle_joystick.cpp \
                    ../../ports/raspi/src/circle_joystick.h $(SRC)/platform/joystick.h \
                    raspi_stubs/circle/gpiopin.h $(SRC)/platform/fb_draw.h \
                    $(SRC)/platform/usb_keyboard_input.h $(SRC)/platform/usb_keyboard_host.h \
                    ../../ports/raspi/src/compat/pico/stdlib.h
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -Iraspi_stubs -o $@ \
		joystick_gpio_test.cpp ../../ports/raspi/src/circle_joystick.cpp

test-joystick: joystick_input_test joystick_gpio_test
	./joystick_input_test
	./joystick_gpio_test

# Reuse host_main.c for PMD integration tests and the host SD implementation;
# no second emulator or replacement CPU is involved.
PMD85_REFERENCE ?= ../../../pmd85
PMD85_TEST_C := host_main.c $(SRC)/core/machine_ram.c $(SRC)/core/video.c \
    $(SRC)/cpu/i8080/i8080_core.c $(SRC)/platform/usb_keyboard_input.c \
    $(SRC)/machines/pmd85/pmd85_machine.c $(SRC)/machines/pmd85/pmd85_menu.c \
    $(SRC)/machines/pmd85/pmd85_keyboard.c $(SRC)/machines/pmd85/pmd85_video.c \
    $(SRC)/machines/pmd85/rom_monit1.c $(SRC)/platform/sd_pick.c \
    $(SRC)/machines/pmd85/mato_machine.c $(SRC)/machines/pmd85/mato_keyboard.c \
    $(SRC)/machines/pmd85/rom_mato.c \
    $(SRC)/platform/machine_images.c settings_stub.c
PMD85_TEST_CPP := $(SRC)/machines/pmd85/pmd85_storage.cpp \
    $(SRC)/machines/pmd85/pmd85_module.cpp $(SRC)/machines/pmd85/pmd85_tape.cpp
PMD85_TEST_FLAGS := $(CFLAGS) -DPICOM8_PMD85_MODEL_TEST -DPICOM8_ENABLE_AUDIO=1
PMD85_TEST_SD_INCLUDE := -I../../ports/raspi/src/compat

# Sharp MZ-800: real ROMs, both SW1 positions, MZF through the PC5 waveform.
MZ800_FLAGS := -I../../ports/raspi/src/compat $(CFLAGS) -I$(SRC) -DMZ800_STATS -DPICOM8_ENABLE_AUDIO=1
MZ800_C := core/machine_ram.c core/video.c cpu/z80/z80_core.c cpu/z80/z80_cycles.c \
          cpu/z80/z80_tables.c machines/mz800/mz800_bus.c machines/mz800/mz800_keyboard.c \
          machines/mz800/mz800_video.c machines/mz800/rom_mz800_monitor.c \
          machines/mz800/rom_mz800_ipl.c machines/mz800/rom_mz800_cg.c \
          platform/tape_overlay.c platform/fb_draw.c
MZ800_OBJS := $(addprefix .mz800-obj/,$(MZ800_C:.c=.o))
.mz800-obj/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(MZ800_FLAGS) -MMD -MP -c -o $@ $<
-include $(MZ800_OBJS:.o=.d)
mz800_test: mz800_test.cpp $(MZ800_OBJS) $(SRC)/machines/mz800/mz800_tape.cpp $(SRC)/platform/sd_files.cpp
	$(CXX) $(MZ800_FLAGS) -std=c++11 -o $@ mz800_test.cpp $(SRC)/machines/mz800/mz800_tape.cpp \
		$(SRC)/platform/sd_files.cpp $(MZ800_OBJS)
MZ800_TAPE ?= $(HOME)/Vyvoj/webulators/mz800/tapes/cmt-demo.mzf
MZ800_BASIC ?= $(HOME)/Vyvoj/webulators/mz800/tapes/1z-016a.mzf
test-mz800: mz800_test
	./mz800_test $(wildcard $(MZ800_TAPE))
	$(if $(wildcard $(MZ800_BASIC)),./mz800_test $(MZ800_BASIC) "" basic)
.PHONY: test-mz800

pmd85_model_test: $(PMD85_TEST_C) $(PMD85_TEST_CPP) \
    $(wildcard $(SRC)/machines/pmd85/*.h) $(SRC)/machines/pmd85/pmd85_bus.c \
    $(SRC)/core/machine.h $(SRC)/platform/menu.h $(SRC)/platform/sd_files.h
	@mkdir -p .pmd85-test
	@for src in $(PMD85_TEST_C); do \
		$(CC) $(PMD85_TEST_FLAGS) -c $$src -o .pmd85-test/$$(basename $$src).o || exit 1; \
	done
	@for src in $(PMD85_TEST_CPP); do \
		$(CXX) $(PMD85_TEST_FLAGS) $(PMD85_TEST_SD_INCLUDE) -std=c++11 -c $$src \
			-o .pmd85-test/$$(basename $$src).o || exit 1; \
	done
	$(CXX) $(CFLAGS) $(PMD85_TEST_SD_INCLUDE) -std=c++11 \
		-DPICOM8_PMD85_HOST_SD -x c++ -c host_main.c -o .pmd85-test/sd.o
	$(CXX) $(CFLAGS) .pmd85-test/*.o -o $@

# Mato is checked frame by frame against its webulator (needs node).
MATO_WEBULATOR ?= $(HOME)/iCloud/Vyvoj/webulators/mato
test-pmd85: pmd85_model_test
	./pmd85_model_test "$(PMD85_REFERENCE)" "$(wildcard $(MATO_WEBULATOR))"

ondra_menu_test: ondra_menu_test.c $(SRC)/machines/ondra/ondra_menu.c settings_stub.c \
                 $(SRC)/core/machine.h $(SRC)/machines/ondra/ondra_snapshot.h
	$(CC) -I../../ports/raspi/src/compat $(CFLAGS) -I$(SRC) -Wno-unused-parameter \
		-o $@ ondra_menu_test.c $(SRC)/machines/ondra/ondra_menu.c $(SRC)/platform/sd_pick.c settings_stub.c

test-ondra-menu: ondra_menu_test
	./ondra_menu_test

menu_action_test: menu_action_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c \
                  $(SRC)/platform/menu.h $(SRC)/core/machine.h pico/stdlib.h
	$(CC) $(CFLAGS) -o $@ menu_action_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c

test-menu-actions: menu_action_test
	./menu_action_test

menu_view_test: menu_view_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c \
                $(SRC)/platform/menu.h $(SRC)/core/machine.h pico/stdlib.h
	$(CC) $(CFLAGS) -o $@ menu_view_test.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c

test-menu-view: menu_view_test
	./menu_view_test

picoM8host: $(OBJS) pico.h
	$(CC) $(CFLAGS) -o $@ $(OBJS)

# Snímky sdíleného menu; skutečný menu.c nad náhradou VGA a USB.
MENU_OBJS := menushot.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c \
             $(SRC)/platform/machine_images.c

menushot: $(MENU_OBJS) pico/stdlib.h
	$(CC) $(CFLAGS) -o $@ $(MENU_OBJS)

# Obrázky do dokumentace (SVGA zvětšuje framebuffer 2x).
docs-img: menushot
	./menushot logo logo.ppm
	./menushot machines machines.ppm 6
	python3 pgm2png.py --scale 2 logo.ppm machines.ppm
	mkdir -p ../../docs/img
	mv logo.png ../../docs/img/picom8_logo.png
	mv machines.png ../../docs/img/picom8_vyber_pocitace.png

# ZEXALL (GPL, not in picoM8) from a MAME checkout: make test-z80-zex
ZEX_DIR ?= $(HOME)/Vyvoj/mame/src/zexall
Z80_CORE_C := $(SRC)/cpu/z80/z80_core.c $(SRC)/cpu/z80/z80_cycles.c $(SRC)/cpu/z80/z80_tables.c
z80_zex_test: z80_zex_test.c $(Z80_CORE_C) $(wildcard $(SRC)/cpu/z80/*.h)
	$(CC) -I../../ports/raspi/src/compat $(CFLAGS) -I$(SRC) -DZEX_HEADER='"$(ZEX_DIR)/zexall.h"' \
		-o $@ z80_zex_test.c $(Z80_CORE_C)
test-z80-zex: z80_zex_test
	./z80_zex_test
.PHONY: test-z80-zex

clean:
	rm -f audio_batch_test
	rm -f z80_zex_test vga_wide_pack_test
	rm -f mz800_test
	rm -rf .mz800-obj .mz800-test
	rm -f emulation_profile_navigation_scanlines_test
	rm -f emulation_profile_navigation_test
	rm -f emulation_profile_test
	rm -f i8080_core_test
	rm -f beeper_timing_test
	rm -f sn76489_test ay8910_test tms9918_test
	rm -f tape_overlay_test
	rm -f sapi1_video_rgb222_test sapi1_video_rgb332_test
	rm -f matrix_keyboard_test matrix_keyboard_test.o matrix_keyboard_test_input.o matrix_keyboard_test_main.o
	rm -f sapi1_test sapi1_storage_test
	rm -f .sapi1-test/machines/sapi1/*.o .sapi1-test/machines/sapi1/*.d
	rm -f .sapi1-test/cpu/i8080/*.o .sapi1-test/cpu/i8080/*.d .sapi1-test/core/*.o .sapi1-test/core/*.d
	rm -f ondra_snapshot_test pi_snapshot_pause_test ondra_menu_test ondra_bin_test
	rm -f rgb222_scanlines_test
	rm -f vga_line_map_test menu_scanlines_test vga_xga_timing_test vga_rgb_setup_test
	rm -f ondra_rom_test ondra_rom_loader_test.o ondra_rom_a_test.o ondra_rom_b_test.o
	rm -f usb_keyboard_auto_test usb_auto_hcd_test.o
	rm -f picoM8host menushot vdp_palette_test hdmi_border_test rgb222_vga_test rgb222_vdp_test.o boot_media_test keyboard_hotkey_test joystick_input_test joystick_gpio_test pmd85_model_test .pmd85-test/*.o menu_action_test menu_view_test *.pgm *.ppm *.png

.PHONY: all clean docs-img test-vdp-palette test-hdmi-border test-rgb222-vga test-boot-media test-keyboard-hotkeys test-joystick test-pmd85 test-menu-actions test-menu-view test-usb-auto
.PHONY: test-ondra-roms
.PHONY: test-scanlines
.PHONY: test-ondra-snapshots test-ondra-web-snapshots

.PHONY: test-ondra-menu

.PHONY: test-ondra-bins
