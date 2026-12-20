// Snímky obrazovek sdíleného menu picoM8 bez Pica.
//
// Překládá se skutečný src/platform/menu.c a fb_draw.c; VGA, USB host a
// klávesnice jsou nahrazené tady. Framebuffer se uloží jako barevné PPM
// (formát pixelu podle vga_color.h -> 24 bit), na PNG ho
// převede pgm2png.py.
//
//   ./menushot logo <soubor.ppm>       poslední snímek úvodní animace
//   ./menushot machines <soubor.ppm>   výběr počítače
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "hid_keys.h"
#include "machine.h"
#include "machine_images.h"
#include "menu.h"
#include "vga.h"

// --- náhrada VGA ---------------------------------------------------------
static uint8_t fb[VGA_FB_H][VGA_FB_W];
static uint32_t vga_frames;

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }

// Každý dotaz posune snímek, takže čekání v menu i v animaci doběhne hned.
uint32_t vga_frame_count(void) { return vga_frames++; }

// Výřez framebufferu tady nikdo neskenuje, menu kreslí do celého.
void vga_menu_view(int active) { (void)active; }

// --- náhrada měření rychlosti -------------------------------------------
uint32_t picom8_perf_fps_x10(void) { return 500; }
uint32_t picom8_perf_load_percent(void) { return 42; }

// --- náhrada USB --------------------------------------------------------
void usb_keyboard_host_task(void) {}

// Enter se „zmáčkne“ až po pár dotazech, aby se obrazovka stihla vykreslit
// a menu se vrátilo. -1 = žádná klávesa (animace musí doběhnout celá).
static int enter_after = -1;
static int key_polls;

int usb_keyboard_input_usage_held(uint8_t usage) {
    ++key_polls;
    return enter_after >= 0 && key_polls > enter_after && usage == HID_ENTER;
}

// --- stroje: jen to, co menu zobrazí -------------------------------------
#define SHOT_MACHINE(id, label, cpu, hz) \
    static const machine_iface_t id = { .name = label, .cpu_name = cpu, .cpu_hz = hz, \
                                        .image = &machine_image_##id }
SHOT_MACHINE(ondra, "Ondra SPO 186", "Z80", 2000000);
SHOT_MACHINE(pmd85, "PMD 85", "i8080", 2048000);
SHOT_MACHINE(mato, "Maťo", "i8080", 2048000);
SHOT_MACHINE(sordm5, "SORD M5", "Z80", 3579545);
SHOT_MACHINE(msx1, "MSX1 (PAL)", "Z80", 3579545);
SHOT_MACHINE(sapi1, "SAPI-1", "i8080", 2000000);
SHOT_MACHINE(mz800, "Sharp MZ-800", "Z80", 3546895);
const machine_iface_t *const machine_list[] = { &ondra, &pmd85, &mato, &sordm5, &msx1, &sapi1, &mz800 };
const int machine_count = (int)(sizeof machine_list / sizeof machine_list[0]);

// Zpět z kvantovaného kanálu na 0..255; profil desky dodá vga_color.h.
static uint8_t chan_to_8bit(uint8_t pixel, unsigned shift, unsigned bits) {
    unsigned max = (1u << bits) - 1u;
    unsigned v = (pixel >> shift) & max;
    return (uint8_t)((v * 255u + max / 2u) / max);
}

static int save_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", VGA_FB_W, VGA_FB_H);
    for (int y = 0; y < VGA_FB_H; ++y)
        for (int x = 0; x < VGA_FB_W; ++x) {
            uint8_t c = fb[y][x];
            uint8_t rgb[3] = {
                chan_to_8bit(c, VGA_R_SHIFT, VGA_R_BITS),
                chan_to_8bit(c, VGA_G_SHIFT, VGA_G_BITS),
                chan_to_8bit(c, VGA_B_SHIFT, VGA_B_BITS),
            };
            fwrite(rgb, 1, sizeof rgb, f);
        }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 3 && argc != 4) {
        fprintf(stderr, "usage: %s logo|machines <file.ppm> [selected machine]\n", argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "logo") == 0) {
        menu_boot_logo();
    } else if (strcmp(argv[1], "machines") == 0) {
        enter_after = 40;
        menu_select_machine(argc == 4 ? atoi(argv[3]) : 0);
    } else {
        fprintf(stderr, "unknown screen %s\n", argv[1]);
        return 2;
    }
    return save_ppm(argv[2]);
}
