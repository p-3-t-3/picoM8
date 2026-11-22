// Host test: Sharp MZ-800 boots the real ROMs (SW1 = MZ-800 and MZ-700),
// renders the picture, and loads an MZF through the PC5 tape waveform.
//
//   ./mz800_test [tape.mzf] [out-dir] [700|basic]
//
// Screenshots (PPM) go to out-dir when given.
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <string>
#include <time.h>

#include "SD.h"
#include "SPI.h"

extern "C" {
#include "machines/mz800/mz800.h"
#include "core/video.h"
#include "cpu/z80/z80.h"
#include "core/machine.h"
#include "platform/tape_overlay.h"
}

// --- host SD card ----------------------------------------------------
static std::string root = ".mz800-test";
struct RaspiM8FileImpl { unsigned refs; FILE *file; DIR *dir; std::string path, name; };
File::File(const File &f) : impl_(f.impl_) { if (impl_) ++impl_->refs; }
File &File::operator=(const File &f) {
    if (this != &f) { release(); impl_ = f.impl_; if (impl_) ++impl_->refs; }
    return *this;
}
File::~File() { release(); }
void File::release() {
    if (impl_ && !--impl_->refs) {
        if (impl_->file) fclose(impl_->file);
        if (impl_->dir) closedir(impl_->dir);
        delete impl_;
    }
    impl_ = nullptr;
}
File::operator bool() const { return impl_ && (impl_->file || impl_->dir); }
void File::close() {
    if (!impl_) return;
    if (impl_->file) { fclose(impl_->file); impl_->file = nullptr; }
    if (impl_->dir) { closedir(impl_->dir); impl_->dir = nullptr; }
}
bool File::isDirectory() { return impl_ && impl_->dir; }
const char *File::name() { return impl_->name.c_str(); }
int File::read(void *data, size_t len) {
    return *this && impl_->file ? (int)fread(data, 1, len, impl_->file) : -1;
}
int File::read() { uint8_t b; return read(&b, 1) == 1 ? b : -1; }
size_t File::write(const uint8_t *, size_t) { return 0; }
void File::flush() {}
int File::available() { return 0; }
int File::peek() { return -1; }
bool File::seek(uint32_t p) { return *this && impl_->file && fseek(impl_->file, p, SEEK_SET) == 0; }
uint32_t File::size() {
    long here = ftell(impl_->file); fseek(impl_->file, 0, SEEK_END);
    long n = ftell(impl_->file); fseek(impl_->file, here, SEEK_SET);
    return (uint32_t)n;
}
uint32_t File::position() { return (uint32_t)ftell(impl_->file); }
File File::openNextFile(int mode) {
    if (!isDirectory()) return File();
    while (struct dirent *e = readdir(impl_->dir)) {
        if (e->d_name[0] == '.') continue;
        return SD.open((impl_->path + "/" + e->d_name).c_str(), mode);
    }
    return File();
}
void File::rewindDirectory() { if (isDirectory()) rewinddir(impl_->dir); }
SDClass SD;
SPIClassStub SPI1;
bool SDClass::begin(int, int, SPIClassStub &) { return true; }
void SDClass::end(bool) {}
File SDClass::open(const char *path, int mode) {
    std::string full = root + path;
    struct stat st;
    DIR *dir = stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode) ? opendir(full.c_str()) : NULL;
    FILE *file = dir ? NULL : fopen(full.c_str(), mode == FILE_WRITE ? "wb+" : "rb");
    if (!dir && !file) return File();
    const char *base = strrchr(path, '/');
    return File(new RaspiM8FileImpl{1, file, dir, path, base ? base + 1 : path});
}
bool SDClass::exists(const char *p) { struct stat s; return stat((root + p).c_str(), &s) == 0; }
bool SDClass::mkdir(const char *p) { return ::mkdir((root + p).c_str(), 0700) == 0; }
bool SDClass::remove(const char *p) { return ::remove((root + p).c_str()) == 0; }
bool SDClass::rename(const char *a, const char *b) { return ::rename((root + a).c_str(), (root + b).c_str()) == 0; }

// --- keyboard: one held HID usage ------------------------------------
static uint8_t held_usage, held_mods;
extern "C" {
void usb_keyboard_host_task(void) {}
void usb_keyboard_input_get_machine_report(uint8_t *mods, uint8_t keys[6]) {
    *mods = held_mods;
    memset(keys, 0, 6);
    keys[0] = held_usage;
}
static uint8_t unused_fb[256][320];
uint8_t (*vga_framebuffer(void))[320] { return unused_fb; }   // fb_draw, not drawn here

// SN76489 stub: counts what the board clocks into the 8253 beeper.
static struct { uint64_t active_t, silent_t; uint32_t calls, tones, psg_writes; } beeper;
void sn76489_reset(void) {}
void sn76489_write(uint8_t) { ++beeper.psg_writes; }
void sn76489_set_clock(uint32_t) {}
void sn76489_beeper_reset(uint32_t, uint32_t) {}
void sn76489_beeper_set_tone(uint32_t) { ++beeper.tones; }
void sn76489_beeper_advance(uint8_t active, uint32_t t) {
    ++beeper.calls;
    (active ? beeper.active_t : beeper.silent_t) += t;
}
}

// --- helpers ----------------------------------------------------------
static uint8_t fb[256][320];
static const char *out_dir;

static void frames(int n) {
    for (int i = 0; i < n; ++i) {
        mz800_keyboard_update();
        mz800_run_frame();
    }
}

static void tap(uint8_t usage, int hold = 4, int after = 4) {
    held_usage = usage;
    frames(hold);
    held_usage = 0;
    frames(after);
}

static void render(void) { mz800_video_source.render(NULL, &fb[0][0], 320); }

// Types text on the positional keyboard: letters, digits, space, Enter,
// '"' (Shift+2) and ':' (the ' key).
static void type_text(const char *text) {
    for (const char *c = text; *c; ++c) {
        uint8_t usage = 0, mods = 0;
        if (*c >= 'A' && *c <= 'Z') usage = (uint8_t)(0x04 + *c - 'A');
        else if (*c >= '1' && *c <= '9') usage = (uint8_t)(0x1e + *c - '1');
        else if (*c == '0') usage = 0x27;
        else if (*c == ' ') usage = 0x2c;
        else if (*c == '\n') usage = 0x28;
        else if (*c == ':') usage = 0x34;
        else if (*c == '"') { usage = 0x1f; mods = 0x02; }
        assert(usage);
        held_mods = mods;
        tap(usage);
        held_mods = 0;
    }
}

// The 640-pixel picture as the wide scanout sends it: every row from the
// line source, plus a screenshot of it.
static void check_wide(const char *name) {
    video_set_wide_supported(1);
    render();
    assert(mz800_video_source.wide && mz800_video_source.wide());
    static uint8_t wide[256][640];
    for (unsigned row = 0; row < 256; ++row)
        memcpy(wide[row], mz800_video_source.wide_line(row), 640);
    // Border rows are the framebuffer doubled (the overlay lives there).
    for (int row = 0; row < 256; ++row) {
        if (row >= 28 && row < 228) continue;
        for (int x = 0; x < 640; ++x) assert(wide[row][x] == fb[row][x / 2]);
    }
    // Picture rows: one bit per pixel, bit 0 leftmost, two colours.
    const uint8_t *v = mz800_vram();
    int colour[2] = { -1, -1 }, set = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 640; ++x) {
            int bit = (v[y * 80 + x / 8] >> (x & 7)) & 1;
            uint8_t px = wide[28 + y][x];
            if (colour[bit] < 0) colour[bit] = px;
            assert(px == colour[bit]);
            set += bit;
        }
    assert(colour[0] >= 0 && colour[1] >= 0 && colour[0] != colour[1]);
    printf("Wide 640x200: %d lit pixels, colours %02X/%02X\n", set, colour[0], colour[1]);
    if (out_dir) {
        std::string path = std::string(out_dir) + "/" + name + ".ppm";
        FILE *f = fopen(path.c_str(), "wb");
        assert(f);
        fprintf(f, "P6\n640 256\n255\n");
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 640; ++x) {
                uint8_t c = wide[y][x];
                uint8_t rgb[3] = { (uint8_t)(((c >> 4) & 3) * 85), (uint8_t)(((c >> 2) & 3) * 85),
                                   (uint8_t)((c & 3) * 85) };
                fwrite(rgb, 1, 3, f);
            }
        fclose(f);
    }
    video_set_wide_supported(0);
}

static void shot(const char *name) {
    render();
    if (!out_dir) return;
    std::string path = std::string(out_dir) + "/" + name + ".ppm";
    FILE *f = fopen(path.c_str(), "wb");
    assert(f);
    fprintf(f, "P6\n320 256\n255\n");
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 320; ++x) {
            uint8_t v = fb[y][x];
            uint8_t rgb[3] = { (uint8_t)(((v >> 4) & 3) * 85), (uint8_t)(((v >> 2) & 3) * 85),
                               (uint8_t)((v & 3) * 85) };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

// Pixels in the 320x200 canvas that differ from the top-left one.
static int busy_pixels(void) {
    int n = 0;
    for (int y = 28; y < 228; ++y)
        for (int x = 0; x < 320; ++x) n += fb[y][x] != fb[28][0];
    return n;
}

// MZ-700 display code text of one row (A-Z, 0-9, space; others '.').
static std::string text_row(int row) {
    const uint8_t *v = mz800_vram();
    std::string s;
    for (int c = 0; c < 40; ++c) {
        uint8_t b = v[0x3000 + row * 40 + c];
        if (b == 0 || b == 0xf0) s += ' ';
        else if (b >= 0x01 && b <= 0x1a) s += (char)('A' + b - 1);
        else if (b >= 0x20 && b <= 0x29) s += (char)('0' + b - 0x20);
        else s += '.';
    }
    return s;
}

static int screen_contains(const char *needle) {
    for (int r = 0; r < 25; ++r)
        if (text_row(r).find(needle) != std::string::npos) return 1;
    return 0;
}

static void boot(int mz700) {
    mz800_set_sw1_mz700(mz700);
    mz800_bus_init();
}

static const machine_iface_t overlay_machine = { .name = "MZ-800", .tape_status = mz800_tape_status };

typedef struct { int frames; uint16_t pc; uint32_t vram_hash; } load_result_t;

// Boot, type the load command, insert the tape and wait for the first copy.
#ifdef MZ800_STATS
// Per-frame board statistics and host timing of a running program.
static void profile(const char *label) {
    {
        // Machine state after the load and 500 frames (for loop equivalence checks).
        uint32_t h = 2166136261u;
        for (int i = 0; i < MACHINE_RAM_SIZE; ++i) h = (h ^ machine_ram[i]) * 16777619u;
        for (int i = 0; i < 0x4000; ++i) h = (h ^ mz800_vram()[i]) * 16777619u;
        z80_state_t z; z80_get_state(&z);
        printf("State: RAM+VRAM %08X PC=%04X SP=%04X\n", h, z.pc, z.sp);
    }
    memset(&mz800_stats, 0, sizeof mz800_stats);
    memset(&beeper, 0, sizeof beeper);
    frames(100);
    const mz800_stats_t &st = mz800_stats;
    printf("%s per frame: %u instructions, slow reads %u, slow writes %u, IN %u, OUT %u, "
           "events %u, IRQ checks %u, RETI %u, PIT0 sync %u, bank changes %u, ROM fetches %u\n",
           label, st.instructions / 100, st.slow_read / 100, st.slow_write / 100,
           st.io_read / 100, st.io_write / 100, st.events / 100, st.irq_checks / 100,
           st.reti_checks / 100, st.pit0_sync / 100, st.rebuild_map / 100, st.rom_reads / 100);
    for (int i = 0; i < 16; ++i) if (st.io_port[i]) printf("  IN %02X: %u\n", st.io_port_id[i], st.io_port[i] / 100);
    for (int i = 0; i < 256; ++i) if (st.out_port[i]) printf("  OUT %02X: %u per 100 frames\n", i, st.out_port[i]);
    for (int i = 0; i < 16; ++i) if (st.slow_page[i] >= 100) printf("  slow reads %X000: %u\n", i, st.slow_page[i] / 100);
    for (int i = 0; i < 16; ++i) if (st.slow_wpage[i] >= 100) printf("  slow writes %X000: %u\n", i, st.slow_wpage[i] / 100);
    for (int i = 0; i < 16; ++i) if (st.periph_read[i] >= 100) printf("  read E0%02X: %u\n", i, st.periph_read[i] / 100);
    printf("  beeper: %llu T sounding, %u calls, %u pitch changes, %u PSG writes (per 100 frames)\n",
           (unsigned long long)beeper.active_t, beeper.calls, beeper.tones, beeper.psg_writes);
    assert(beeper.active_t == st.beep_ref_t);   // batched beeper gets every cycle
#if PICOM8_Z80_OPCODE_HISTOGRAM
    {
        // Most frequent opcodes over the next 100 frames (prefixes separately).
        uint32_t h[256];
        z80_take_opcode_histogram(h);
        for (int prefix : { 0, 0xcb, 0xdd, 0xed, 0xfd }) if (prefix) z80_take_prefix_histogram((uint8_t)prefix, h);
        z80_take_opcode_histogram(h);
        frames(100);
        for (int prefix : { 0, 0xcb, 0xdd, 0xed, 0xfd }) {
            if (prefix) z80_take_prefix_histogram((uint8_t)prefix, h);
            else z80_take_opcode_histogram(h);
            uint32_t total = 0;
            for (int i = 0; i < 256; ++i) total += h[i];
            if (!total) continue;
            printf("  %s opcodes per frame: %u;", prefix ? (prefix == 0xcb ? "CB" : prefix == 0xdd ? "DD" : prefix == 0xed ? "ED" : "FD") : "base", total / 100);
            for (int k = 0; k < 12; ++k) {
                int best = 0;
                for (int i = 1; i < 256; ++i) if (h[i] > h[best]) best = i;
                if (!h[best]) break;
                printf(" %02X:%u", best, h[best] / 100);
                h[best] = 0;
            }
            printf("\n");
        }
    }
#endif
    for (int i = 0; i < 16; ++i) if (st.periph_write[i] >= 100) printf("  write E0%02X: %u\n", i, st.periph_write[i] / 100);
    if (getenv("MZ800_TIME")) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        int n = atoi(getenv("MZ800_TIME")) > 1 ? atoi(getenv("MZ800_TIME")) : 2000;
        for (int i = 0; i < n; ++i) mz800_run_frame();
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double frame_ns = ((t1.tv_sec - t0.tv_sec) * 1e9 + (t1.tv_nsec - t0.tv_nsec)) / n;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int i = 0; i < 2000; ++i)
            for (int c = 0; c < 70886;) c += z80_run_instruction();
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double core_ns = ((t1.tv_sec - t0.tv_sec) * 1e9 + (t1.tv_nsec - t0.tv_nsec)) / 2000;
        printf("  host: %.0f ns/frame, Z80 core alone %.0f ns (%.0f%%)\n", frame_ns, core_ns,
               100.0 * core_ns / frame_ns);
    }
}
#endif

static load_result_t load_tape(int mz700, int mode, const char *shot_name) {
    mz800_set_tape_mode(mode);
    boot(mz700);
    frames(150);
    if (mz700) {                        // monitor: M, then L + Enter
        tap(0x10);
        frames(15);
        tap(0x0f);
        tap(0x28);
    } else {
        tap(0x06);                      // IPL: C = cassette
    }
    const char *error = mz800_tape_insert("/mz800/tapes/test.mzf");
    assert(!error);
    int f = 0, last = -1;
    for (; f < 50 * 600; ++f) {
        frames(1);
        int pct = mz800_tape_progress_percent();
        if (mode == MZ800_TAPE_REAL && (pct / 10 != last / 10 || f % 2500 == 0)) {
            printf("  tape %3d%% at frame %d, running %d, PC=%04X\n", pct, f,
                   mz800_tape_running, z80_get_pc());
            last = pct;
        }
        if (pct == 100) break;          // the ROM also pauses the motor after the header
    }
    frames(250);
    shot(shot_name);
    mz800_gdg_view_t g;
    mz800_gdg_view(&g);
    const uint8_t *v = mz800_vram();
    uint32_t hash = 2166136261u;
    int nz = 0;
    for (int i = 0; i < 0x4000; ++i) { hash = (hash ^ v[i]) * 16777619u; nz += v[i] != 0; }
    printf("%s: %d frames, PC=%04X, tape %d%%, GDG DMD=%02X palette=%X,%X,%X,%X border=%X, "
           "VRAM nonzero %d\n", mode == MZ800_TAPE_REAL ? "Waveform load" : "Instant load", f,
           z80_get_pc(), mz800_tape_progress_percent(), g.dmd, g.palette[0], g.palette[1],
           g.palette[2], g.palette[3], g.border, nz);
    assert(mz800_tape_progress_percent() == 100);
    assert(!mz800_tape_running);        // the ROM stopped the motor
    load_result_t r = { f, (uint16_t)z80_get_pc(), hash };
    mz800_tape_eject();
    return r;
}

int main(int argc, char **argv) {
    const char *tape = argc > 1 && argv[1][0] ? argv[1] : NULL;
    out_dir = argc > 2 && argv[2][0] ? argv[2] : NULL;
    assert(mz800_alloc_vram());
    assert(video_init(&mz800_video_source));

    // SW1 = MZ-800: the IPL draws its menu into the 320x200 bitmap.
    boot(0);
    frames(150);
    shot("mz800_ipl");
    int ipl_pixels = busy_pixels();
#ifdef MZ800_STATS
    {
        memset(&mz800_stats, 0, sizeof mz800_stats);
        frames(100);
        const mz800_stats_t &st = mz800_stats;
        printf("Idle IPL per frame: %u instructions, slow reads %u, slow writes %u, IN %u, OUT %u, "
               "events %u, IRQ checks %u, PIT0 sync %u, bank changes %u, ROM fetches %u\n",
               st.instructions / 100, st.slow_read / 100, st.slow_write / 100, st.io_read / 100,
               st.io_write / 100, st.events / 100, st.irq_checks / 100, st.pit0_sync / 100,
               st.rebuild_map / 100, st.rom_reads / 100);
        for (int i = 0; i < 16; ++i) if (st.io_port[i]) printf("  IN %02X: %u/frame\n", st.io_port_id[i], st.io_port[i] / 100);
        for (int i = 0; i < 16; ++i) if (st.slow_page[i]) printf("  slow reads page %X000: %u/frame\n", i, st.slow_page[i] / 100);
        printf("  slow reads in MZ-700 mode: %u/frame\n", st.slow_mode700 / 100);
    }
    if (getenv("MZ800_PROFILE")) profile("IPL");
#endif
    printf("MZ-800 IPL: PC=%04X, %d drawn pixels\n", z80_get_pc(), ipl_pixels);
    assert(ipl_pixels > 500);

    // SW1 = MZ-700: IPL hands over to the MZ-700 monitor in text mode.
    boot(1);
    frames(150);
    shot("mz700_ipl");
    printf("MZ-700 IPL: PC=%04X\n", z80_get_pc());
    for (int r = 0; r < 25; ++r) {
        std::string s = text_row(r);
        if (s.find_first_not_of(' ') != std::string::npos) printf("  |%s|\n", s.c_str());
    }
    tap(0x10);                          // M = monitor
    frames(30);
    shot("mz700_monitor");
    printf("MZ-700 after M: PC=%04X\n", z80_get_pc());
    for (int r = 0; r < 25; ++r) {
        std::string s = text_row(r);
        if (s.find_first_not_of(' ') != std::string::npos) printf("  |%s|\n", s.c_str());
    }
    assert(screen_contains("MONITOR"));

    if (tape) {
        // Copy the tape into the fake SD card.
        mkdir(root.c_str(), 0700);
        mkdir((root + "/mz800").c_str(), 0700);
        mkdir((root + "/mz800/tapes").c_str(), 0700);
        std::string dst = root + "/mz800/tapes/test.mzf";
        std::string cmd = std::string("cp '") + tape + "' '" + dst + "'";
        assert(system(cmd.c_str()) == 0);
        int mz700 = argc > 3 && !strcmp(argv[3], "700");

        // Physical waveform through PC5, then the ROM trap; same result.
        load_result_t real = load_tape(mz700, MZ800_TAPE_REAL, "mz800_tape");
        load_result_t fast = load_tape(mz700, MZ800_TAPE_INSTANT, "mz800_tape_instant");
        printf("Instant load: %d frames instead of %d\n", fast.frames, real.frames);
#ifdef MZ800_STATS
        if (getenv("MZ800_PROFILE")) {
            load_tape(mz700, MZ800_TAPE_INSTANT, "mz800_profile");
            for (int i = 0; i < 10; ++i) {
                frames(50);
                z80_state_t z; z80_get_state(&z);
                printf("  PC=%04X SP=%04X IM%d IFF1=%d\n", z.pc, z.sp, z.imode, z.iff1);
            }
            profile("Program");
        }
#endif
        assert(fast.frames < 30);
        if (strstr(tape, "cmt-demo")) {
            assert(real.pc >= 0x2000 && real.pc < 0x2100);
            assert(fast.pc >= 0x2000 && fast.pc < 0x2100);
            assert(real.vram_hash == fast.vram_hash);
        }

        // A BASIC from tape takes keys (it waits for its first PIO interrupt).
        if (argc > 3 && !strcmp(argv[3], "basic")) {
            mz800_set_tape_mode(MZ800_TAPE_INSTANT);
            load_tape(0, MZ800_TAPE_INSTANT, "mz800_basic");
            // load_tape ejects at the end; BASIC keeps running.
            static uint8_t before[0x4000];
            memcpy(before, mz800_vram(), sizeof before);
            tap(0x04, 4, 20);           // A
            assert(memcmp(before, mz800_vram(), sizeof before) != 0);
#ifdef MZ800_STATS
            memset(&mz800_stats, 0, sizeof mz800_stats);
            frames(100);
            const mz800_stats_t &st = mz800_stats;
            printf("Idle BASIC per frame: %u instructions, slow reads %u, slow writes %u, "
                   "IN %u, OUT %u, events %u, IRQ checks %u, RETI checks %u, PIT0 sync %u, "
                   "bank changes %u\n", st.instructions / 100, st.slow_read / 100,
                   st.slow_write / 100, st.io_read / 100, st.io_write / 100, st.events / 100,
                   st.irq_checks / 100, st.reti_checks / 100, st.pit0_sync / 100,
                   st.rebuild_map / 100);
            z80_state_t z; z80_get_state(&z);
            printf("CPU: PC=%04X IM%d IFF1=%d\n", z.pc, z.imode, z.iff1);
            if (getenv("MZ800_TIME")) {
                struct timespec t0, t1;
                clock_gettime(CLOCK_MONOTONIC, &t0);
                for (int i = 0; i < 2000; ++i) mz800_run_frame();
                clock_gettime(CLOCK_MONOTONIC, &t1);
                double frame_ns = ((t1.tv_sec - t0.tv_sec) * 1e9 + (t1.tv_nsec - t0.tv_nsec)) / 2000;
                // The same instructions without the board: Z80 core only.
                z80_state_t saved; z80_get_state(&saved);
                clock_gettime(CLOCK_MONOTONIC, &t0);
                uint32_t n = 0;
                for (int i = 0; i < 2000; ++i)
                    for (int c = 0; c < 70886;) { c += z80_run_instruction(); ++n; }
                clock_gettime(CLOCK_MONOTONIC, &t1);
                double core_ns = ((t1.tv_sec - t0.tv_sec) * 1e9 + (t1.tv_nsec - t0.tv_nsec)) / 2000;
                printf("Host: full frame %.0f ns, Z80 core alone %.0f ns (%.0f%%), %u instr/frame\n",
                       frame_ns, core_ns, 100.0 * core_ns / frame_ns, n / 2000);
            }
#endif
            shot("mz800_basic_key");
            puts("BASIC takes keyboard input");

            // 640x200 / 2 colours: 80-column BASIC.
            type_text("\nINIT \"CRT:M3\"\nPRINT \"HELLO 80 COLUMNS\"\n");
            frames(50);
            mz800_gdg_view_t g;
            mz800_gdg_view(&g);
            printf("BASIC INIT \"CRT:M3\": DMD=%02X\n", g.dmd);
            assert(g.dmd == 0x04);
            check_wide("mz800_basic_640");
        }

        // The cassette overlay is composed into the top border rows.
        assert(mz800_tape_insert("/mz800/tapes/test.mzf") == NULL);
        tape_overlay_prepare(&overlay_machine, 0);
        render();
        int white = 0;
        for (int y = 4; y < 17; ++y)
            for (int x = 200; x < 320; ++x) white += fb[y][x] == 0x3f;
        printf("Cassette overlay: %d white pixels\n", white);
        assert(white > 50);
        shot("mz800_overlay");
        mz800_tape_eject();
        tape_overlay_prepare(&overlay_machine, 0);
    }
    puts(tape ? "PASS: MZ-800 IPL (bitmap), MZ-700 monitor (text), MZF through the tape waveform"
              : "PASS: MZ-800 IPL (bitmap), MZ-700 monitor (text)");
    return 0;
}
