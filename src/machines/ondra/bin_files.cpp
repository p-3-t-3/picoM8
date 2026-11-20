#include "bin_files.h"

#include <SD.h>
#include "sd_files.h"
#include "vga.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "ondra.h"
#include "../../cpu/z80/z80.h"
#include "usb_keyboard_host.h"
extern const machine_iface_t ondra_machine;
}

typedef struct {
    int blocks;
    int has_start;
    uint16_t start;
} bin_info_t;

static char last_error[80];
static int last_started;
static uint16_t last_start;
static int last_blocks;

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Neznama chyba BIN");
}

static int read_exact(File &file, uint8_t *dst, size_t len) {
    return sd_read_exact(file, dst, len);
}

static int read_u8(File &file, uint8_t *value) {
    return read_exact(file, value, 1);
}

static int read_u16(File &file, uint16_t *value) {
    uint8_t b[2];
    if (!read_exact(file, b, sizeof b)) return 0;
    *value = (uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

// Borrow the paused logical framebuffer rather than allocating another 64 KB
// on Pico. A bitmap tracks written addresses so monitor-initialized RAM and
// gaps between BIN blocks survive. Overlapping blocks keep their last write.
static const size_t BIN_RAM_SIZE = 65536;
static const size_t BIN_MASK_SIZE = BIN_RAM_SIZE / 8;
static_assert(VGA_FB_W * VGA_FB_H >= BIN_RAM_SIZE + BIN_MASK_SIZE,
              "BIN staging requires 72 KB of logical framebuffer");
static const int ONDRA_BIN_WARMUP_FRAMES = 50;

static int stage_bin(File &file, bin_info_t *info, uint8_t *data, uint8_t *mask) {
    memset(info, 0, sizeof *info);
    memset(mask, 0, BIN_MASK_SIZE);
    uint32_t pos = 0;
    const uint32_t total = file.size();
    while (pos < total) {
        uint8_t type;
        if (!read_u8(file, &type)) {
            set_error("Neocekavany konec BIN");
            return 0;
        }
        ++pos;
        if (type == 0x01) {
            uint16_t addr, len;
            if (total - pos < 4 || !read_u16(file, &addr) || !read_u16(file, &len)) {
                set_error("Neocekavany konec hlavicky bloku");
                return 0;
            }
            pos += 4;
            if ((uint32_t)addr + len > BIN_RAM_SIZE) {
                set_error("BIN blok presahuje RAM");
                return 0;
            }
            if (len > total - pos) {
                set_error("BIN blok je kratsi nez hlavicka");
                return 0;
            }
            for (uint32_t done = 0; done < len;) {
                size_t part = len - done;
                if (part > 128) part = 128;
                uint32_t start = (uint32_t)addr + done;
                if (!read_exact(file, data + start, part)) {
                    set_error("Chyba pri cteni BIN bloku");
                    return 0;
                }
                for (uint32_t offset = start; offset < start + part; ++offset)
                    mask[offset >> 3] |= (uint8_t)(1u << (offset & 7));
                done += (uint32_t)part;
                usb_keyboard_host_task();
            }
            pos += len;
            ++info->blocks;
        } else if (type == 0x02) {
            if (total - pos < 2 || !read_u16(file, &info->start)) {
                set_error("Neocekavany konec start bloku");
                return 0;
            }
            info->has_start = 1;
            return 1; // The start block terminates a BIN, as in the monitor.
        } else {
            set_error("Neznamy typ BIN bloku");
            return 0;
        }
    }
    if (info->blocks > 0) return 1;
    set_error("Prazdny BIN");
    return 0;
}

static void fresh_machine(void) {
    // The menu owns execution while the emulation core waits. Run one
    // emulated second so the selected monitor initializes ports, video,
    // stack and system variables before a self-starting BIN takes over.
    // A Z80 RESET leaves several registers undefined/preserved. Match the
    // emulator's initial power-on values instead of inheriting a previous BIN.
    z80_state_t power_on = {};
    z80_set_state(&power_on);
    ondra_machine.reset(1);
    for (int frame = 0; frame < ONDRA_BIN_WARMUP_FRAMES; ++frame) {
        ondra_machine.run_frame();
        if ((frame & 7) == 0) usb_keyboard_host_task();
    }
}

static void apply_bin(const bin_info_t *info, const uint8_t *data, const uint8_t *mask) {
    if (info->has_start) fresh_machine();
    // Data-only BINs keep the current CPU, tape and peripheral state.
    // Preserve the existing loader's RAM mapping behavior for both forms.
    ondra_map_ram();
    for (uint32_t offset = 0; offset < BIN_RAM_SIZE;) {
        if (!(mask[offset >> 3] & (1u << (offset & 7)))) { ++offset; continue; }
        uint32_t start = offset++;
        while (offset < BIN_RAM_SIZE && offset - start < 128 &&
               (mask[offset >> 3] & (1u << (offset & 7)))) ++offset;
        ondra_write_ram((uint16_t)start, data + start, (uint16_t)(offset - start));
    }
    if (info->has_start) ondra_jump(info->start);
}

void ondra_bin_files_init(void) {
    if (sd_file_browser_scan("/ondra/bins", "bin")) last_error[0] = '\0';
    else set_error(sd_card_last_error());
}

int ondra_bin_file_count(void) { return sd_file_browser_count(); }

const char *ondra_bin_file_name(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->name : "";
}

const char *ondra_bin_file_path(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->path : "";
}

uint32_t ondra_bin_file_size(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->size : 0;
}

void ondra_bin_files_release(void) { sd_file_browser_release(); }

int ondra_bin_file_load(const char *path) {
    last_started = 0;
    last_start = 0;
    last_blocks = 0;
    if (!path || !path[0]) {
        set_error("Neplatna cesta BIN");
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        set_error("BIN nelze otevrit");
        return 0;
    }

    vga_suspend();
    uint8_t *data = &vga_framebuffer()[0][0];
    uint8_t *mask = data + BIN_RAM_SIZE;
    bin_info_t info;
    int ok = stage_bin(file, &info, data, mask);
    file.close();
    // No BIN file operations or staging failures remain after this point.
    if (ok) apply_bin(&info, data, mask);
    vga_clear(0);
    vga_resume();
    if (!ok) return 0;
    last_started = info.has_start;
    last_start = info.start;
    last_blocks = info.blocks;
    last_error[0] = '\0';
    return 1;
}

int ondra_bin_file_last_started(void) { return last_started; }
uint16_t ondra_bin_file_last_start(void) { return last_start; }
int ondra_bin_file_last_blocks(void) { return last_blocks; }
const char *ondra_bin_file_last_error(void) { return last_error; }
