// Ondra SPO 186 memory, ports and inputs. Video capture and rendering
// are handled separately in ondra_video.c.
#include "ondra.h"
#include "../../core/machine.h"
#include "../../core/picom8_sections.h"
#include "../../cpu/z80/z80_adapter.h"

#include <string.h>

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
// Melodik uses the default 4 MHz crystal; undo another machine's clock.
#define ONDRA_AUDIO_RESET() \
    do { sn76489_reset(); sn76489_set_clock(0); } while (0)
#define ONDRA_AUDIO_CASSETTE_RESET(level) sn76489_cassette_reset(level)
#define ONDRA_AUDIO_ADVANCE(level, tstates) \
    sn76489_cassette_clock((level), (tstates))
#define ONDRA_AUDIO_SET_SOURCES(tone, cassette) \
    sn76489_set_ondra_sources((tone), (cassette))
#define ONDRA_AUDIO_WRITE(value) sn76489_write(value)
#else
#define ONDRA_AUDIO_RESET() ((void)0)
#define ONDRA_AUDIO_CASSETTE_RESET(level) ((void)(level))
#define ONDRA_AUDIO_ADVANCE(level, tstates) \
    do { (void)(level); (void)(tstates); } while (0)
#define ONDRA_AUDIO_SET_SOURCES(tone, cassette) \
    do { (void)(tone); (void)(cassette); } while (0)
#define ONDRA_AUDIO_WRITE(value) ((void)(value))
#endif

#if defined(PICOM8_ENABLE_TAPE) && PICOM8_ENABLE_TAPE
#include "tape_files.h"
#define ONDRA_TAPE_MOTOR_SET(on) ondra_tape_motor_set(on)
#define ONDRA_TAPE_ADVANCE(tstates) ondra_tape_advance(tstates)
#else
#define ONDRA_TAPE_MOTOR_SET(on) ((void)(on))
#define ONDRA_TAPE_ADVANCE(tstates) ((void)(tstates))
#endif

#define ROM_SOCKET_SIZE 0x2000

static uint8_t input_rows[256];
static const uint8_t *socket_a_data;
static const uint8_t *socket_b_data;
static int socket_a_len;
static int socket_b_len;

static uint8_t port03, port0a, port09;
static uint8_t melodik_stb;
static uint8_t video_enabled;
static uint8_t mp1_enabled;
static uint8_t io_enabled;
static uint8_t selected_8253;
static uint8_t video_rows;
static uint8_t sound_tone;
static uint8_t cassette_out;
static uint8_t cassette_out_pending;
static uint8_t cassette_out_dirty;
static uint8_t tape_in;
static int melodik_busy_cycles;
static uint8_t nmi_pending;

static int valid_rom_size(int len) {
    return len == 0x0800 || len == 0x1000 || len == 0x2000;
}

static uint8_t read_rom(uint16_t addr) {
    const uint8_t *data;
    int len;
    if (addr < ROM_SOCKET_SIZE) {
        data = socket_a_data;
        len = socket_a_len;
    } else {
        data = socket_b_data;
        len = socket_b_len;
        addr -= ROM_SOCKET_SIZE;
    }
    // Všechny podporované EPROM mají velikost mocniny dvou; maska je na
    // RP2040 výrazně levnější než dělení v každém fetchi instrukce.
    return (data && valid_rom_size(len)) ? data[addr & (len - 1)] : 0xFF;
}

static uint8_t PICOM8_Z80_FUNC(bus_mem_read)(uint16_t addr) {
    if (io_enabled && addr >= 0xE000) {
        uint8_t lo = (uint8_t)addr;
        if (lo == 0x0F && melodik_busy_cycles <= 0)
            input_rows[0x0F] |= 0x20;
        uint8_t value = input_rows[lo];
        return tape_in ? (uint8_t)(value | 0x80u)
                       : (uint8_t)(value & (uint8_t)~0x80u);
    }
    if (!mp1_enabled && addr < 0x4000) return read_rom(addr);
    return machine_ram[addr];
}

static void PICOM8_Z80_FUNC(bus_mem_write)(uint16_t addr, uint8_t value) {
    if (io_enabled && addr >= 0xE000) return;
    if (!mp1_enabled && addr < 0x4000) return;
    machine_ram[addr] = value;
}

static uint8_t rol8(uint8_t v) { return (uint8_t)((v << 1) | (v >> 7)); }

static uint8_t PICOM8_Z80_FUNC(bus_io_read)(uint16_t port) {
    // Ondra používá IN A,(C) jako zápis do zvoleného čítače 8253.
    // Na datové sběrnici je ROL8(C); čítač 0 určuje počet videořádků.
    if (selected_8253 == 0) video_rows = rol8((uint8_t)port);
    return 0xFF;
}

static void out_port03(uint8_t value) {
    port03 = value;
    video_enabled = value & 0x01;
    mp1_enabled = (value >> 1) & 1;
    io_enabled = (value >> 2) & 1;
    cassette_out_pending = (value >> 3) & 1;
    cassette_out_dirty = cassette_out_pending != cassette_out;
    ONDRA_AUDIO_SET_SOURCES(sound_tone, cassette_out_pending);
    selected_8253 = (value >> 4) & 3;
}

static void out_port0a(uint8_t value) {
    uint8_t new_stb = (value >> 3) & 1;
    port0a = value;
    sound_tone = (value >> 5) & 7;
    ONDRA_TAPE_MOTOR_SET((value & 0x10u) != 0);
    ONDRA_AUDIO_SET_SOURCES(sound_tone, cassette_out);

    // Melodik/SN76489 data se zapisují na sestupné hraně /STB.
    if (melodik_stb && !new_stb) {
        ONDRA_AUDIO_WRITE(port09);
        input_rows[0x0F] &= (uint8_t)~0x20;
        melodik_busy_cycles = ONDRA_CPU_HZ / 1000;
    }
    melodik_stb = new_stb;
}

static void PICOM8_Z80_FUNC(bus_io_write)(uint16_t port16, uint8_t value) {
    uint8_t port = (uint8_t)port16;
    // Dekodéry jsou nezávislé: jediný OUT může zasáhnout více latchů.
    if ((port & 0x08) == 0) out_port03(value);
    if ((port & 0x01) == 0) out_port0a(value);
    if ((port & 0x02) == 0) port09 = value;
}

static const cpu_bus_t ondra_bus = {
    bus_mem_read, bus_mem_write, bus_io_read, bus_io_write
};

void ondra_bus_reset(int clear_ram) {
    if (clear_ram) memset(machine_ram, 0, MACHINE_RAM_SIZE);
    memset(input_rows, 0xFF, sizeof input_rows);
    port03 = 0;
    port0a = 0xFF;
    port09 = 0xFF;
    melodik_stb = 0;
    video_enabled = 0;
    mp1_enabled = 0;
    io_enabled = 0;
    selected_8253 = 0;
    video_rows = 0;
    sound_tone = 0;
    cassette_out = 0;
    cassette_out_pending = 0;
    cassette_out_dirty = 0;
    tape_in = 1;
    melodik_busy_cycles = 0;
    nmi_pending = 0;
    ONDRA_TAPE_MOTOR_SET(0);
    ONDRA_AUDIO_RESET();
    ONDRA_AUDIO_CASSETTE_RESET(cassette_out);
    cpu_reset();
}

// After every instruction; Z80 overlay SRAM like the bus callbacks.
void PICOM8_Z80_FUNC(ondra_bus_advance)(uint32_t tstates) {
    ONDRA_TAPE_ADVANCE(tstates);
    ONDRA_AUDIO_ADVANCE(cassette_out, tstates);
    if (cassette_out_dirty) {
        cassette_out = cassette_out_pending;
        cassette_out_dirty = 0;
        ONDRA_AUDIO_SET_SOURCES(sound_tone, cassette_out);
    }
    if (melodik_busy_cycles > 0) melodik_busy_cycles -= (int)tstates;
}

void ondra_bus_reset_audio_latch(void) {
    sound_tone = 0;
    cassette_out = 0;
    cassette_out_pending = cassette_out;
    cassette_out_dirty = 0;
    ONDRA_AUDIO_SET_SOURCES(sound_tone, cassette_out);
}

void ondra_bus_init(const uint8_t *rom_a, int len_a,
                    const uint8_t *rom_b, int len_b) {
    socket_a_data = valid_rom_size(len_a) ? rom_a : NULL;
    socket_b_data = valid_rom_size(len_b) ? rom_b : NULL;
    socket_a_len = socket_a_data ? len_a : 0;
    socket_b_len = socket_b_data ? len_b : 0;
    cpu_bind_bus(&ondra_bus);
    ondra_bus_reset(1);
}

uint8_t *ondra_ram(void) { return machine_ram; }

void ondra_bus_get_state(ondra_bus_state_t *state) {
    state->port03 = port03;
    state->port0a = port0a;
    state->port09 = port09;
    state->melodik_stb = melodik_stb;
    state->rows = video_rows;
    state->sound_tone = sound_tone;
    state->cassette_out = cassette_out;
}

void ondra_bus_set_state(const ondra_bus_state_t *state, const uint8_t *rom16k) {
    socket_a_data = rom16k;
    socket_b_data = rom16k + ROM_SOCKET_SIZE;
    socket_a_len = socket_b_len = ROM_SOCKET_SIZE;
    port03 = state->port03;
    port0a = state->port0a;
    port09 = state->port09;
    melodik_stb = state->melodik_stb;
    video_enabled = port03 & 1;
    mp1_enabled = (port03 >> 1) & 1;
    io_enabled = (port03 >> 2) & 1;
    selected_8253 = (port03 >> 4) & 3;
    video_rows = state->rows;
    sound_tone = state->sound_tone;
    cassette_out = cassette_out_pending = state->cassette_out;
    cassette_out_dirty = 0;
    melodik_busy_cycles = nmi_pending = 0;
    tape_in = 1;
    memset(input_rows, 0xFF, sizeof input_rows);
    ONDRA_AUDIO_CASSETTE_RESET(cassette_out);
    ONDRA_AUDIO_SET_SOURCES(sound_tone, cassette_out);
}

void ondra_bus_read_rom(uint32_t offset, uint8_t *data, uint32_t len) {
    for (uint32_t k = 0; k < len; ++k) data[k] = read_rom((uint16_t)(offset + k));
}

const uint8_t *ondra_bus_rom_pointer(void) { return socket_a_data; }
uint8_t  ondra_video_rows(void) { return video_rows; }
// LED1 = port 0Ah bit 0, LED2 = bit 1, both lit at 0 (webulator setLed).
uint8_t  ondra_led_state(void) { return (uint8_t)(~port0a & 3u); }
int      ondra_video_enabled(void) { return video_enabled != 0; }

void ondra_set_key_matrix(const uint8_t rows[10]) {
    memcpy(input_rows, rows, 10);
}

void ondra_set_tape_input(uint8_t level) { tape_in = level ? 1u : 0u; }

void ondra_map_ram(void) {
    // Stejný stav, jako by program poslal OUT do portu 03 s A1=1, A2=0.
    // port03 se musí měnit s ním: snapshot ukládá jen port03 a při
    // obnově z něj mp1/io dopočítá — bez toho by se po nahrání BIN a
    // uložení pozice vrátila přes RAM zpátky ROM.
    port03 = (uint8_t)((port03 | 0x02u) & (uint8_t)~0x04u);
    mp1_enabled = 1;
    io_enabled = 0;
}

void ondra_write_ram(uint16_t addr, const uint8_t *data, uint16_t len) {
    if (!data || (uint32_t)addr + (uint32_t)len > 0x10000u) return;
    memcpy(&machine_ram[addr], data, len);
}

void ondra_jump(uint16_t addr) {
    z80_state_t state;
    z80_get_state(&state);
    state.pc = addr;
    state.halted = 0;
    z80_set_state(&state);
}

void ondra_request_nmi(void) { nmi_pending = 1; }

int ondra_take_nmi(void) {
    int pending = nmi_pending;
    nmi_pending = 0;
    return pending;
}
