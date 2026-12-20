// i8080_core.c - Intel 8080 core ported from ../pmd85/src/intel8080.js.
#include "i8080.h"
#include "../../core/hot_sections.h"
#include "../../platform/emulation_profile.h"

// Inline small helpers into the SRAM-resident CPU routines. The SDK hot
// function annotation deliberately prevents inlining and belongs on entry points.
#define I8080_INLINE static inline __attribute__((always_inline))

// Instrumented bus helpers must be shared: expanding their timing hooks into
// every opcode consumes the heap needed by PMD video snapshots and SD ROMs.
// Normal builds keep the original inline memory-access path.
#if PICOM8_PROFILE_8080
#define I8080_BUS_HELPER(type, name) static type PICOM8_I8080_FUNC(name)
#else
#define I8080_BUS_HELPER(type, name) I8080_INLINE type name
#endif

static uint8_t (*mem_read_cb)(uint16_t addr);
static void    (*mem_write_cb)(uint16_t addr, uint8_t value);
static uint8_t (*io_read_cb)(uint16_t port);
static void    (*io_write_cb)(uint16_t port, uint8_t value);

// Register encoding follows the instruction fields: B,C,D,E,H,L,(HL),A.
static uint8_t registers[8];
#define REG_B registers[0]
#define REG_C registers[1]
#define REG_D registers[2]
#define REG_E registers[3]
#define REG_H registers[4]
#define REG_L registers[5]
#define REG_A registers[7]
static uint16_t sp, pc;
enum { F_C = 0x01, F_P = 0x04, F_A = 0x10, F_Z = 0x40, F_S = 0x80 };
static uint8_t flags = 0x02u;
static uint8_t inte, halted;
static uint8_t ei_delay;
static int (*interrupt_ack_cb)(void);
static int pending_irq_vector;
static uint64_t total_cycles;
// Optional per-instruction T-state adjustment (i8080_set_cycle_adjust).
static const uint8_t *cycle_adjust;

static const uint8_t PICOM8_I8080_DATA i8080_cycles[256] = {
     4,10, 7, 5, 5, 5, 7, 4,  4,10, 7, 5, 5, 5, 7, 4,
     4,10, 7, 5, 5, 5, 7, 4,  4,10, 7, 5, 5, 5, 7, 4,
     4,10,16, 5, 5, 5, 7, 4,  4,10,16, 5, 5, 5, 7, 4,
     4,10,13, 5,10,10,10, 4,  4,10,13, 5, 5, 5, 7, 4,
     5, 5, 5, 5, 5, 5, 7, 5,  5, 5, 5, 5, 5, 5, 7, 5,
     5, 5, 5, 5, 5, 5, 7, 5,  5, 5, 5, 5, 5, 5, 7, 5,
     5, 5, 5, 5, 5, 5, 7, 5,  5, 5, 5, 5, 5, 5, 7, 5,
     7, 7, 7, 7, 7, 7, 7, 7,  5, 5, 5, 5, 5, 5, 7, 5,
     4, 4, 4, 4, 4, 4, 7, 4,  4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4,  4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4,  4, 4, 4, 4, 4, 4, 7, 4,
     4, 4, 4, 4, 4, 4, 7, 4,  4, 4, 4, 4, 4, 4, 7, 4,
     5,10,10,10,11,11, 7,11,  5,10,10,10,11,17, 7,11,
     5,10,10,10,11,11, 7,11,  5,10,10,10,11,17, 7,11,
     5,10,10,18,11,11, 7,11,  5, 5,10, 5,11,17, 7,11,
     5,10,10, 4,11,11, 7,11,  5, 5,10, 4,11,17, 7,11
};

I8080_BUS_HELPER(uint8_t, rd)(uint16_t addr) {
    emuprof_phase(EMUPROF_BUS);
    uint8_t value = mem_read_cb ? mem_read_cb(addr) : 0xffu;
    emuprof_phase(EMUPROF_CPU);
    return value;
}

I8080_BUS_HELPER(void, wr)(uint16_t addr, uint8_t value) {
    emuprof_phase(EMUPROF_BUS);
    if (mem_write_cb) mem_write_cb(addr, value);
    emuprof_phase(EMUPROF_CPU);
}

I8080_BUS_HELPER(uint8_t, io_rd)(uint8_t port) {
    emuprof_phase(EMUPROF_BUS);
    uint8_t value = io_read_cb ? io_read_cb(port) : 0xffu;
    emuprof_phase(EMUPROF_CPU);
    return value;
}

I8080_BUS_HELPER(void, io_wr)(uint8_t port, uint8_t value) {
    emuprof_phase(EMUPROF_BUS);
    if (io_write_cb) io_write_cb(port, value);
    emuprof_phase(EMUPROF_CPU);
}

I8080_INLINE uint16_t rd16(uint16_t addr) {
    return (uint16_t)(rd(addr) | ((uint16_t)rd((uint16_t)(addr + 1u)) << 8));
}

I8080_INLINE void wr16(uint16_t addr, uint16_t value) {
    wr(addr, (uint8_t)value);
    wr((uint16_t)(addr + 1u), (uint8_t)(value >> 8));
}

I8080_INLINE uint8_t fetch(void) {
    uint8_t value = rd(pc);
    pc = (uint16_t)(pc + 1u);
    return value;
}

I8080_INLINE uint16_t fetch16(void) {
    uint8_t lo = fetch();
    uint8_t hi = fetch();
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

I8080_INLINE void push(uint16_t value) {
    sp = (uint16_t)(sp - 2u);
    wr16(sp, value);
}

I8080_INLINE uint16_t pop(void) {
    uint16_t value = rd16(sp);
    sp = (uint16_t)(sp + 2u);
    return value;
}

// Sign, zero, parity and the fixed flag bit for every 8-bit result.
static const uint8_t PICOM8_I8080_DATA szp_flags[256] = {
    0x46, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06,
    0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02,
    0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02,
    0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06,
    0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02,
    0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06,
    0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06,
    0x02, 0x06, 0x06, 0x02, 0x06, 0x02, 0x02, 0x06, 0x06, 0x02, 0x02, 0x06, 0x02, 0x06, 0x06, 0x02,
    0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82,
    0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86,
    0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86,
    0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82,
    0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86,
    0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82,
    0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82,
    0x86, 0x82, 0x82, 0x86, 0x82, 0x86, 0x86, 0x82, 0x82, 0x86, 0x86, 0x82, 0x86, 0x82, 0x82, 0x86,
};

I8080_INLINE uint8_t get_f(void) { return flags; }

I8080_INLINE void set_f(uint8_t value) { flags = (value & 0xd5u) | 0x02u; }

I8080_INLINE uint16_t get_bc(void) { return (uint16_t)(((uint16_t)REG_B << 8) | REG_C); }
I8080_INLINE uint16_t get_de(void) { return (uint16_t)(((uint16_t)REG_D << 8) | REG_E); }
I8080_INLINE uint16_t get_hl(void) { return (uint16_t)(((uint16_t)REG_H << 8) | REG_L); }

I8080_INLINE void set_bc(uint16_t value) { REG_B = (uint8_t)(value >> 8); REG_C = (uint8_t)value; }
I8080_INLINE void set_de(uint16_t value) { REG_D = (uint8_t)(value >> 8); REG_E = (uint8_t)value; }
I8080_INLINE void set_hl(uint16_t value) { REG_H = (uint8_t)(value >> 8); REG_L = (uint8_t)value; }

I8080_INLINE uint8_t get_reg(unsigned reg) {
    return reg == 6 ? rd(get_hl()) : registers[reg];
}

I8080_INLINE void set_reg(unsigned reg, uint8_t value) {
    if (reg == 6) wr(get_hl(), value);
    else registers[reg] = value;
}

I8080_INLINE void add8(uint8_t value, uint8_t carry_in) {
    uint16_t result = (uint16_t)REG_A + value + carry_in;
    uint8_t aux = ((REG_A & 0x0fu) + (value & 0x0fu) + carry_in) > 0x0fu ? F_A : 0;
    REG_A = (uint8_t)result;
    flags = szp_flags[REG_A] | aux | (result > 0xffu ? F_C : 0);
}

I8080_INLINE void sub8(uint8_t value, uint8_t borrow) {
    uint8_t carry_in = borrow ? 0u : 1u;
    uint8_t complement = (uint8_t)~value;
    uint16_t result = (uint16_t)REG_A + complement + carry_in;
    uint8_t aux = ((REG_A & 0x0fu) + (complement & 0x0fu) + carry_in) > 0x0fu ? F_A : 0;
    REG_A = (uint8_t)result;
    flags = szp_flags[REG_A] | aux | (result > 0xffu ? 0 : F_C);
}

I8080_INLINE void cmp8(uint8_t value) {
    uint8_t complement = (uint8_t)~value;
    uint16_t result = (uint16_t)REG_A + complement + 1u;
    uint8_t aux = ((REG_A & 0x0fu) + (complement & 0x0fu) + 1u) > 0x0fu ? F_A : 0;
    flags = szp_flags[(uint8_t)result] | aux | (result > 0xffu ? 0 : F_C);
}

I8080_INLINE void ana8(uint8_t value) {
    uint8_t aux = ((REG_A | value) & 0x08u) << 1;
    REG_A &= value;
    flags = szp_flags[REG_A] | aux;
}

I8080_INLINE void xra8(uint8_t value) { REG_A ^= value; flags = szp_flags[REG_A]; }
I8080_INLINE void ora8(uint8_t value) { REG_A |= value; flags = szp_flags[REG_A]; }

I8080_INLINE uint8_t inr8(uint8_t value) {
    uint8_t result = (uint8_t)(value + 1u);
    flags = szp_flags[result] | (flags & F_C) | ((value & 0x0fu) == 0x0fu ? F_A : 0);
    return result;
}

I8080_INLINE uint8_t dcr8(uint8_t value) {
    uint8_t result = (uint8_t)(value - 1u);
    flags = szp_flags[result] | (flags & F_C) | ((value & 0x0fu) != 0 ? F_A : 0);
    return result;
}

I8080_INLINE void dad(uint16_t value) {
    uint32_t result = (uint32_t)get_hl() + value;
    flags = (flags & ~F_C) | (result > 0xffffu ? F_C : 0);
    set_hl((uint16_t)result);
}

I8080_INLINE void daa(void) {
    uint8_t old_a = REG_A, add = 0, cy = flags & F_C;
    if ((flags & F_A) || (old_a & 0x0fu) > 9u) add |= 0x06u;
    if (cy || (old_a >> 4) > 9u ||
        (((old_a >> 4) == 9u) && ((old_a & 0x0fu) > 9u))) {
        add |= 0x60u;
        cy = F_C;
    }
    REG_A = (uint8_t)(old_a + add);
    flags = szp_flags[REG_A] | cy |
        (((old_a & 0x0fu) + (add & 0x0fu)) > 0x0fu ? F_A : 0);
}

I8080_INLINE int add_cycles(int value) {
    total_cycles += (uint64_t)value;
    return value;
}

void i8080_reset(void) {
    REG_A = REG_B = REG_C = REG_D = REG_E = REG_H = REG_L = 0;
    sp = 0xffffu;
    pc = 0x0000u;
    flags = 0x02u;
    inte = 0;
    ei_delay = 0;
    halted = 0;
    pending_irq_vector = -1;
    total_cycles = 0;
}

void i8080_init(uint8_t (*mr)(uint16_t),
                void    (*mw)(uint16_t, uint8_t),
                uint8_t (*ir)(uint16_t),
                void    (*iw)(uint16_t, uint8_t)) {
    mem_read_cb = mr;
    mem_write_cb = mw;
    io_read_cb = ir;
    io_write_cb = iw;
    interrupt_ack_cb = 0;
    cycle_adjust = 0;
    i8080_reset();
}

int PICOM8_I8080_FUNC(i8080_step)(void) {
    if (inte && !ei_delay && pending_irq_vector < 0 && interrupt_ack_cb) {
        emuprof_phase(EMUPROF_BUS);
        int opcode = interrupt_ack_cb();
        emuprof_phase(EMUPROF_CPU);
        if (opcode >= 0 && (opcode & 0xc7) == 0xc7)
            pending_irq_vector = opcode & 0x38;
    }
    if (inte && !ei_delay && pending_irq_vector >= 0) {
        uint16_t vector = (uint16_t)pending_irq_vector;
        inte = 0;
        halted = 0;
        pending_irq_vector = -1;
        push(pc);
        pc = vector;
        return add_cycles(11);
    }

    if (halted)
        return add_cycles(4);

    uint8_t op = fetch();
    int extra = 0;

    // Decode complete opcode families before the remaining instruction switch.
    // Register and immediate ALU forms share one implementation.
    if (op >= 0x40u && op < 0x80u) {
        if (op == 0x76u) halted = 1;
        else set_reg((op >> 3) & 7u, get_reg(op & 7u));
        goto instruction_done;
    }
    if ((op >= 0x80u && op < 0xc0u) || (op & 0xc7u) == 0xc6u) {
        uint8_t value = (op & 0x40u) ? fetch() : get_reg(op & 7u);
        switch ((op >> 3) & 7u) {
        case 0: add8(value, 0); break;
        case 1: add8(value, flags & F_C); break;
        case 2: sub8(value, 0); break;
        case 3: sub8(value, flags & F_C); break;
        case 4: ana8(value); break;
        case 5: xra8(value); break;
        case 6: ora8(value); break;
        default: cmp8(value); break;
        }
        goto instruction_done;
    }

    switch (op) {
    case 0x00: case 0x08: case 0x10: case 0x18:
    case 0x20: case 0x28: case 0x30: case 0x38:
        break;

    case 0x01: set_bc(fetch16()); break;
    case 0x11: set_de(fetch16()); break;
    case 0x21: set_hl(fetch16()); break;
    case 0x31: sp = fetch16(); break;

    case 0x02: wr(get_bc(), REG_A); break;
    case 0x12: wr(get_de(), REG_A); break;
    case 0x0a: REG_A = rd(get_bc()); break;
    case 0x1a: REG_A = rd(get_de()); break;
    case 0x22: { uint16_t addr = fetch16(); wr16(addr, get_hl()); break; }
    case 0x2a: { uint16_t addr = fetch16(); set_hl(rd16(addr)); break; }
    case 0x32: { uint16_t addr = fetch16(); wr(addr, REG_A); break; }
    case 0x3a: { uint16_t addr = fetch16(); REG_A = rd(addr); break; }

    case 0x06: REG_B = fetch(); break;
    case 0x0e: REG_C = fetch(); break;
    case 0x16: REG_D = fetch(); break;
    case 0x1e: REG_E = fetch(); break;
    case 0x26: REG_H = fetch(); break;
    case 0x2e: REG_L = fetch(); break;
    case 0x36: wr(get_hl(), fetch()); break;
    case 0x3e: REG_A = fetch(); break;

    case 0x03: set_bc((uint16_t)(get_bc() + 1u)); break;
    case 0x13: set_de((uint16_t)(get_de() + 1u)); break;
    case 0x23: set_hl((uint16_t)(get_hl() + 1u)); break;
    case 0x33: sp = (uint16_t)(sp + 1u); break;
    case 0x0b: set_bc((uint16_t)(get_bc() - 1u)); break;
    case 0x1b: set_de((uint16_t)(get_de() - 1u)); break;
    case 0x2b: set_hl((uint16_t)(get_hl() - 1u)); break;
    case 0x3b: sp = (uint16_t)(sp - 1u); break;

    case 0x04: REG_B = inr8(REG_B); break;
    case 0x0c: REG_C = inr8(REG_C); break;
    case 0x14: REG_D = inr8(REG_D); break;
    case 0x1c: REG_E = inr8(REG_E); break;
    case 0x24: REG_H = inr8(REG_H); break;
    case 0x2c: REG_L = inr8(REG_L); break;
    case 0x34: wr(get_hl(), inr8(rd(get_hl()))); break;
    case 0x3c: REG_A = inr8(REG_A); break;
    case 0x05: REG_B = dcr8(REG_B); break;
    case 0x0d: REG_C = dcr8(REG_C); break;
    case 0x15: REG_D = dcr8(REG_D); break;
    case 0x1d: REG_E = dcr8(REG_E); break;
    case 0x25: REG_H = dcr8(REG_H); break;
    case 0x2d: REG_L = dcr8(REG_L); break;
    case 0x35: wr(get_hl(), dcr8(rd(get_hl()))); break;
    case 0x3d: REG_A = dcr8(REG_A); break;

    case 0x09: dad(get_bc()); break;
    case 0x19: dad(get_de()); break;
    case 0x29: dad(get_hl()); break;
    case 0x39: dad(sp); break;

    case 0x07: { uint8_t cy = (uint8_t)(REG_A >> 7); REG_A = (uint8_t)((REG_A << 1) | cy); flags = (flags & ~F_C) | cy; break; }
    case 0x0f: { uint8_t cy = (uint8_t)(REG_A & 1u); REG_A = (uint8_t)((REG_A >> 1) | (cy << 7)); flags = (flags & ~F_C) | cy; break; }
    case 0x17: { uint8_t cy = (uint8_t)(REG_A >> 7); REG_A = (uint8_t)((REG_A << 1) | ((flags & F_C) ? 1u : 0u)); flags = (flags & ~F_C) | cy; break; }
    case 0x1f: { uint8_t cy = (uint8_t)(REG_A & 1u); REG_A = (uint8_t)((REG_A >> 1) | ((flags & F_C) ? 0x80u : 0u)); flags = (flags & ~F_C) | cy; break; }
    case 0x27: daa(); break;
    case 0x2f: REG_A = (uint8_t)~REG_A; break;
    case 0x37: flags |= F_C; break;
    case 0x3f: flags ^= F_C; break;

    case 0xc0: if (!(flags & F_Z)) { pc = pop(); extra = 6; } break;
    case 0xc8: if (flags & F_Z) { pc = pop(); extra = 6; } break;
    case 0xd0: if (!(flags & F_C)) { pc = pop(); extra = 6; } break;
    case 0xd8: if (flags & F_C) { pc = pop(); extra = 6; } break;
    case 0xe0: if (!(flags & F_P)) { pc = pop(); extra = 6; } break;
    case 0xe8: if (flags & F_P) { pc = pop(); extra = 6; } break;
    case 0xf0: if (!(flags & F_S)) { pc = pop(); extra = 6; } break;
    case 0xf8: if (flags & F_S) { pc = pop(); extra = 6; } break;
    case 0xc9:
    case 0xd9:
        pc = pop();
        break;

    case 0xc3:
    case 0xcb:
        pc = fetch16();
        break;
    case 0xc2: { uint16_t addr = fetch16(); if (!(flags & F_Z)) pc = addr; break; }
    case 0xca: { uint16_t addr = fetch16(); if (flags & F_Z) pc = addr; break; }
    case 0xd2: { uint16_t addr = fetch16(); if (!(flags & F_C)) pc = addr; break; }
    case 0xda: { uint16_t addr = fetch16(); if (flags & F_C) pc = addr; break; }
    case 0xe2: { uint16_t addr = fetch16(); if (!(flags & F_P)) pc = addr; break; }
    case 0xea: { uint16_t addr = fetch16(); if (flags & F_P) pc = addr; break; }
    case 0xf2: { uint16_t addr = fetch16(); if (!(flags & F_S)) pc = addr; break; }
    case 0xfa: { uint16_t addr = fetch16(); if (flags & F_S) pc = addr; break; }

    case 0xcd:
    case 0xdd:
    case 0xed:
    case 0xfd: {
        uint16_t addr = fetch16();
        push(pc);
        pc = addr;
        break;
    }
    case 0xc4: { uint16_t addr = fetch16(); if (!(flags & F_Z)) { push(pc); pc = addr; extra = 6; } break; }
    case 0xcc: { uint16_t addr = fetch16(); if (flags & F_Z) { push(pc); pc = addr; extra = 6; } break; }
    case 0xd4: { uint16_t addr = fetch16(); if (!(flags & F_C)) { push(pc); pc = addr; extra = 6; } break; }
    case 0xdc: { uint16_t addr = fetch16(); if (flags & F_C) { push(pc); pc = addr; extra = 6; } break; }
    case 0xe4: { uint16_t addr = fetch16(); if (!(flags & F_P)) { push(pc); pc = addr; extra = 6; } break; }
    case 0xec: { uint16_t addr = fetch16(); if (flags & F_P) { push(pc); pc = addr; extra = 6; } break; }
    case 0xf4: { uint16_t addr = fetch16(); if (!(flags & F_S)) { push(pc); pc = addr; extra = 6; } break; }
    case 0xfc: { uint16_t addr = fetch16(); if (flags & F_S) { push(pc); pc = addr; extra = 6; } break; }

    case 0xc7:
    case 0xcf:
    case 0xd7:
    case 0xdf:
    case 0xe7:
    case 0xef:
    case 0xf7:
    case 0xff:
        push(pc);
        pc = (uint16_t)(op & 0x38u);
        break;

    case 0xc1: set_bc(pop()); break;
    case 0xd1: set_de(pop()); break;
    case 0xe1: set_hl(pop()); break;
    case 0xf1: {
        uint16_t value = pop();
        REG_A = (uint8_t)(value >> 8);
        set_f((uint8_t)value);
        break;
    }
    case 0xc5: push(get_bc()); break;
    case 0xd5: push(get_de()); break;
    case 0xe5: push(get_hl()); break;
    case 0xf5: push((uint16_t)(((uint16_t)REG_A << 8) | get_f())); break;

    case 0xe3: {
        uint16_t value = rd16(sp);
        wr16(sp, get_hl());
        set_hl(value);
        break;
    }
    case 0xe9: pc = get_hl(); break;
    case 0xeb: {
        uint16_t value = get_hl();
        set_hl(get_de());
        set_de(value);
        break;
    }
    case 0xf9: sp = get_hl(); break;
    case 0xf3: inte = 0; ei_delay = 0; break;
    case 0xfb: inte = 1; ei_delay = 2; break;

    case 0xd3: {
        uint8_t port = fetch();
        io_wr(port, REG_A);
        break;
    }
    case 0xdb: {
        uint8_t port = fetch();
        REG_A = io_rd(port);
        break;
    }
    default: break;
    }

instruction_done:

    if (ei_delay) --ei_delay;
    if (cycle_adjust) {
        // Taken conditional CALL/RET (extra != 0) have their own row; the
        // nibble is picked by the T-state phase the instruction starts on.
        uint8_t adjust = cycle_adjust[(extra ? 256u : 0u) | op];
        extra += (int)((total_cycles & 1u) ? adjust >> 4 : adjust & 15u) - 1;
    }
    return add_cycles((int)i8080_cycles[op] + extra);
}

void i8080_set_cycle_adjust(const uint8_t *table) {
    cycle_adjust = table;
}

uint16_t i8080_pc(void) { return pc; }

void i8080_set_interrupt_ack(int (*acknowledge)(void)) {
    interrupt_ack_cb = acknowledge;
}

void i8080_interrupt(int data) {
    int vector;

    if (data >= 0 && data <= 7)
        vector = data << 3;
    else if ((data & 0xc7) == 0xc7)
        vector = data & 0x38;
    else
        vector = data & 0x38;

    pending_irq_vector = vector & 0x38;
}

void i8080_get_state(i8080_state_t *s) {
    s->pc = pc;
    s->sp = sp;
    s->a = REG_A;
    s->f = get_f();
    s->b = REG_B;
    s->c = REG_C;
    s->d = REG_D;
    s->e = REG_E;
    s->h = REG_H;
    s->l = REG_L;
    s->inte = inte;
    s->halted = halted;
    s->ei_delay = ei_delay;
    s->pending_irq_vector = pending_irq_vector;
    s->cycles = total_cycles;
}

void i8080_set_state(const i8080_state_t *s) {
    pc = s->pc;
    sp = s->sp;
    REG_A = s->a;
    set_f(s->f);
    REG_B = s->b;
    REG_C = s->c;
    REG_D = s->d;
    REG_E = s->e;
    REG_H = s->h;
    REG_L = s->l;
    inte = s->inte ? 1u : 0u;
    halted = s->halted ? 1u : 0u;
    ei_delay = s->ei_delay > 2 ? 2 : s->ei_delay;
    pending_irq_vector = s->pending_irq_vector;
    total_cycles = s->cycles;
}
