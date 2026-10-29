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
        $(SRC)/machines/ondra/rom_tesla_v5_a.c \
        $(SRC)/machines/ondra/rom_tesla_v5_b.c \
        $(SRC)/machines/ondra/ondra_keyboard.c \
        $(SRC)/platform/usb_keyboard_input.c

all: picoM8host menushot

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

test-scanlines: vga_line_map_test menu_scanlines_test vga_xga_timing_test vga_rgb_setup_test
	./vga_line_map_test
	./menu_scanlines_test
	./vga_xga_timing_test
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

USB_AUTO_FLAGS := -DPICOM8_KEYBOARD_AUTO_USB=1 -DPICOM8_ENABLE_USB_HOST=1 \
                  -DPICOM8_KEYBOARD_PIO_USB=1 -DPICOM8_USB_HID_ABORT_MS=100
USB_AUTO_SRCS := usb_keyboard_auto_test.cpp $(SRC)/platform/usb_keyboard_host.cpp \
                 $(SRC)/platform/usb_keyboard_detect_screen.cpp
USB_AUTO_STUBS := $(shell find usb_stubs -type f)

usb_auto_hcd_test.o: $(SRC)/platform/tinyusb_host_auto_hcd.c $(USB_AUTO_STUBS)
	$(CC) $(CFLAGS) $(USB_AUTO_FLAGS) -Iusb_stubs -c -o $@ $<

usb_keyboard_auto_test: $(USB_AUTO_SRCS) usb_auto_hcd_test.o $(USB_AUTO_STUBS) \
                        $(SRC)/platform/usb_keyboard_host.h \
                        $(SRC)/platform/usb_keyboard_detect_screen.h
	$(CXX) $(CFLAGS) $(USB_AUTO_FLAGS) -std=c++11 -Iusb_stubs \
		-o $@ $(USB_AUTO_SRCS) usb_auto_hcd_test.o

test-usb-auto: usb_keyboard_auto_test
	./usb_keyboard_auto_test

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

boot_media_test: boot_media_test.c $(SRC)/platform/boot_media.c \
                 $(SRC)/platform/boot_media.h $(SRC)/platform/menu.h $(SRC)/platform/sd_files.h
	$(CC) $(CFLAGS) -o $@ boot_media_test.c $(SRC)/platform/boot_media.c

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
                    raspi_stubs/circle/gpiopin.h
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
    $(SRC)/machines/pmd85/rom_monit1.c
PMD85_TEST_CPP := $(SRC)/machines/pmd85/pmd85_storage.cpp \
    $(SRC)/machines/pmd85/pmd85_module.cpp $(SRC)/machines/pmd85/pmd85_tape.cpp
PMD85_TEST_FLAGS := $(CFLAGS) -DPICOM8_PMD85_MODEL_TEST -DPICOM8_ENABLE_AUDIO=1
PMD85_TEST_SD_INCLUDE := -I../../ports/raspi/src/compat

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

test-pmd85: pmd85_model_test
	./pmd85_model_test "$(PMD85_REFERENCE)"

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
MENU_OBJS := menushot.c $(SRC)/platform/menu.c $(SRC)/platform/fb_draw.c

menushot: $(MENU_OBJS) pico/stdlib.h
	$(CC) $(CFLAGS) -o $@ $(MENU_OBJS)

# Obrázky do dokumentace (SVGA zvětšuje framebuffer 2x).
docs-img: menushot
	./menushot logo logo.ppm
	./menushot machines machines.ppm
	python3 pgm2png.py --scale 2 logo.ppm machines.ppm
	mkdir -p ../../docs/img
	mv logo.png ../../docs/img/picom8_logo.png
	mv machines.png ../../docs/img/picom8_vyber_pocitace.png

clean:
	rm -f rgb222_scanlines_test
	rm -f vga_line_map_test menu_scanlines_test vga_xga_timing_test vga_rgb_setup_test
	rm -f ondra_rom_test ondra_rom_loader_test.o ondra_rom_a_test.o ondra_rom_b_test.o
	rm -f usb_keyboard_auto_test usb_auto_hcd_test.o
	rm -f picoM8host menushot vdp_palette_test hdmi_border_test rgb222_vga_test rgb222_vdp_test.o boot_media_test keyboard_hotkey_test joystick_input_test joystick_gpio_test pmd85_model_test .pmd85-test/*.o menu_action_test menu_view_test *.pgm *.ppm *.png

.PHONY: all clean docs-img test-vdp-palette test-hdmi-border test-rgb222-vga test-boot-media test-keyboard-hotkeys test-joystick test-pmd85 test-menu-actions test-menu-view test-usb-auto
.PHONY: test-ondra-roms
.PHONY: test-scanlines
