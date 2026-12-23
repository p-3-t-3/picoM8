// z80_core.c — ruční přepis jádra DrGoldfire Z80.js (stav + helpery +
// dispatch + interrupt). Instrukční tabulky jsou v z80_tables.c
// (autogenerované transpilerem), takty v z80_cycles.c.
#include "z80_internal.h"
#include "pico.h"
#include <string.h>

// --- registrové globály ---
int a, b, c, d, e, h, l;
int a_prime, b_prime, c_prime, d_prime, e_prime, h_prime, l_prime;
int ix, iy;
int i, r;
int sp = 0xdff0, pc;
uint8_t z80_f, z80_f_prime;
// S, Z, Y, X of a result byte, and the same with even parity in P.
uint8_t z80_sz53[256], z80_sz53p[256];
int imode, iff1, iff2;
int halted, do_delayed_di, do_delayed_ei;
int cycle_counter;
#ifndef PICOM8_Z80_COLLECT_FRAME_STATS
#define PICOM8_Z80_COLLECT_FRAME_STATS 0
#endif
#ifndef PICOM8_Z80_OPCODE_HISTOGRAM
#define PICOM8_Z80_OPCODE_HISTOGRAM 0
#endif
#if PICOM8_Z80_COLLECT_FRAME_STATS
static z80_frame_stats_t frame_stats;
#endif
#if PICOM8_Z80_OPCODE_HISTOGRAM
static uint32_t opcode_histogram[256];
uint32_t cb_opcode_histogram[256];
uint32_t ed_opcode_histogram[256];
uint32_t dd_opcode_histogram[256];
uint32_t fd_opcode_histogram[256];
#endif

// --- tabulky (definice; naplní z80_init_tables) ---
Z80Fn ed_instructions[256];
Z80Fn dd_instructions[256];

// --- core callbacky ---
uint8_t (*mem_read)(uint16_t addr);
void    (*mem_write)(uint16_t addr, uint8_t val);
uint8_t (*io_read)(uint16_t port);
void    (*io_write)(uint16_t port, uint8_t val);
z80_fast_io_write_t io_write_fast;

// =====================================================================
// Helpery — doslovný přepis z JS
// =====================================================================
int PICOM8_Z80_FUNC(get_signed_offset_byte)(int value) {
    value &= 0xff;
    if (value & 0x80)
        value = -((0xff & ~value) + 1);
    return value;
}

int PICOM8_Z80_FUNC(get_flags_register)(void) { return z80_f; }
int PICOM8_Z80_FUNC(get_flags_prime)(void) { return z80_f_prime; }
void PICOM8_Z80_FUNC(set_flags_register)(int operand) { z80_f = (uint8_t)operand; }
void PICOM8_Z80_FUNC(set_flags_prime)(int operand) { z80_f_prime = (uint8_t)operand; }
void PICOM8_Z80_FUNC(update_xy_flags)(int result) {
    z80_f = (uint8_t)((z80_f & ~(F_Y | F_X)) | (result & (F_Y | F_X)));
}

int PICOM8_Z80_FUNC(get_parity)(int value) {
    static const uint8_t PICOM8_Z80_DATA parity_bits[256] = {
      1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1, 0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
      0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0, 1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
      0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0, 1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
      1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1, 0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
      0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0, 1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
      1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1, 0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
      1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1, 0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
      0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0, 1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1
    };
    return parity_bits[value & 0xff];
}

void PICOM8_Z80_FUNC(push_word)(int operand) {
    sp = (sp - 1) & 0xffff;
    mem_write(sp, (operand & 0xff00) >> 8);
    sp = (sp - 1) & 0xffff;
    mem_write(sp, operand & 0x00ff);
}
int PICOM8_Z80_FUNC(pop_word)(void) {
    int retval = mem_read(sp) & 0xff;
    sp = (sp + 1) & 0xffff;
    retval |= mem_read(sp) << 8;
    sp = (sp + 1) & 0xffff;
    return retval;
}

void PICOM8_Z80_FUNC(do_conditional_absolute_jump)(int condition) {
    if (condition) {
        pc = mem_read((pc + 1) & 0xffff) | (mem_read((pc + 2) & 0xffff) << 8);
        pc = (pc - 1) & 0xffff;
    } else {
        pc = (pc + 2) & 0xffff;
    }
}
void PICOM8_Z80_FUNC(do_conditional_relative_jump)(int condition) {
    if (condition) {
        cycle_counter += 5;
        int offset = get_signed_offset_byte(mem_read((pc + 1) & 0xffff));
        pc = (pc + offset + 1) & 0xffff;
    } else {
        pc = (pc + 1) & 0xffff;
    }
}
void PICOM8_Z80_FUNC(do_conditional_call)(int condition) {
    if (condition) {
        cycle_counter += 7;
        push_word((pc + 3) & 0xffff);
        pc = mem_read((pc + 1) & 0xffff) | (mem_read((pc + 2) & 0xffff) << 8);
        pc = (pc - 1) & 0xffff;
    } else {
        pc = (pc + 2) & 0xffff;
    }
}
void PICOM8_Z80_FUNC(do_conditional_return)(int condition) {
    if (condition) {
        cycle_counter += 6;
        pc = (pop_word() - 1) & 0xffff;
    }
}
void PICOM8_Z80_FUNC(do_reset)(int address) {
    push_word((pc + 1) & 0xffff);
    pc = (address - 1) & 0xffff;
}

// F after A - operand - carry (SUB, SBC, CP before its X/Y fix-up).
static inline uint8_t sub_flags(int operand, int result) {
    return (uint8_t)(z80_sz53[result & 0xff] | ((a ^ operand ^ result) & F_H) |
                     (((a ^ operand) & (a ^ result) & 0x80) >> 5) | F_N | ((result >> 8) & F_C));
}

void PICOM8_Z80_FUNC(do_add)(uint8_t operand) {
    int result = a + operand;
    z80_f = (uint8_t)(z80_sz53[result & 0xff] | ((a ^ operand ^ result) & F_H) |
                      (((~(a ^ operand) & (a ^ result)) & 0x80) >> 5) | ((result >> 8) & F_C));
    a = result & 0xff;
}
void PICOM8_Z80_FUNC(do_adc)(uint8_t operand) {
    int result = a + operand + (z80_f & F_C);
    z80_f = (uint8_t)(z80_sz53[result & 0xff] | ((a ^ operand ^ result) & F_H) |
                      (((~(a ^ operand) & (a ^ result)) & 0x80) >> 5) | ((result >> 8) & F_C));
    a = result & 0xff;
}
void PICOM8_Z80_FUNC(do_sub)(uint8_t operand) {
    int result = a - operand;
    z80_f = sub_flags(operand, result);
    a = result & 0xff;
}
void PICOM8_Z80_FUNC(do_sbc)(uint8_t operand) {
    int result = a - operand - (z80_f & F_C);
    z80_f = sub_flags(operand, result);
    a = result & 0xff;
}
void PICOM8_Z80_FUNC(do_cp)(uint8_t operand) {
    // As SUB without storing A; X and Y come from the operand.
    uint8_t f = sub_flags(operand, a - operand);
    z80_f = (uint8_t)((f & ~(F_Y | F_X)) | (operand & (F_Y | F_X)));
}
void PICOM8_Z80_FUNC(do_and)(uint8_t operand) {
    a &= operand;
    z80_f = (uint8_t)(z80_sz53p[a] | F_H);
}
void PICOM8_Z80_FUNC(do_or)(uint8_t operand) {
    a = (operand | a) & 0xff;
    z80_f = z80_sz53p[a];
}
void PICOM8_Z80_FUNC(do_xor)(uint8_t operand) {
    a = (operand ^ a) & 0xff;
    z80_f = z80_sz53p[a];
}
uint8_t PICOM8_Z80_FUNC(do_inc)(uint8_t operand) {
    uint8_t result = (uint8_t)(operand + 1);
    z80_f = (uint8_t)((z80_f & F_C) | z80_sz53[result] |
                      ((operand & 0x0f) == 0x0f ? F_H : 0) | (operand == 0x7f ? F_P : 0));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_dec)(uint8_t operand) {
    uint8_t result = (uint8_t)(operand - 1);
    z80_f = (uint8_t)((z80_f & F_C) | z80_sz53[result] | F_N |
                      ((operand & 0x0f) == 0x00 ? F_H : 0) | (operand == 0x80 ? F_P : 0));
    return result;
}
void PICOM8_Z80_FUNC(do_hl_add)(int operand) {
    int hl = l | (h << 8), result = hl + operand;
    l = result & 0xff;
    h = (result >> 8) & 0xff;
    z80_f = (uint8_t)((z80_f & (F_S | F_Z | F_P)) | ((result >> 16) & F_C) |
                      ((((hl & 0x0fff) + (operand & 0x0fff)) >> 8) & F_H) | (h & (F_Y | F_X)));
}
void PICOM8_Z80_FUNC(do_hl_adc)(int operand) {
    operand += FGET(C);
    int hl = l | (h << 8), result = hl + operand;
    FSET(S, (result & 0x8000) ? 1 : 0);
    FSET(Z, !(result & 0xffff) ? 1 : 0);
    FSET(H, (((hl & 0x0fff) + (operand & 0x0fff)) & 0x1000) ? 1 : 0);
    FSET(P, ((hl & 0x8000) == (operand & 0x8000)) && ((result & 0x8000) != (hl & 0x8000)) ? 1 : 0);
    FSET(N, 0);
    FSET(C, (result & 0x10000) ? 1 : 0);
    l = result & 0xff;
    h = (result >> 8) & 0xff;
    update_xy_flags(h);
}
void PICOM8_Z80_FUNC(do_hl_sbc)(int operand) {
    operand += FGET(C);
    int hl = l | (h << 8), result = hl - operand;
    FSET(S, (result & 0x8000) ? 1 : 0);
    FSET(Z, !(result & 0xffff) ? 1 : 0);
    FSET(H, (((hl & 0x0fff) - (operand & 0x0fff)) & 0x1000) ? 1 : 0);
    FSET(P, ((hl & 0x8000) != (operand & 0x8000)) && ((result & 0x8000) != (hl & 0x8000)) ? 1 : 0);
    FSET(N, 1);
    FSET(C, (result & 0x10000) ? 1 : 0);
    l = result & 0xff;
    h = (result >> 8) & 0xff;
    update_xy_flags(h);
}
uint8_t PICOM8_Z80_FUNC(do_in)(int port) {
    int result = io_read(port);
    FSET(S, (result & 0x80) ? 1 : 0);
    FSET(Z, result ? 0 : 1);
    FSET(H, 0);
    FSET(P, get_parity(result) ? 1 : 0);
    FSET(N, 0);
    update_xy_flags(result);
    return result;
}
void PICOM8_Z80_FUNC(do_neg)(void) {
    if (a != 0x80) {
        a = get_signed_offset_byte(a);
        a = (-a) & 0xff;
    }
    FSET(S, (a & 0x80) ? 1 : 0);
    FSET(Z, !a ? 1 : 0);
    FSET(H, (((-a) & 0x0f) > 0) ? 1 : 0);
    FSET(P, (a == 0x80) ? 1 : 0);
    FSET(N, 1);
    FSET(C, a ? 1 : 0);
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_ldi)(void) {
    int read_value = mem_read(l | (h << 8));
    mem_write(e | (d << 8), read_value);
    int result = (e | (d << 8)) + 1;
    e = result & 0xff; d = (result & 0xff00) >> 8;
    result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    FSET(H, 0);
    FSET(P, (c || b) ? 1 : 0);
    FSET(N, 0);
    FSET(Y, ((a + read_value) & 0x02) >> 1);
    FSET(X, ((a + read_value) & 0x08) >> 3);
}
void PICOM8_Z80_FUNC(do_cpi)(void) {
    int temp_carry = FGET(C);
    int read_value = mem_read(l | (h << 8));
    do_cp(read_value);
    FSET(C, temp_carry);
    FSET(Y, ((a - read_value - FGET(H)) & 0x02) >> 1);
    FSET(X, ((a - read_value - FGET(H)) & 0x08) >> 3);
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    FSET(P, result ? 1 : 0);
}
void PICOM8_Z80_FUNC(do_ini)(void) {
    b = do_dec(b);
    mem_write(l | (h << 8), io_read((b << 8) | c));
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    FSET(N, 1);
}
void PICOM8_Z80_FUNC(do_outi)(void) {
    z80_io_write((b << 8) | c, mem_read(l | (h << 8)));
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    b = do_dec(b);
    FSET(N, 1);
}
void PICOM8_Z80_FUNC(do_ldd)(void) {
    FSET(N, 0); FSET(H, 0);
    int read_value = mem_read(l | (h << 8));
    mem_write(e | (d << 8), read_value);
    int result = (e | (d << 8)) - 1;
    e = result & 0xff; d = (result & 0xff00) >> 8;
    result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    FSET(P, (c || b) ? 1 : 0);
    FSET(Y, ((a + read_value) & 0x02) >> 1);
    FSET(X, ((a + read_value) & 0x08) >> 3);
}
void PICOM8_Z80_FUNC(do_cpd)(void) {
    int temp_carry = FGET(C);
    int read_value = mem_read(l | (h << 8));
    do_cp(read_value);
    FSET(C, temp_carry);
    FSET(Y, ((a - read_value - FGET(H)) & 0x02) >> 1);
    FSET(X, ((a - read_value - FGET(H)) & 0x08) >> 3);
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    FSET(P, result ? 1 : 0);
}
void PICOM8_Z80_FUNC(do_ind)(void) {
    b = do_dec(b);
    mem_write(l | (h << 8), io_read((b << 8) | c));
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    FSET(N, 1);
}
void PICOM8_Z80_FUNC(do_outd)(void) {
    z80_io_write((b << 8) | c, mem_read(l | (h << 8)));
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    b = do_dec(b);
    FSET(N, 1);
}
uint8_t PICOM8_Z80_FUNC(do_rlc)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand << 1) | (operand >> 7));
    z80_f = (uint8_t)(z80_sz53p[result] | (operand >> 7));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_rrc)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand >> 1) | (operand << 7));
    z80_f = (uint8_t)(z80_sz53p[result] | (operand & F_C));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_rl)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand << 1) | (z80_f & F_C));
    z80_f = (uint8_t)(z80_sz53p[result] | (operand >> 7));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_rr)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand >> 1) | ((z80_f & F_C) << 7));
    z80_f = (uint8_t)(z80_sz53p[result] | (operand & F_C));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_sla)(uint8_t operand) {
    uint8_t result = (uint8_t)(operand << 1);
    z80_f = (uint8_t)(z80_sz53p[result] | (operand >> 7));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_sra)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand >> 1) | (operand & 0x80));
    z80_f = (uint8_t)(z80_sz53p[result] | (operand & F_C));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_sll)(uint8_t operand) {
    uint8_t result = (uint8_t)((operand << 1) | 1);
    z80_f = (uint8_t)(z80_sz53p[result] | (operand >> 7));
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_srl)(uint8_t operand) {
    uint8_t result = (uint8_t)(operand >> 1);
    z80_f = (uint8_t)(z80_sz53p[result] | (operand & F_C));
    return result;
}
void PICOM8_Z80_FUNC(do_ix_add)(int operand) {
    FSET(N, 0);
    int result = ix + operand;
    FSET(C, (result & 0x10000) ? 1 : 0);
    FSET(H, (((ix & 0xfff) + (operand & 0xfff)) & 0x1000) ? 1 : 0);
    update_xy_flags((result & 0xff00) >> 8);
    ix = result;
}
void PICOM8_Z80_FUNC(do_daa)(void) { }  // nepoužito (DAA je inline v tabulce)

// =====================================================================
// decode_instruction — ruční přepis (8-bit LD a ALU dekódované přímo)
// =====================================================================
static inline int get_operand(int opcode) {
    int src = opcode & 0x07;
    if (src == 0) return b;
    if (src == 1) return c;
    if (src == 2) return d;
    if (src == 3) return e;
    if (src == 4) return h;
    if (src == 5) return l;
    if (src == 6) return mem_read(l | (h << 8));
    return a;
}

static inline void decode_ld_register(int opcode) {
    int operand = get_operand(opcode);
    int dst = (opcode >> 3) & 0x07;
    if (dst == 0) b = operand;
    else if (dst == 1) c = operand;
    else if (dst == 2) d = operand;
    else if (dst == 3) e = operand;
    else if (dst == 4) h = operand;
    else if (dst == 5) l = operand;
    else if (dst == 6) mem_write(l | (h << 8), operand);
    else a = operand;
}

static inline void decode_alu_register(int opcode) {
    int operand = get_operand(opcode);
    int op = (opcode >> 3) & 0x07;
    if (op == 0) do_add(operand);
    else if (op == 1) do_adc(operand);
    else if (op == 2) do_sub(operand);
    else if (op == 3) do_sbc(operand);
    else if (op == 4) do_and(operand);
    else if (op == 5) do_xor(operand);
    else if (op == 6) do_or(operand);
    else do_cp(operand);
}

static inline uint8_t cb_read_reg(int reg_code) {
    if (reg_code == 0) return (uint8_t)b;
    if (reg_code == 1) return (uint8_t)c;
    if (reg_code == 2) return (uint8_t)d;
    if (reg_code == 3) return (uint8_t)e;
    if (reg_code == 4) return (uint8_t)h;
    if (reg_code == 5) return (uint8_t)l;
    if (reg_code == 6) return mem_read(l | (h << 8));
    return (uint8_t)a;
}

static inline void cb_write_reg(int reg_code, uint8_t value) {
    if (reg_code == 0) b = value;
    else if (reg_code == 1) c = value;
    else if (reg_code == 2) d = value;
    else if (reg_code == 3) e = value;
    else if (reg_code == 4) h = value;
    else if (reg_code == 5) l = value;
    else if (reg_code == 6) mem_write(l | (h << 8), value);
    else a = value;
}

static inline uint8_t cb_shift(int op, uint8_t value) {
    if (op == 0) return do_rlc(value);
    if (op == 1) return do_rrc(value);
    if (op == 2) return do_rl(value);
    if (op == 3) return do_rr(value);
    if (op == 4) return do_sla(value);
    if (op == 5) return do_sra(value);
    if (op == 6) return do_sll(value);
    return do_srl(value);
}

// Too big to inline into the main switch; keep it in the overlay, not flash.
static __attribute__((noinline)) void PICOM8_Z80_FUNC(decode_cb_instruction)(int opcode) {
    switch (opcode) {
        case 0x16: {                                      // RL (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            mem_write(addr, do_rl(mem_read(addr)));
            return;
        }
        case 0x1e: {                                      // RR (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            mem_write(addr, do_rr(mem_read(addr)));
            return;
        }
        case 0x3e: {                                      // SRL (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            mem_write(addr, do_srl(mem_read(addr)));
            return;
        }
        case 0x56:                                        // BIT 2,(HL): X, Y = 0
            z80_f = (uint8_t)((z80_f & F_C) | F_H |
                              ((mem_read(l | (h << 8)) & 0x04) ? 0 : (F_Z | F_P)));
            return;
        case 0x7e: {                                      // BIT 7,(HL): X, Y = 0
            int value = mem_read(l | (h << 8)) & 0x80;
            z80_f = (uint8_t)((z80_f & F_C) | F_H | value | (value ? 0 : (F_Z | F_P)));
            return;
        }
        case 0x96: {                                      // RES 2,(HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            mem_write(addr, (uint8_t)(mem_read(addr) & ~0x04));
            return;
        }
        case 0xb4: h &= (uint8_t)~0x40; return;           // RES 6,H
        case 0xf4: h |= 0x40; return;                     // SET 6,H
        default: break;
    }

    int bit_number = (opcode >> 3) & 0x07;
    int reg_code = opcode & 0x07;

    if (opcode < 0x40) {
        uint8_t value = cb_read_reg(reg_code);
        cb_write_reg(reg_code, cb_shift(bit_number, value));
    } else if (opcode < 0x80) {
        // S, Y, X: the tested bit itself when it is bit 7, 5 or 3.
        int value = cb_read_reg(reg_code) & (1 << bit_number);
        z80_f = (uint8_t)((z80_f & F_C) | F_H | (value & (F_S | F_Y | F_X)) |
                          (value ? 0 : (F_Z | F_P)));
    } else if (opcode < 0xc0) {
        cb_write_reg(reg_code, (uint8_t)(cb_read_reg(reg_code) & ~(1 << bit_number)));
    } else {
        cb_write_reg(reg_code, (uint8_t)(cb_read_reg(reg_code) | (1 << bit_number)));
    }
}

static inline int signed_offset(uint8_t raw) {
    return (raw & 0x80) ? (int)raw - 0x100 : (int)raw;
}

static inline int decode_ed_instruction(int opcode) {
    switch (opcode) {
        case 0x4d:
            pc = (pop_word() - 1) & 0xffff;
            break;
        case 0x61:
            z80_io_write((b << 8) | c, h);
            break;
        case 0x69:
            z80_io_write((b << 8) | c, l);
            break;
        case 0x78:
            a = do_in((b << 8) | c);
            break;
        case 0xb0:
            do_ldi();
            if (b || c) {
                cycle_counter += 5;
                pc = (pc - 2) & 0xffff;
            }
            break;
        default:
            return 0;
    }
    cycle_counter += cycle_counts_ed[opcode];
    return 1;
}

static inline int is_fast_ed_instruction(int opcode) {
    return opcode == 0x4d || opcode == 0x61 || opcode == 0x69 ||
           opcode == 0x78 || opcode == 0xb0;
}

static inline int decode_dd_instruction(int opcode) {
    switch (opcode) {
        case 0x21:
            pc = (pc + 1) & 0xffff;
            ix = mem_read(pc);
            pc = (pc + 1) & 0xffff;
            ix |= mem_read(pc) << 8;
            break;
        case 0x4e: {
            pc = (pc + 1) & 0xffff;
            c = mem_read((ix + signed_offset(mem_read(pc))) & 0xffff);
            break;
        }
        case 0x66: {
            pc = (pc + 1) & 0xffff;
            h = mem_read((ix + signed_offset(mem_read(pc))) & 0xffff);
            break;
        }
        case 0x6e: {
            pc = (pc + 1) & 0xffff;
            l = mem_read((ix + signed_offset(mem_read(pc))) & 0xffff);
            break;
        }
        case 0x77: {
            pc = (pc + 1) & 0xffff;
            mem_write((ix + signed_offset(mem_read(pc))) & 0xffff, a);
            break;
        }
        case 0x7e: {
            pc = (pc + 1) & 0xffff;
            a = mem_read((ix + signed_offset(mem_read(pc))) & 0xffff);
            break;
        }
        case 0xe1:
            ix = pop_word();
            break;
        case 0xe5:
            push_word(ix);
            break;
        default:
            return 0;
    }
    cycle_counter += cycle_counts_dd[opcode];
    return 1;
}

static inline int is_fast_dd_instruction(int opcode) {
    switch (opcode) {
        case 0x21:
        case 0x4e:
        case 0x66:
        case 0x6e:
        case 0x77:
        case 0x7e:
        case 0xe1:
        case 0xe5:
            return 1;
        default:
            return 0;
    }
}

// Shorthands for the main switch. PC points at the opcode; the caller adds
// cycle_counts[opcode] and steps PC past the last byte read.
#define HL (l | (h << 8))
#define FETCH8() (pc = (pc + 1) & 0xffff, mem_read(pc))
#define INC_PAIR(hi, lo) do { int v_ = ((lo) | ((hi) << 8)) + 1; lo = v_ & 0xff; hi = (v_ >> 8) & 0xff; } while (0)
#define DEC_PAIR(hi, lo) do { int v_ = ((lo) | ((hi) << 8)) - 1; lo = v_ & 0xff; hi = (v_ >> 8) & 0xff; } while (0)
#define CC_NZ (!(z80_f & F_Z))
#define CC_Z  (z80_f & F_Z)
#define CC_NC (!(z80_f & F_C))
#define CC_C  (z80_f & F_C)
#define CC_PO (!(z80_f & F_P))
#define CC_PE (z80_f & F_P)
#define CC_P  (!(z80_f & F_S))
#define CC_M  (z80_f & F_S)

// One instruction from its first opcode byte: every unprefixed opcode in one
// switch (the rare ones through z80_exec_table), CB/ED/DD/FD on their paths.
static inline __attribute__((always_inline)) void execute(int opcode) {
    switch (opcode) {
    case 0x00: break;                                       // NOP
    case 0x76: halted = 1; break;                           // HALT
    case 0x40 ... 0x75: case 0x77 ... 0x7f: decode_ld_register(opcode); break;
    case 0x80 ... 0xbf: decode_alu_register(opcode); break;

    // 8-bit loads with immediates and through BC/DE/(nn)
    case 0x06: b = FETCH8(); break;
    case 0x0e: c = FETCH8(); break;
    case 0x16: d = FETCH8(); break;
    case 0x1e: e = FETCH8(); break;
    case 0x26: h = FETCH8(); break;
    case 0x2e: l = FETCH8(); break;
    case 0x36: { int v = FETCH8(); mem_write(HL, v); break; }
    case 0x3e: a = FETCH8(); break;
    case 0x02: mem_write(c | (b << 8), a); break;
    case 0x12: mem_write(e | (d << 8), a); break;
    case 0x0a: a = mem_read(c | (b << 8)); break;
    case 0x1a: a = mem_read(e | (d << 8)); break;
    case 0x32: { int lo = FETCH8(); int address = lo | (FETCH8() << 8);
                 mem_write(address, a); break; }
    case 0x3a: { int lo = FETCH8(); int address = lo | (FETCH8() << 8);
                 a = mem_read(address); break; }

    // 16-bit loads
    case 0x01: c = FETCH8(); b = FETCH8(); break;
    case 0x11: e = FETCH8(); d = FETCH8(); break;
    case 0x21: l = FETCH8(); h = FETCH8(); break;
    case 0x31: { int lo = FETCH8(); sp = lo | (FETCH8() << 8); break; }
    case 0x22: { int lo = FETCH8(); int address = lo | (FETCH8() << 8);
                 mem_write(address, l); mem_write((address + 1) & 0xffff, h); break; }
    case 0x2a: { int lo = FETCH8(); int address = lo | (FETCH8() << 8);
                 l = mem_read(address); h = mem_read((address + 1) & 0xffff); break; }
    case 0xf9: sp = HL; break;
    case 0xc1: { int v = pop_word(); c = v & 0xff; b = (v >> 8) & 0xff; break; }
    case 0xd1: { int v = pop_word(); e = v & 0xff; d = (v >> 8) & 0xff; break; }
    case 0xe1: { int v = pop_word(); l = v & 0xff; h = (v >> 8) & 0xff; break; }
    case 0xf1: { int v = pop_word(); z80_f = (uint8_t)v; a = (v >> 8) & 0xff; break; }
    case 0xc5: push_word(c | (b << 8)); break;
    case 0xd5: push_word(e | (d << 8)); break;
    case 0xe5: push_word(HL); break;
    case 0xf5: push_word(z80_f | (a << 8)); break;
    case 0xeb: { int t = d; d = h; h = t; t = e; e = l; l = t; break; }
    case 0xe3: { int t = mem_read(sp); mem_write(sp, l); l = t;
                 t = mem_read((sp + 1) & 0xffff); mem_write((sp + 1) & 0xffff, h); h = t; break; }

    // 8-bit INC/DEC
    case 0x04: b = do_inc(b); break;
    case 0x0c: c = do_inc(c); break;
    case 0x14: d = do_inc(d); break;
    case 0x1c: e = do_inc(e); break;
    case 0x24: h = do_inc(h); break;
    case 0x2c: l = do_inc(l); break;
    case 0x34: { int address = HL; mem_write(address, do_inc(mem_read(address))); break; }
    case 0x3c: a = do_inc(a); break;
    case 0x05: b = do_dec(b); break;
    case 0x0d: c = do_dec(c); break;
    case 0x15: d = do_dec(d); break;
    case 0x1d: e = do_dec(e); break;
    case 0x25: h = do_dec(h); break;
    case 0x2d: l = do_dec(l); break;
    case 0x35: { int address = HL; mem_write(address, do_dec(mem_read(address))); break; }
    case 0x3d: a = do_dec(a); break;

    // 16-bit arithmetic
    case 0x03: INC_PAIR(b, c); break;
    case 0x13: INC_PAIR(d, e); break;
    case 0x23: INC_PAIR(h, l); break;
    case 0x33: sp = (sp + 1) & 0xffff; break;
    case 0x0b: DEC_PAIR(b, c); break;
    case 0x1b: DEC_PAIR(d, e); break;
    case 0x2b: DEC_PAIR(h, l); break;
    case 0x3b: sp = (sp - 1) & 0xffff; break;
    case 0x09: do_hl_add(c | (b << 8)); break;
    case 0x19: do_hl_add(e | (d << 8)); break;
    case 0x29: do_hl_add(HL); break;
    case 0x39: do_hl_add(sp); break;

    // ALU with an immediate
    case 0xc6: do_add(FETCH8()); break;
    case 0xce: do_adc(FETCH8()); break;
    case 0xd6: do_sub(FETCH8()); break;
    case 0xde: do_sbc(FETCH8()); break;
    case 0xe6: do_and(FETCH8()); break;
    case 0xee: do_xor(FETCH8()); break;
    case 0xf6: do_or(FETCH8()); break;
    case 0xfe: do_cp(FETCH8()); break;

    // Jumps, calls, returns
    case 0x10:                                              // DJNZ
        b = (b - 1) & 0xff;
        if (b != 0) {
            cycle_counter += 5;
            pc = (pc + get_signed_offset_byte(mem_read((pc + 1) & 0xffff)) + 1) & 0xffff;
        } else {
            pc = (pc + 1) & 0xffff;
        }
        break;
    case 0x18: pc = (pc + get_signed_offset_byte(mem_read((pc + 1) & 0xffff)) + 1) & 0xffff; break;
    case 0x20: do_conditional_relative_jump(CC_NZ); break;
    case 0x28: do_conditional_relative_jump(CC_Z); break;
    case 0x30: do_conditional_relative_jump(CC_NC); break;
    case 0x38: do_conditional_relative_jump(CC_C); break;
    case 0xc3: pc = (mem_read((pc + 1) & 0xffff) | (mem_read((pc + 2) & 0xffff) << 8)) - 1;
               pc &= 0xffff; break;
    case 0xc2: do_conditional_absolute_jump(CC_NZ); break;
    case 0xca: do_conditional_absolute_jump(CC_Z); break;
    case 0xd2: do_conditional_absolute_jump(CC_NC); break;
    case 0xda: do_conditional_absolute_jump(CC_C); break;
    case 0xe2: do_conditional_absolute_jump(CC_PO); break;
    case 0xea: do_conditional_absolute_jump(CC_PE); break;
    case 0xf2: do_conditional_absolute_jump(CC_P); break;
    case 0xfa: do_conditional_absolute_jump(CC_M); break;
    case 0xe9: pc = (HL - 1) & 0xffff; break;
    case 0xcd: push_word((pc + 3) & 0xffff);
               pc = (mem_read((pc + 1) & 0xffff) | (mem_read((pc + 2) & 0xffff) << 8)) - 1;
               pc &= 0xffff; break;
    case 0xc4: do_conditional_call(CC_NZ); break;
    case 0xcc: do_conditional_call(CC_Z); break;
    case 0xd4: do_conditional_call(CC_NC); break;
    case 0xdc: do_conditional_call(CC_C); break;
    case 0xe4: do_conditional_call(CC_PO); break;
    case 0xec: do_conditional_call(CC_PE); break;
    case 0xf4: do_conditional_call(CC_P); break;
    case 0xfc: do_conditional_call(CC_M); break;
    case 0xc9: pc = (pop_word() - 1) & 0xffff; break;
    case 0xc0: do_conditional_return(CC_NZ); break;
    case 0xc8: do_conditional_return(CC_Z); break;
    case 0xd0: do_conditional_return(CC_NC); break;
    case 0xd8: do_conditional_return(CC_C); break;
    case 0xe0: do_conditional_return(CC_PO); break;
    case 0xe8: do_conditional_return(CC_PE); break;
    case 0xf0: do_conditional_return(CC_P); break;
    case 0xf8: do_conditional_return(CC_M); break;
    case 0xc7: case 0xcf: case 0xd7: case 0xdf:
    case 0xe7: case 0xef: case 0xf7: case 0xff: do_reset(opcode & 0x38); break;

    // I/O and interrupts
    case 0xd3: { int port = FETCH8(); z80_io_write((a << 8) | port, a); break; }
    case 0xdb: { int port = FETCH8(); a = io_read((a << 8) | port); break; }
    case 0xf3: do_delayed_di = 1; break;
    case 0xfb: do_delayed_ei = 1; break;

    // Prefixes: their own cycle tables, no base count.
    case 0xcb: {
        r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
        int cb_opcode = FETCH8();
#if PICOM8_Z80_OPCODE_HISTOGRAM
        ++cb_opcode_histogram[cb_opcode & 0xff];
#endif
        decode_cb_instruction(cb_opcode);
        cycle_counter += cycle_counts_cb[cb_opcode];
        return;
    }
    case 0xed: {
        int ed_opcode = mem_read((pc + 1) & 0xffff);
        if (is_fast_ed_instruction(ed_opcode)) {
            r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
            pc = (pc + 1) & 0xffff;
#if PICOM8_Z80_OPCODE_HISTOGRAM
            ++ed_opcode_histogram[ed_opcode & 0xff];
#endif
            (void)decode_ed_instruction(ed_opcode);
            return;
        }
        z80_exec_table(opcode);
        break;
    }
    case 0xdd: {
        int dd_opcode = mem_read((pc + 1) & 0xffff);
        if (is_fast_dd_instruction(dd_opcode)) {
            r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
            pc = (pc + 1) & 0xffff;
#if PICOM8_Z80_OPCODE_HISTOGRAM
            ++dd_opcode_histogram[dd_opcode & 0xff];
#endif
            (void)decode_dd_instruction(dd_opcode);
            return;
        }
        z80_exec_table(opcode);
        break;
    }

    // Rare ones: EX AF,AF', EXX, rotates of A, DAA, CPL, SCF, CCF, FD prefix.
    default: z80_exec_table(opcode); break;
    }
    cycle_counter += cycle_counts[opcode];
}

// IM0: the interrupting device puts one opcode on the bus. Runs once per
// IM0 interrupt, so it stays in flash and out of the SRAM overlay.
__attribute__((noinline)) void decode_instruction(int opcode) {
    if (opcode == 0x76) halted = 1;
    else if (opcode >= 0x40 && opcode < 0x80) decode_ld_register(opcode);
    else if (opcode >= 0x80 && opcode < 0xc0) decode_alu_register(opcode);
    else z80_exec_table(opcode);
    cycle_counter += cycle_counts[opcode];
}

// =====================================================================
// Veřejné API (reset, init and state access are rare: they stay in flash)
// =====================================================================
// Reset nastaví celý procesor do pevného stavu.
//
// Skutečný Z80 po resetu zaručuje jen PC = 0, I = 0, R = 0, IFF1/IFF2 = 0
// a IM 0; ostatní registry nechává, jak byly. Emulátor ale resetem
// nahrazuje i zapnutí stroje (studený reset v menu, nahrání BIN), a ten
// musí dát pokaždé stejný stroj. Dřív se tu nulovaly jen A, F a R:
// IX, IY, BC, DE, HL, alternativní sada i registr I přežívaly z běhu
// předchozího programu, takže stroj po resetu nebyl stejný jako po
// zapnutí (globály začínají na nule).
//
// SP zůstává 0xDFF0 jako dosud — tutéž hodnotu má i počáteční
// inicializace globálu, takže zapnutí a reset se shodují.
static void reset_impl(void) {
    pc = 0x0000; sp = 0xdff0;
    a = b = c = d = e = h = l = 0;
    a_prime = b_prime = c_prime = d_prime = e_prime = h_prime = l_prime = 0;
    ix = 0; iy = 0;
    i = 0; r = 0;
    set_flags_register(0);
    set_flags_prime(0);
    imode = 0; iff1 = 0; iff2 = 0;
    halted = 0; do_delayed_di = 0; do_delayed_ei = 0;
    cycle_counter = 0;
}

int PICOM8_Z80_FUNC(z80_run_instruction)(void) {
    if (!halted) {
        int doing_delayed_di = 0, doing_delayed_ei = 0;
        if (do_delayed_di) { do_delayed_di = 0; doing_delayed_di = 1; }
        else if (do_delayed_ei) { do_delayed_ei = 0; doing_delayed_ei = 1; }
        r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
        int opcode = mem_read(pc);
#if PICOM8_Z80_OPCODE_HISTOGRAM
        ++opcode_histogram[opcode & 0xff];
#endif
#if PICOM8_Z80_COLLECT_FRAME_STATS
        ++frame_stats.instructions;
        if (opcode == 0xCB) ++frame_stats.cb_prefixes;
        else if (opcode == 0xED) ++frame_stats.ed_prefixes;
        else if (opcode == 0xDD) ++frame_stats.dd_prefixes;
        else if (opcode == 0xFD) ++frame_stats.fd_prefixes;
#endif
        execute(opcode);
        pc = (pc + 1) & 0xffff;
        if (doing_delayed_di) { iff1 = 0; iff2 = 0; }
        else if (doing_delayed_ei) { iff1 = 1; iff2 = 1; }
        int retval = cycle_counter;
        cycle_counter = 0;
        return retval;
    } else {
        r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
#if PICOM8_Z80_COLLECT_FRAME_STATS
        ++frame_stats.halt_ticks;
#endif
        return 4;
    }
}

void PICOM8_Z80_FUNC(z80_interrupt)(int non_maskable, int data) {
    if (non_maskable) {
        r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
        halted = 0;
        iff2 = iff1;
        iff1 = 0;
        push_word(pc);
        pc = 0x66;
        cycle_counter += 11;
    } else if (iff1) {
        r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
        halted = 0;
        iff1 = 0; iff2 = 0;
        if (imode == 0) {
            pc = (pc - 1) & 0xffff;
            decode_instruction(data);
            pc = (pc + 1) & 0xffff;
            cycle_counter += 2;
        } else if (imode == 1) {
            push_word(pc);
            pc = 0x38;
            cycle_counter += 13;
        } else if (imode == 2) {
            push_word(pc);
            int vector_address = ((i << 8) | data);
            pc = mem_read(vector_address) |
                 (mem_read((vector_address + 1) & 0xffff) << 8);
            cycle_counter += 19;
        }
    }
}

void z80_reset(void) { reset_impl(); }

void z80_init(uint8_t (*mr)(uint16_t), void (*mw)(uint16_t, uint8_t),
              uint8_t (*ir)(uint16_t), void (*iw)(uint16_t, uint8_t)) {
    mem_read = mr; mem_write = mw; io_read = ir; io_write = iw;
    io_write_fast = 0;
    for (int v = 0; v < 256; ++v) {
        z80_sz53[v] = (uint8_t)((v & (F_S | F_Y | F_X)) | (v ? 0 : F_Z));
        z80_sz53p[v] = (uint8_t)(z80_sz53[v] | (get_parity(v) ? F_P : 0));
    }
    z80_init_tables();
    reset_impl();
}

void z80_set_fast_io_write(z80_fast_io_write_t fast_write) {
    io_write_fast = fast_write;
}

void z80_get_state(z80_state_t *s) {
    s->a=a; s->b=b; s->c=c; s->d=d; s->e=e; s->h=h; s->l=l;
    s->f = get_flags_register();
    s->a_prime=a_prime; s->b_prime=b_prime; s->c_prime=c_prime;
    s->d_prime=d_prime; s->e_prime=e_prime; s->h_prime=h_prime; s->l_prime=l_prime;
    s->f_prime = get_flags_prime();
    s->ix=ix; s->iy=iy; s->i=i; s->r=r; s->sp=sp; s->pc=pc;
    s->imode=imode; s->iff1=iff1; s->iff2=iff2; s->halted=halted;
}
void z80_set_state(const z80_state_t *s) {
    a=s->a; b=s->b; c=s->c; d=s->d; e=s->e; h=s->h; l=s->l;
    set_flags_register(s->f);
    a_prime=s->a_prime; b_prime=s->b_prime; c_prime=s->c_prime;
    d_prime=s->d_prime; e_prime=s->e_prime; h_prime=s->h_prime; l_prime=s->l_prime;
    set_flags_prime(s->f_prime);
    ix=s->ix; iy=s->iy; i=s->i; r=s->r; sp=s->sp; pc=s->pc;
    imode=s->imode; iff1=s->iff1; iff2=s->iff2; halted=s->halted;
    // JS setState nuluje i tyto — jinak se zpožděné EI/DI přenese mezi stavy
    do_delayed_di = 0; do_delayed_ei = 0; cycle_counter = 0;
}

// --- lehké přístupy pro smyčku stroje (hot path) ---
void z80_get_snapshot_state(z80_snapshot_state_t *s) {
    z80_get_state(&s->registers);
    s->delayed_di = do_delayed_di;
    s->delayed_ei = do_delayed_ei;
    s->cycle_counter = cycle_counter;
}

void z80_set_snapshot_state(const z80_snapshot_state_t *s) {
    z80_set_state(&s->registers);
    do_delayed_di = s->delayed_di;
    do_delayed_ei = s->delayed_ei;
    cycle_counter = s->cycle_counter;
}

int PICOM8_Z80_FUNC(z80_get_pc)(void) { return pc; }
int PICOM8_Z80_FUNC(z80_get_iff1)(void) { return iff1; }
int PICOM8_Z80_FUNC(z80_pending_delayed_ei)(void) { return do_delayed_ei; }
void z80_take_frame_stats(z80_frame_stats_t *s) {
#if PICOM8_Z80_COLLECT_FRAME_STATS
    *s = frame_stats;
    memset(&frame_stats, 0, sizeof(frame_stats));
#else
    memset(s, 0, sizeof(*s));
#endif
}

#if PICOM8_Z80_OPCODE_HISTOGRAM
void PICOM8_Z80_FUNC(z80_take_opcode_histogram)(uint32_t counts[256]) {
    memcpy(counts, opcode_histogram, sizeof(opcode_histogram));
    memset(opcode_histogram, 0, sizeof(opcode_histogram));
}

void PICOM8_Z80_FUNC(z80_take_prefix_histogram)(uint8_t prefix, uint32_t counts[256]) {
    uint32_t *src = NULL;
    if (prefix == 0xcb) src = cb_opcode_histogram;
    else if (prefix == 0xed) src = ed_opcode_histogram;
    else if (prefix == 0xdd) src = dd_opcode_histogram;
    else if (prefix == 0xfd) src = fd_opcode_histogram;

    if (src) {
        memcpy(counts, src, sizeof(opcode_histogram));
        memset(src, 0, sizeof(opcode_histogram));
    } else {
        memset(counts, 0, sizeof(opcode_histogram));
    }
}
#endif
