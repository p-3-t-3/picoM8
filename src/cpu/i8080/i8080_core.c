// i8080_core.c - Intel 8080 core ported from ../pmd85/src/intel8080.js.
#include "i8080.h"
#include "../../core/hot_sections.h"

static uint8_t (*mem_read_cb)(uint16_t addr);
static void    (*mem_write_cb)(uint16_t addr, uint8_t value);
static uint8_t (*io_read_cb)(uint16_t port);
static void    (*io_write_cb)(uint16_t port, uint8_t value);

static uint8_t a, b, c, d, e, h, l;
static uint16_t sp, pc;
static uint8_t fs, fz, fac, fp, fcy;
static uint8_t inte, halted;
static int pending_irq_vector;
static uint64_t total_cycles;

static const uint8_t PICOM8_HOT_DATA i8080_cycles[256] = {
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

static uint8_t PICOM8_HOT_FUNC(rd)(uint16_t addr) {
    return mem_read_cb ? mem_read_cb(addr) : 0xffu;
}

static void PICOM8_HOT_FUNC(wr)(uint16_t addr, uint8_t value) {
    if (mem_write_cb) mem_write_cb(addr, value);
}

static uint8_t PICOM8_HOT_FUNC(io_rd)(uint8_t port) {
    return io_read_cb ? io_read_cb(port) : 0xffu;
}

static void PICOM8_HOT_FUNC(io_wr)(uint8_t port, uint8_t value) {
    if (io_write_cb) io_write_cb(port, value);
}

static uint16_t PICOM8_HOT_FUNC(rd16)(uint16_t addr) {
    return (uint16_t)(rd(addr) | ((uint16_t)rd((uint16_t)(addr + 1u)) << 8));
}

static void PICOM8_HOT_FUNC(wr16)(uint16_t addr, uint16_t value) {
    wr(addr, (uint8_t)value);
    wr((uint16_t)(addr + 1u), (uint8_t)(value >> 8));
}

static uint8_t PICOM8_HOT_FUNC(fetch)(void) {
    uint8_t value = rd(pc);
    pc = (uint16_t)(pc + 1u);
    return value;
}

static uint16_t PICOM8_HOT_FUNC(fetch16)(void) {
    uint8_t lo = fetch();
    uint8_t hi = fetch();
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void PICOM8_HOT_FUNC(push)(uint16_t value) {
    sp = (uint16_t)(sp - 2u);
    wr16(sp, value);
}

static uint16_t PICOM8_HOT_FUNC(pop)(void) {
    uint16_t value = rd16(sp);
    sp = (uint16_t)(sp + 2u);
    return value;
}

static uint8_t PICOM8_HOT_FUNC(even_parity)(uint8_t value) {
    value ^= (uint8_t)(value >> 4);
    value &= 0x0fu;
    return (uint8_t)(!((0x6996u >> value) & 1u));
}

static void PICOM8_HOT_FUNC(set_zsp)(uint8_t value) {
    fz = value == 0;
    fs = (value & 0x80u) != 0;
    fp = even_parity(value);
}

static uint8_t PICOM8_HOT_FUNC(get_f)(void) {
    return (uint8_t)((fs ? 0x80u : 0u) |
                     (fz ? 0x40u : 0u) |
                     (fac ? 0x10u : 0u) |
                     (fp ? 0x04u : 0u) |
                     0x02u |
                     (fcy ? 0x01u : 0u));
}

static void PICOM8_HOT_FUNC(set_f)(uint8_t value) {
    fs = (value & 0x80u) != 0;
    fz = (value & 0x40u) != 0;
    fac = (value & 0x10u) != 0;
    fp = (value & 0x04u) != 0;
    fcy = (value & 0x01u) != 0;
}

static uint16_t get_bc(void) { return (uint16_t)(((uint16_t)b << 8) | c); }
static uint16_t get_de(void) { return (uint16_t)(((uint16_t)d << 8) | e); }
static uint16_t get_hl(void) { return (uint16_t)(((uint16_t)h << 8) | l); }

static void PICOM8_HOT_FUNC(set_bc)(uint16_t value) {
    b = (uint8_t)(value >> 8);
    c = (uint8_t)value;
}

static void PICOM8_HOT_FUNC(set_de)(uint16_t value) {
    d = (uint8_t)(value >> 8);
    e = (uint8_t)value;
}

static void PICOM8_HOT_FUNC(set_hl)(uint16_t value) {
    h = (uint8_t)(value >> 8);
    l = (uint8_t)value;
}

static uint8_t PICOM8_HOT_FUNC(get_reg)(int reg) {
    switch (reg & 7) {
    case 0: return b;
    case 1: return c;
    case 2: return d;
    case 3: return e;
    case 4: return h;
    case 5: return l;
    case 6: return rd(get_hl());
    default: return a;
    }
}

static void PICOM8_HOT_FUNC(set_reg)(int reg, uint8_t value) {
    switch (reg & 7) {
    case 0: b = value; break;
    case 1: c = value; break;
    case 2: d = value; break;
    case 3: e = value; break;
    case 4: h = value; break;
    case 5: l = value; break;
    case 6: wr(get_hl(), value); break;
    default: a = value; break;
    }
}

static void PICOM8_HOT_FUNC(add8)(uint8_t value, uint8_t carry_in) {
    uint16_t result = (uint16_t)a + value + carry_in;
    fac = (((a & 0x0fu) + (value & 0x0fu) + carry_in) > 0x0fu);
    fcy = result > 0xffu;
    a = (uint8_t)result;
    set_zsp(a);
}

static void PICOM8_HOT_FUNC(sub8)(uint8_t value, uint8_t borrow) {
    uint8_t carry_in = borrow ? 0u : 1u;
    uint8_t value_complement = (uint8_t)~value;
    uint16_t result = (uint16_t)a + value_complement + carry_in;
    fac = (((a & 0x0fu) + (value_complement & 0x0fu) + carry_in) > 0x0fu);
    fcy = !(result > 0xffu);
    a = (uint8_t)result;
    set_zsp(a);
}

static void PICOM8_HOT_FUNC(cmp8)(uint8_t value) {
    uint8_t value_complement = (uint8_t)~value;
    uint16_t result = (uint16_t)a + value_complement + 1u;
    fac = (((a & 0x0fu) + (value_complement & 0x0fu) + 1u) > 0x0fu);
    fcy = !(result > 0xffu);
    set_zsp((uint8_t)result);
}

static void PICOM8_HOT_FUNC(ana8)(uint8_t value) {
    uint8_t result = (uint8_t)(a & value);
    fac = ((a | value) & 0x08u) != 0;
    fcy = 0;
    set_zsp(result);
    a = result;
}

static void PICOM8_HOT_FUNC(xra8)(uint8_t value) {
    uint8_t result = (uint8_t)(a ^ value);
    fac = 0;
    fcy = 0;
    set_zsp(result);
    a = result;
}

static void PICOM8_HOT_FUNC(ora8)(uint8_t value) {
    uint8_t result = (uint8_t)(a | value);
    fac = 0;
    fcy = 0;
    set_zsp(result);
    a = result;
}

static uint8_t PICOM8_HOT_FUNC(inr8)(uint8_t value) {
    uint8_t result = (uint8_t)(value + 1u);
    fac = (value & 0x0fu) == 0x0fu;
    set_zsp(result);
    return result;
}

static uint8_t PICOM8_HOT_FUNC(dcr8)(uint8_t value) {
    uint8_t result = (uint8_t)(value - 1u);
    fac = (value & 0x0fu) != 0;
    set_zsp(result);
    return result;
}

static void PICOM8_HOT_FUNC(dad)(uint16_t value) {
    uint32_t result = (uint32_t)get_hl() + value;
    fcy = result > 0xffffu;
    set_hl((uint16_t)result);
}

static void PICOM8_HOT_FUNC(daa)(void) {
    uint8_t old_a = a;
    uint8_t add = 0;
    uint8_t cy = fcy;

    if (fac || (old_a & 0x0fu) > 9u)
        add |= 0x06u;
    if (fcy || (old_a >> 4) > 9u ||
        (((old_a >> 4) == 9u) && ((old_a & 0x0fu) > 9u))) {
        add |= 0x60u;
        cy = 1;
    }

    fac = (((old_a & 0x0fu) + (add & 0x0fu)) > 0x0fu);
    a = (uint8_t)(old_a + add);
    set_zsp(a);
    fcy = cy;
}

static int PICOM8_HOT_FUNC(do_control)(uint8_t op) {
    switch (op) {
    case 0xc0: if (!fz) { pc = pop(); return 6; } return 0;
    case 0xc8: if ( fz) { pc = pop(); return 6; } return 0;
    case 0xd0: if (!fcy) { pc = pop(); return 6; } return 0;
    case 0xd8: if ( fcy) { pc = pop(); return 6; } return 0;
    case 0xe0: if (!fp) { pc = pop(); return 6; } return 0;
    case 0xe8: if ( fp) { pc = pop(); return 6; } return 0;
    case 0xf0: if (!fs) { pc = pop(); return 6; } return 0;
    case 0xf8: if ( fs) { pc = pop(); return 6; } return 0;
    case 0xc9:
    case 0xd9:
        pc = pop();
        return 0;

    case 0xc3:
    case 0xcb:
        pc = fetch16();
        return 0;
    case 0xc2: { uint16_t addr = fetch16(); if (!fz) pc = addr; return 0; }
    case 0xca: { uint16_t addr = fetch16(); if ( fz) pc = addr; return 0; }
    case 0xd2: { uint16_t addr = fetch16(); if (!fcy) pc = addr; return 0; }
    case 0xda: { uint16_t addr = fetch16(); if ( fcy) pc = addr; return 0; }
    case 0xe2: { uint16_t addr = fetch16(); if (!fp) pc = addr; return 0; }
    case 0xea: { uint16_t addr = fetch16(); if ( fp) pc = addr; return 0; }
    case 0xf2: { uint16_t addr = fetch16(); if (!fs) pc = addr; return 0; }
    case 0xfa: { uint16_t addr = fetch16(); if ( fs) pc = addr; return 0; }

    case 0xcd:
    case 0xdd:
    case 0xed:
    case 0xfd: {
        uint16_t addr = fetch16();
        push(pc);
        pc = addr;
        return 0;
    }
    case 0xc4: { uint16_t addr = fetch16(); if (!fz) { push(pc); pc = addr; return 6; } return 0; }
    case 0xcc: { uint16_t addr = fetch16(); if ( fz) { push(pc); pc = addr; return 6; } return 0; }
    case 0xd4: { uint16_t addr = fetch16(); if (!fcy) { push(pc); pc = addr; return 6; } return 0; }
    case 0xdc: { uint16_t addr = fetch16(); if ( fcy) { push(pc); pc = addr; return 6; } return 0; }
    case 0xe4: { uint16_t addr = fetch16(); if (!fp) { push(pc); pc = addr; return 6; } return 0; }
    case 0xec: { uint16_t addr = fetch16(); if ( fp) { push(pc); pc = addr; return 6; } return 0; }
    case 0xf4: { uint16_t addr = fetch16(); if (!fs) { push(pc); pc = addr; return 6; } return 0; }
    case 0xfc: { uint16_t addr = fetch16(); if ( fs) { push(pc); pc = addr; return 6; } return 0; }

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
        return 0;

    case 0xc1: set_bc(pop()); return 0;
    case 0xd1: set_de(pop()); return 0;
    case 0xe1: set_hl(pop()); return 0;
    case 0xf1: {
        uint16_t value = pop();
        a = (uint8_t)(value >> 8);
        set_f((uint8_t)value);
        return 0;
    }
    case 0xc5: push(get_bc()); return 0;
    case 0xd5: push(get_de()); return 0;
    case 0xe5: push(get_hl()); return 0;
    case 0xf5: push((uint16_t)(((uint16_t)a << 8) | get_f())); return 0;

    case 0xe3: {
        uint16_t value = rd16(sp);
        wr16(sp, get_hl());
        set_hl(value);
        return 0;
    }
    case 0xe9: pc = get_hl(); return 0;
    case 0xeb: {
        uint16_t value = get_hl();
        set_hl(get_de());
        set_de(value);
        return 0;
    }
    case 0xf9: sp = get_hl(); return 0;
    case 0xf3: inte = 0; return 0;
    case 0xfb: inte = 1; return 0;

    case 0xd3: {
        uint8_t port = fetch();
        io_wr(port, a);
        return 0;
    }
    case 0xdb: {
        uint8_t port = fetch();
        a = io_rd(port);
        return 0;
    }
    default:
        return 0;
    }
}

static int PICOM8_HOT_FUNC(add_cycles)(int value) {
    total_cycles += (uint64_t)value;
    return value;
}

void i8080_reset(void) {
    a = b = c = d = e = h = l = 0;
    sp = 0xffffu;
    pc = 0x0000u;
    fs = fz = fac = fp = fcy = 0;
    inte = 0;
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
    i8080_reset();
}

int PICOM8_HOT_FUNC(i8080_step)(void) {
    if (inte && pending_irq_vector >= 0) {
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

    switch (op) {
    case 0x00: case 0x08: case 0x10: case 0x18:
    case 0x20: case 0x28: case 0x30: case 0x38:
        break;

    case 0x01: set_bc(fetch16()); break;
    case 0x11: set_de(fetch16()); break;
    case 0x21: set_hl(fetch16()); break;
    case 0x31: sp = fetch16(); break;

    case 0x02: wr(get_bc(), a); break;
    case 0x12: wr(get_de(), a); break;
    case 0x0a: a = rd(get_bc()); break;
    case 0x1a: a = rd(get_de()); break;
    case 0x22: { uint16_t addr = fetch16(); wr16(addr, get_hl()); break; }
    case 0x2a: { uint16_t addr = fetch16(); set_hl(rd16(addr)); break; }
    case 0x32: { uint16_t addr = fetch16(); wr(addr, a); break; }
    case 0x3a: { uint16_t addr = fetch16(); a = rd(addr); break; }

    case 0x06: b = fetch(); break;
    case 0x0e: c = fetch(); break;
    case 0x16: d = fetch(); break;
    case 0x1e: e = fetch(); break;
    case 0x26: h = fetch(); break;
    case 0x2e: l = fetch(); break;
    case 0x36: wr(get_hl(), fetch()); break;
    case 0x3e: a = fetch(); break;

    case 0x03: set_bc((uint16_t)(get_bc() + 1u)); break;
    case 0x13: set_de((uint16_t)(get_de() + 1u)); break;
    case 0x23: set_hl((uint16_t)(get_hl() + 1u)); break;
    case 0x33: sp = (uint16_t)(sp + 1u); break;
    case 0x0b: set_bc((uint16_t)(get_bc() - 1u)); break;
    case 0x1b: set_de((uint16_t)(get_de() - 1u)); break;
    case 0x2b: set_hl((uint16_t)(get_hl() - 1u)); break;
    case 0x3b: sp = (uint16_t)(sp - 1u); break;

    case 0x04: b = inr8(b); break;
    case 0x0c: c = inr8(c); break;
    case 0x14: d = inr8(d); break;
    case 0x1c: e = inr8(e); break;
    case 0x24: h = inr8(h); break;
    case 0x2c: l = inr8(l); break;
    case 0x34: wr(get_hl(), inr8(rd(get_hl()))); break;
    case 0x3c: a = inr8(a); break;
    case 0x05: b = dcr8(b); break;
    case 0x0d: c = dcr8(c); break;
    case 0x15: d = dcr8(d); break;
    case 0x1d: e = dcr8(e); break;
    case 0x25: h = dcr8(h); break;
    case 0x2d: l = dcr8(l); break;
    case 0x35: wr(get_hl(), dcr8(rd(get_hl()))); break;
    case 0x3d: a = dcr8(a); break;

    case 0x09: dad(get_bc()); break;
    case 0x19: dad(get_de()); break;
    case 0x29: dad(get_hl()); break;
    case 0x39: dad(sp); break;

    case 0x07: { uint8_t cy = (uint8_t)(a >> 7); a = (uint8_t)((a << 1) | cy); fcy = cy; break; }
    case 0x0f: { uint8_t cy = (uint8_t)(a & 1u); a = (uint8_t)((a >> 1) | (cy << 7)); fcy = cy; break; }
    case 0x17: { uint8_t cy = (uint8_t)(a >> 7); a = (uint8_t)((a << 1) | (fcy ? 1u : 0u)); fcy = cy; break; }
    case 0x1f: { uint8_t cy = (uint8_t)(a & 1u); a = (uint8_t)((a >> 1) | (fcy ? 0x80u : 0u)); fcy = cy; break; }
    case 0x27: daa(); break;
    case 0x2f: a = (uint8_t)~a; break;
    case 0x37: fcy = 1; break;
    case 0x3f: fcy = !fcy; break;

    case 0x76:
        halted = 1;
        break;

    case 0xc6: add8(fetch(), 0); break;
    case 0xce: add8(fetch(), fcy ? 1u : 0u); break;
    case 0xd6: sub8(fetch(), 0); break;
    case 0xde: sub8(fetch(), fcy ? 1u : 0u); break;
    case 0xe6: ana8(fetch()); break;
    case 0xee: xra8(fetch()); break;
    case 0xf6: ora8(fetch()); break;
    case 0xfe: cmp8(fetch()); break;

    default:
        if (op >= 0x40u && op < 0x80u) {
            set_reg((op >> 3) & 7, get_reg(op & 7));
        } else if (op >= 0x80u && op < 0xc0u) {
            uint8_t value = get_reg(op & 7);
            switch ((op >> 3) & 7) {
            case 0: add8(value, 0); break;
            case 1: add8(value, fcy ? 1u : 0u); break;
            case 2: sub8(value, 0); break;
            case 3: sub8(value, fcy ? 1u : 0u); break;
            case 4: ana8(value); break;
            case 5: xra8(value); break;
            case 6: ora8(value); break;
            default: cmp8(value); break;
            }
        } else {
            extra = do_control(op);
        }
        break;
    }

    return add_cycles((int)i8080_cycles[op] + extra);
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
    s->a = a;
    s->f = get_f();
    s->b = b;
    s->c = c;
    s->d = d;
    s->e = e;
    s->h = h;
    s->l = l;
    s->inte = inte;
    s->halted = halted;
    s->pending_irq_vector = pending_irq_vector;
    s->cycles = total_cycles;
}

void i8080_set_state(const i8080_state_t *s) {
    pc = s->pc;
    sp = s->sp;
    a = s->a;
    set_f(s->f);
    b = s->b;
    c = s->c;
    d = s->d;
    e = s->e;
    h = s->h;
    l = s->l;
    inte = s->inte ? 1u : 0u;
    halted = s->halted ? 1u : 0u;
    pending_irq_vector = s->pending_irq_vector;
    total_cycles = s->cycles;
}
