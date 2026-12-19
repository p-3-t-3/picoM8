#include "../../src/machines/sapi1/sapi1.h"
#include "../../src/cpu/i8080/i8080.h"
#include "../../src/platform/usb_keyboard_input.h"
#include "../../src/platform/hid_keys.h"
#include "../../src/platform/vga_color.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The machine and renderer are real; only platform-owned menus are absent. */
const machine_menu_t sapi1_menu = {0};
int sapi1_menu_prepare(void) { return 1; }
const char *sapi1_storage_tape_name(void) { return "fixture.s1t"; }

static void configure(unsigned preset) {
    sapi1_config_t c;
    sapi1_config_preset(&c, preset);
    sapi1_rom_image_t images[5] = {{0}};
    for (unsigned i = 0; i < 5; ++i) {
        if (c.rom[i].source == SAPI1_ROM_BASIC) images[i].data = sapi1_basic_rom;
        if (c.rom[i].source == SAPI1_ROM_MIKOS) images[i].data = sapi1_mikos_rom;
        if (c.rom[i].source == SAPI1_ROM_BASIC_1K) images[i].data = sapi1_basic_1k_rom;
        if (images[i].data) images[i].size = 4096;
    }
    assert(sapi1_commit(&c, images));
    sapi1_bus_boot();
}

static void advance(uint64_t cycles) {
    uint64_t target = sapi1->cycles + cycles;
    while (sapi1->cycles < target) sapi1_step();
}

static void screen(char *text) {
    unsigned p = 0;
    for (unsigned row = 0; row < 24; ++row) {
        for (unsigned col = 0; col < 40; ++col) {
            unsigned c = machine_ram[0x3800 + row * 64 + col] & 63;
            text[p++] = (char)(c < 32 ? c + 64 : c);
        }
        text[p++] = '\n';
    }
    text[p] = 0;
}

static void expect_screen(const char *needle) {
    char text[985];
    screen(text);
    if (!strstr(text, needle)) { fprintf(stderr, "Missing %s:\n%s", needle, text); abort(); }
}

static void type(const char *text) {
    while (*text) {
        assert(sapi1_key((unsigned char)*text, 1));
        advance(100000);
        assert(sapi1_key((unsigned char)*text++, 0));
        advance(100000);
    }
}

static int file_reader(void *ctx, uint32_t offset, uint8_t *data, size_t size) {
    FILE *f = ctx;
    return fseek(f, (long)offset, SEEK_SET) == 0 && fread(data, 1, size, f) == size;
}

static FILE *mount(const char *reference, const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/tapes/%s", reference, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof path, "%s/tape/%s", reference, name);
        f = fopen(path, "rb");
    }
    assert(f);
    assert(fseek(f, 0, SEEK_END) == 0);
    long size = ftell(f);
    assert(size > 0 && sapi1_tape_attach(file_reader, f, (uint32_t)size));
    return f;
}

static void configurations(void) {
    sapi1_config_t c;
    char error[96];
    for (unsigned i = 0; i < SAPI1_PRESET_COUNT; ++i) {
        sapi1_config_preset(&c, i);
        assert(sapi1_config_validate(&c, error, sizeof error));
        uint8_t data[sizeof c + 64];
        size_t n = sapi1_config_encode(&c, data, sizeof data);
        sapi1_config_t decoded = c;
        assert(n && sapi1_config_decode(&decoded, data, n));
        assert(!memcmp(&decoded, &c, sizeof c));
        for (size_t cut = 0; cut < n; ++cut) {
            assert(!sapi1_config_decode(&decoded, data, cut));
            assert(!memcmp(&decoded, &c, sizeof c));
        }
        data[n - 1] ^= 0x80;
        assert(!sapi1_config_decode(&decoded, data, n));
        assert(!memcmp(&decoded, &c, sizeof c));
    }
    c.slots[7] = SAPI1_JPR;
    assert(!sapi1_config_validate(&c, error, sizeof error));
    sapi1_config_preset(&c, SAPI1_ZPS1);
    c.slots[5] = SAPI1_REM_B;
    assert(!sapi1_config_validate(&c, error, sizeof error)); /* Both E rows at 0000. */
    c.rem[1].enabled[0] = 0;
    assert(sapi1_config_validate(&c, error, sizeof error));
    c.rem[1].ram_window = 2;
    assert(!sapi1_config_validate(&c, error, sizeof error));
    c.rem[1].ram_window = 3;
    c.slots[6] = c.slots[1]; c.slots[1] = 0;
    assert(sapi1_config_validate(&c, error, sizeof error)); /* Boards can move. */
    c.slots[0] = 0;
    assert(!sapi1_config_validate(&c, error, sizeof error));
}

static void interrupts(void) {
    configure(SAPI1_MINIMAL);
    machine_ram[0x2000] = 0xfb; /* EI */
    machine_ram[0x2001] = 0x00; /* NOP must execute before INTA. */
    machine_ram[0x2002] = 0x76;
    i8080_state_t cpu;
    i8080_get_state(&cpu); cpu.pc = 0x2000; cpu.sp = 0x2200;
    i8080_set_state(&cpu);
    sapi1->external_irq = 1;
    sapi1_step();
    assert(!sapi1->irq_disabled);
    i8080_get_state(&cpu); assert(cpu.pc == 0x2001 && cpu.ei_delay == 1);
    sapi1_step();
    i8080_get_state(&cpu); assert(cpu.pc == 0x2002);
    assert(!sapi1->irq_disabled);
    assert(sapi1_step() == 11);
    i8080_get_state(&cpu); assert(cpu.pc == 0x38 && !cpu.inte);
    assert(sapi1->irq_disabled && machine_ram[0x21fe] == 2 && machine_ram[0x21ff] == 0x20);
    assert(sapi1_irq_ack() < 0);
    sapi1_mem_write(0x3000, 0x0f); /* Current priority 0, comparison enabled. */
    assert(sapi1_irq_ack() < 0);
    sapi1->external_irq = 0x12;
    assert(sapi1_irq_ack() == 0xdf); /* Highest request level 4 -> RST 3. */
    sapi1_mem_write(0x3000, 0);
    sapi1->external_irq = 0;
    assert(sapi1_irq_ack() < 0);
    /* HALT wakes through the same accepted interrupt path. */
    cpu.pc = 0x2002; cpu.inte = 1; cpu.ei_delay = 0;
    cpu.pending_irq_vector = -1; cpu.halted = 0;
    i8080_set_state(&cpu);
    sapi1_step(); i8080_get_state(&cpu); assert(cpu.halted);
    sapi1->external_irq = 1;
    sapi1_step(); i8080_get_state(&cpu); assert(!cpu.halted && cpu.pc == 0x38);
}

static void keyboard_and_uart(void) {
    configure(SAPI1_ZPS1);
    usb_keyboard_input_init();
    uint8_t keys[6] = {0x1e}; /* Shift+1 -> ! -> actual ANK SHIFT+1. */
    usb_keyboard_input_set_report(2, keys);
    sapi1_keyboard_update();
    sapi1_mem_write(0x2400, 0xef);
    assert((sapi1_mem_read(0x2400) & 9) == 0);
    keys[0] = HID_F7; /* F7 = INT+T, not a CPU interrupt. */
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    assert(sapi1_mem_read(0x2800) == 0x3f && sapi1_irq_ack() < 0);
    sapi1->config.keyboard_consul = 1;
    keys[0] = 4;
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    assert(sapi1_mem_read(0x2400) == 0);
    assert(sapi1_mem_read(0x2800) == (uint8_t)~'A');
    sapi1_mem_write(0x2700, 3); assert(sapi1_mem_read(0x2700) == 1);
    sapi1_mem_write(0x2700, 2); assert(sapi1_mem_read(0x2400) == 1);
    sapi1_keyboard_update(); assert(sapi1_mem_read(0x2400) == 1); /* No held-key duplicates. */
    sapi1_io_write(0x11, 0x0f); /* 8N2. */
    assert(sapi1_char_cycles() == 18333);
    sapi1_io_write(0x10, 0x50); /* Cassette + TX interrupt. */
    assert(sapi1_io_read(0x11) == 0x7f && sapi1_irq_ack() == 0xff);
    sapi1_io_write(0x12, 0xa5); assert(sapi1_io_read(0x11) == 0x3f);
    advance(18340); assert(sapi1_io_read(0x11) == 0x7f);
    assert(sapi1_io_read(0x14) == 0xff);
}

static void ank1_buttons(void) {
    configure(SAPI1_ZPS1);
    uint8_t keys[6] = {0};
    static const uint8_t buttons[] = {HID_F5, HID_F6, HID_F7};
    static const uint8_t inputs[] = {0x7f, 0xbf, 0x3f};
    for (unsigned i = 0; i < 3; ++i) {
        keys[0] = buttons[i];
        usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
        assert(sapi1_mem_read(0x2800) == inputs[i] && sapi1_irq_ack() < 0);
        usb_keyboard_input_clear_report(); sapi1_keyboard_update();
        assert(sapi1_mem_read(0x2800) == 0xff);
    }
    keys[0] = HID_F5; keys[1] = HID_F6;
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    assert(sapi1_mem_read(0x2800) == 0x3f);
    keys[1] = 0;
    for (unsigned key = 0x3a; key < HID_F5; ++key) {
        keys[0] = (uint8_t)key;
        usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
        assert(sapi1_mem_read(0x2800) == 0xff); /* F1-F4 have no auxiliary mapping. */
    }
    machine_ram[0x47aa] = 0x56;
    advance(10000);
    keys[0] = HID_F8;
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    i8080_state_t cpu; i8080_get_state(&cpu);
    assert(cpu.pc == 0 && !cpu.cycles && !sapi1->cycles);
    assert(machine_ram[0x47aa] == 0x56 && sapi1->rom[1].data == sapi1_basic_rom);
    advance(10000);
    uint64_t cycles = sapi1->cycles;
    sapi1_keyboard_update(); assert(sapi1->cycles == cycles); /* A held RES does not repeat. */
    usb_keyboard_input_clear_report(); sapi1_keyboard_update();
    assert(sapi1->cycles == cycles);
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    assert(!sapi1->cycles && machine_ram[0x47aa] == 0x56);

    sapi1->config.keyboard_consul = 1;
    advance(10000); cycles = sapi1->cycles;
    keys[0] = HID_F5; keys[1] = HID_F6; keys[2] = HID_F7; keys[3] = HID_F8;
    usb_keyboard_input_set_report(0, keys); sapi1_keyboard_update();
    assert(!sapi1->auxiliary && sapi1->cycles == cycles); /* ANK buttons do not affect Consul. */
    usb_keyboard_input_clear_report(); sapi1_keyboard_update();
}

static void boot_and_basic(void) {
    configure(SAPI1_ZPS1);
    advance(4000000);
    expect_screen("MIKRO BASIC"); expect_screen("READY");
    {
        /* ANK-1 LEDs: dark while BASIC idles (after the latch's power-on
         * 0xFF and the three-frame afterglow), SHIFT lit while held. */
        extern const machine_iface_t sapi1_machine;
        unsigned lit = 0, held = 0;
        for (int f = 0; f < 200; ++f) {
            advance(SAPI1_CPU_HZ / 50);
            uint8_t b = sapi1_machine.led_state();
            if (f >= 3) lit |= b;
        }
        assert(!lit);
        assert(sapi1_key('!', 1));
        for (int f = 0; f < 20; ++f) {
            advance(SAPI1_CPU_HZ / 50);
            held += sapi1_machine.led_state() & 1u;
        }
        assert(sapi1_key('!', 0)); advance(200000);
        assert(held == 20);
        type("\b");
    }
    type("PRINT 6*7\r"); expect_screen("42");
    type("10 PRINT 99\b\b43\rRUN\r"); expect_screen("43");
    machine_ram[0x47aa] = 0x56;
    sapi1_bus_reset(0); assert(machine_ram[0x47aa] == 0x56);
    advance(4000000); expect_screen("READY");
    configure(SAPI1_MINIMAL); advance(4000000);
    expect_screen("READY"); type("PRINT 42\r"); expect_screen("42");
    configure(SAPI1_ZPS2); advance(4000000); expect_screen("MIKOS-1 V4.0H");
    sapi1_mem_write(0xffff, 0x98); assert(sapi1_mem_read(0xffff) == 0x98);
    assert(sapi1_mem_read(0x3400) == 0xff);
}

static void expansion_boards(void) {
    configure(SAPI1_ZPS1);
    sapi1_config_t c = sapi1->config;
    c.slots[5] = SAPI1_REM_B;
    c.rem[1].eprom_2716 = 1;
    c.rem[1].enabled[0] = c.rem[1].enabled[1] = 1;
    c.rem[1].window[0] = 4; c.rem[1].window[1] = 5;
    c.rom[3].source = SAPI1_ROM_BASIC; c.rom[4].source = SAPI1_ROM_MIKOS;
    sapi1_rom_image_t images[5] = {{0}};
    images[1] = (sapi1_rom_image_t){sapi1_basic_rom, 4096, 0};
    images[3] = images[1]; images[4] = (sapi1_rom_image_t){sapi1_mikos_rom, 4096, 0};
    assert(sapi1_commit(&c, images)); sapi1_bus_boot();
    sapi1_mem_write(0x6000, 0x23); assert(sapi1_mem_read(0x6000) == 0x23);
    assert(sapi1_mem_read(0x6800) == 0xff);
    assert(sapi1_mem_read(0x8000) == sapi1_basic_rom[0]);
    assert(sapi1_mem_read(0xa000) == sapi1_mikos_rom[0]);
    assert(sapi1_mem_read(0x9000) == 0xff && sapi1_mem_read(0xb000) == 0xff);
    sapi1_mem_write(0x8000, 0x42); assert(sapi1_mem_read(0x8000) == sapi1_basic_rom[0]);
    static const unsigned window_kb[] = {40, 32, 48, 16};
    for (unsigned jumper = 0; jumper < 4; ++jumper) {
        sapi1_config_preset(&c, SAPI1_ZPS2); c.ram_jumpers = (uint8_t)jumper;
        memset(images, 0, sizeof images);
        images[1] = (sapi1_rom_image_t){sapi1_mikos_rom, 4096, 0};
        assert(sapi1_commit(&c, images)); sapi1_bus_boot();
        unsigned end = 0x4000 + window_kb[jumper] * 1024;
        sapi1_mem_write((uint16_t)(end - 1), 0x67);
        assert(sapi1_mem_read((uint16_t)(end - 1)) == 0x67);
        if (end < 65536) assert(sapi1_mem_read((uint16_t)end) == 0xff);
    }
}

static void consul_firmware(const char *reference) {
    for (unsigned variant = 0; variant < 2; ++variant) {
        char path[1024];
        snprintf(path, sizeof path, "%s/eprom/monitor-v5.0%c-mikos-v5.0.bin", reference, 'e' + variant);
        FILE *f = fopen(path, "rb"); assert(f);
        uint8_t *rom = malloc(8192); assert(rom); memset(rom, 0xff, 8192);
        assert(fread(rom, 1, 5120, f) == 5120); fclose(f);
        sapi1_config_t c; sapi1_config_preset(&c, SAPI1_ZPS2);
        c.keyboard_consul = 1; c.rom[1].source = SAPI1_ROM_SD;
        strcpy(c.rom[1].path, "/sapi1/roms/v5.rom");
        sapi1_rom_image_t images[5] = {{0}};
        images[1] = (sapi1_rom_image_t){rom, 8192, 1};
        assert(sapi1_commit(&c, images)); sapi1_bus_boot(); advance(4000000);
        expect_screen("MONITOR V5.0");
        const char *command = "D9\x7f" "4000 4007\r";
        while (*command) { sapi1_consul_char((uint8_t)*command++); advance(200000); }
        advance(4000000);
        char expected[32];
        snprintf(expected, sizeof expected, "4000 %02X %02X %02X %02X",
                 machine_ram[0x4000], machine_ram[0x4001], machine_ram[0x4002], machine_ram[0x4003]);
        expect_screen(expected);
    }
}

static void cassette_progress(void) {
    configure(SAPI1_ZPS2);
    for (unsigned variant = 0; variant < 5; ++variant) {
        uint8_t image[300] = {
            'B', 'S', '1', 'T', 'A', 'P', 'E', '!', 1, 0, 8, 0, 13, 10, 26, 10,
            1, 0x13, 1
        };
        uint8_t *block = image + 19;
        block[0] = block[1] = block[2] = 0x10;
        block[3] = variant == 2 ? 0x42 : 0x04;
        block[272] = block[3] + (variant == 1);
        block[273] = 0x10; block[274] = variant == 3 ? 1 : 0;
        unsigned size = 294;
        if (variant == 4) {
            // A later data record must still be played, even after a MIKOS EOF.
            const uint8_t extra[] = {1, 3, 0, 7, 8, 9};
            memcpy(image + size, extra, sizeof extra); size += sizeof extra;
        }
        FILE *f = tmpfile(); assert(f);
        assert(fwrite(image, 1, size, f) == size && fflush(f) == 0);
        assert(sapi1_tape_attach(file_reader, f, size));
        assert(sapi1_tape_progress_percent() == 0);
        sapi1->dsm_control = 0x38;
        sapi1_tape_advance(6u * SAPI1_CPU_HZ);
        for (unsigned i = 0; i < 272; ++i) assert(sapi1_tape_byte() == block[i]);
        assert(sapi1_tape_progress_percent() < 100); // Checksum still unread.
        assert(sapi1_tape_byte() == block[272]);
        assert((sapi1_tape_progress_percent() == 100) == (variant == 0));
        assert(sapi1->tape.remaining == 2); // Progress never consumes transport data.
        assert(sapi1_tape_byte() == block[273] && sapi1_tape_byte() == block[274]);
        if (variant == 4) {
            assert(sapi1_tape_progress_percent() < 100);
            for (int value = 7; value <= 9; ++value) assert(sapi1_tape_byte() == value);
        }
        assert(sapi1_tape_progress_percent() == 100);
        sapi1_tape_rewind(); assert(sapi1_tape_progress_percent() == 0);
        sapi1_tape_eject(); fclose(f);
    }
}

static void cassette(const char *reference) {
    configure(SAPI1_ZPS1); advance(4000000);
    FILE *f = mount(reference, "sapi-hadej-microbasic2k.s1t");
    uint32_t old_offset = sapi1->tape.offset;
    FILE *bad = tmpfile(); assert(bad); fputs("invalid", bad);
    assert(!sapi1_tape_attach(file_reader, bad, 7));
    assert(sapi1->tape.ctx == f && sapi1->tape.offset == old_offset); fclose(bad);
    type("LOAD\r"); advance(100000000);
    expect_screen("HADAJ");
    assert(!(sapi1->dsm_control & 0x20) && !sapi1->tape.failed);
    type("RUN\r"); advance(4000000); expect_screen("TVUJ TIP");
    sapi1_tape_eject(); fclose(f);
    configure(SAPI1_ZPS2); advance(4000000);
    f = mount(reference, "basic-v4.01.s1t");
    type("KL\rY"); advance(180000000);
    assert(!(sapi1->dsm_control & 0x20));
    if (sapi1_tape_progress_percent() != 100)
        fprintf(stderr, "BASIC tape complete at %d%%: offset %u/%u, record bytes left %u\n",
                sapi1_tape_progress_percent(), (unsigned)sapi1->tape.offset,
                (unsigned)sapi1->tape.size, (unsigned)sapi1->tape.remaining);
    assert(sapi1_tape_progress_percent() == 100);
    type("G4400\r"); advance(4000000); expect_screen("BASIC - EX");
    type("PRINT 6*7\r"); expect_screen("42");
    sapi1_tape_eject(); fclose(f);
}

static void render_boot(void) {
    configure(SAPI1_ZPS1); advance(4000000); type("PRINT 6*7\r");
    assert(video_init(&sapi1_video_source));
    uint8_t *frame = malloc(320 * 256), *snapshot = malloc(sapi1_video_source.snapshot_size);
    assert(frame && snapshot);
    sapi1_video_source.capture(snapshot);
    sapi1_video_source.render(snapshot, frame, 320);
    unsigned lit = 0;
    for (unsigned y = 0; y < 256; ++y) for (unsigned x = 0; x < 320; ++x) {
        uint8_t v = frame[y * 320 + x];
        if (x < 40 || x >= 280 || y < 8 || y >= 248) assert(!v);
        if (v) ++lit;
    }
    assert(lit > 100);
    FILE *f = fopen(".sapi1-test/boot.pgm", "wb"); assert(f);
    fprintf(f, "P5\n320 256\n255\n");
    for (unsigned i = 0; i < 320 * 256; ++i) fputc(frame[i] ? 255 : 0, f);
    fclose(f);
    f = fopen(".sapi1-test/boot.ppm", "wb"); assert(f);
    fprintf(f, "P6\n320 256\n255\n");
    for (unsigned i = 0; i < 320 * 256; ++i) {
        unsigned v = frame[i];
        fputc(((v >> VGA_R_SHIFT) & VGA_CHAN_MAX(VGA_R_BITS)) * 255 / VGA_CHAN_MAX(VGA_R_BITS), f);
        fputc(((v >> VGA_G_SHIFT) & VGA_CHAN_MAX(VGA_G_BITS)) * 255 / VGA_CHAN_MAX(VGA_G_BITS), f);
        fputc(((v >> VGA_B_SHIFT) & VGA_CHAN_MAX(VGA_B_BITS)) * 255 / VGA_CHAN_MAX(VGA_B_BITS), f);
    }
    fclose(f); free(snapshot); free(frame);
}

int main(int argc, char **argv) {
    configurations(); interrupts(); keyboard_and_uart(); ank1_buttons(); boot_and_basic(); expansion_boards();
    cassette_progress();
    if (argc > 1) { cassette(argv[1]); consul_firmware(argv[1]); }
    else puts("Historical cassette flows skipped: supply the webulator directory");
    render_boot();
    puts("SAPI-1: configuration, interrupts, keyboards, ANK-1 LEDs, UART, BASIC, cassette and renderer passed");
    return 0;
}
