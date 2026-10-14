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
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=8 \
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
	$(CXX) $(CFLAGS) -std=c++11 -DRASPIM8=1 -DPICOM8_VGA_RGB_BITS=6 \
		-Iraspi_stubs -I$(SRC) -o $@ rgb222_vga_test.cpp \
		../../ports/raspi/src/circle_vga.cpp rgb222_vdp_test.o

test-rgb222-vga: rgb222_vga_test
	./rgb222_vga_test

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
	rm -f picoM8host menushot vdp_palette_test hdmi_border_test rgb222_vga_test rgb222_vdp_test.o boot_media_test keyboard_hotkey_test menu_action_test menu_view_test *.pgm *.ppm *.png

.PHONY: all clean docs-img test-vdp-palette test-hdmi-border test-rgb222-vga test-boot-media test-keyboard-hotkeys test-menu-actions test-menu-view
