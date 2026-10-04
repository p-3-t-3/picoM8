// Hostitelský běh picoM8: strojová vrstva bez Pica, VGA a USB.
//
// Kromě ladění slouží jako důkaz, že architektura drží pohromadě —
// prochází celou cestou stroj -> cpu.h -> video snapshot -> framebuffer.
// Hostitel nemá SD ani menu, proto jede přímo tabulka ondra_machine
// s vestavěnou EPROM (PICOM8_HOST_BUILD).
//
//   ./picoM8host [prikaz ...]              vestavena EPROM jako ve firmware
//   ./picoM8host <rom_a> <rom_b> [prikaz ...]   vlastni dvojice EPROM
//     wait:<n>          odsimuluje n snímků
//     shot:<soubor.pgm> uloží framebuffer
//     hid:<usage>[,<mods>],<n>  podrží HID klávesu n snímků a pak ji pustí
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/machine.h"
#include "../../src/core/video.h"
#include "../../src/cpu/z80/z80_adapter.h"
#include "../../src/machines/ondra/ondra.h"
#include "../../src/platform/usb_keyboard_input.h"

#define FB_W 320
#define FB_H 256

extern const machine_iface_t ondra_machine;

static uint8_t fb[FB_H][FB_W];
static const machine_iface_t *M;

// Core 1 v malém: po každém snímku si vyzvedne snapshot a vykreslí ho.
static void pump_video(void) { video_consume(&fb[0][0], FB_W); }

// Stejné pořadí jako loop() ve firmware: vstup, snímek, obraz.
static void run_frames(int n) {
    for (int i = 0; i < n; ++i) {
        if (M->read_input) M->read_input();
        M->run_frame();
        pump_video();
    }
}

// Pošle HID report toutéž cestou jako USB host na Core 1, takže se
// otestuje i překlad do matice v machines/ondra/ondra_keyboard.c.
static void hid_hold(uint8_t usage, uint8_t mods, int frames) {
    uint8_t keys[6] = { usage, 0, 0, 0, 0, 0 };

    // Skutečná klávesnice pošle přeřazovač dřív než znak a ROM matici
    // čte po řádcích; kdyby oboje přišlo naráz, u některých řádků by se
    // SHIFT minul a psalo by se malými písmeny.
    if (mods) {
        usb_keyboard_input_set_report(mods, NULL);
        run_frames(6);
    }
    usb_keyboard_input_set_report(mods, keys);
    run_frames(frames);
    usb_keyboard_input_clear_report();
    run_frames(frames);
}

static void dump_pgm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    fprintf(f, "P5\n%d %d\n255\n", FB_W, FB_H);
    for (int y = 0; y < FB_H; ++y)
        for (int x = 0; x < FB_W; ++x) {
            uint8_t v = fb[y][x] ? 255 : 0;
            fwrite(&v, 1, 1, f);
        }
    fclose(f);
}

static long load_file(const char *path, uint8_t *dst, long max) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    long n = (long)fread(dst, 1, (size_t)max, f);
    fclose(f);
    return n;
}

static uint8_t rom_a[0x2000], rom_b[0x2000];

int main(int argc, char **argv) {
    M = &ondra_machine;

    // Dvojice EPROM na začátku je volitelná. Bez ní se jede přes M->boot(),
    // tedy přesně tou cestou, kterou pouziva firmware.
    int first_cmd = 1;
    int use_files = argc >= 3 && argv[1][0] != '\0' &&
                    strchr(argv[1], ':') == NULL;
    if (use_files) first_cmd = 3;
    printf("machine: %s | cpu: %s | %d fps | %u Hz\n",
           M->name, M->cpu_name, M->fps, (unsigned)M->cpu_hz);
    printf("video:   %s | %ux%u | snapshot %zu B (x2 = %zu B RAM)\n",
           M->video->name, M->video->width, M->video->height,
           M->video->snapshot_size, 2 * M->video->snapshot_size);

    if (!video_init(M->video)) { fprintf(stderr, "video_init failed\n"); return 1; }

    if (use_files) {
        long la = load_file(argv[1], rom_a, sizeof rom_a);
        long lb = load_file(argv[2], rom_b, sizeof rom_b);
        ondra_bus_init(rom_a, (int)la, rom_b, (int)lb);
        printf("rom:     %s + %s\n", argv[1], argv[2]);
    } else {
        M->boot();
        printf("rom:     vestavena (M->boot)\n");
    }

    usb_keyboard_input_init();
    run_frames(60);

    for (int i = first_cmd; i < argc; ++i) {
        const char *cmd = argv[i];
        if (strncmp(cmd, "wait:", 5) == 0) run_frames(atoi(cmd + 5));
        else if (strncmp(cmd, "shot:", 5) == 0) dump_pgm(cmd + 5);
        else if (strncmp(cmd, "hid:", 4) == 0) {
            unsigned usage, mods = 0; int n = 8;
            if (sscanf(cmd + 4, "%x,%x,%d", &usage, &mods, &n) == 3 ||
                sscanf(cmd + 4, "%x,%d", &usage, &n) == 2)
                hid_hold((uint8_t)usage, (uint8_t)mods, n);
            else fprintf(stderr, "bad hid: %s\n", cmd);
        } else fprintf(stderr, "unknown command %s\n", cmd);
    }

    cpu_common_state_t s;
    cpu_get_common_state(&s);
    printf("final pc=%04X sp=%04X | rows=%u ven=%d | dropped frames=%u\n",
           s.pc, s.sp, ondra_video_rows(), ondra_video_enabled(),
           (unsigned)video_dropped_frames());
    return 0;
}
