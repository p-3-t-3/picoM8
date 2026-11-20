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
z80_flags_t flags, flags_prime;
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
Z80Fn instructions[256];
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

int PICOM8_Z80_FUNC(get_flags_register)(void) {
    return (flags.S << 7) | (flags.Z << 6) | (flags.Y << 5) | (flags.H << 4) |
           (flags.X << 3) | (flags.P << 2) | (flags.N << 1) | (flags.C);
}
int PICOM8_Z80_FUNC(get_flags_prime)(void) {
    return (flags_prime.S << 7) | (flags_prime.Z << 6) | (flags_prime.Y << 5) |
           (flags_prime.H << 4) | (flags_prime.X << 3) | (flags_prime.P << 2) |
           (flags_prime.N << 1) | (flags_prime.C);
}
void PICOM8_Z80_FUNC(set_flags_register)(int operand) {
    flags.S = (operand & 0x80) >> 7;
    flags.Z = (operand & 0x40) >> 6;
    flags.Y = (operand & 0x20) >> 5;
    flags.H = (operand & 0x10) >> 4;
    flags.X = (operand & 0x08) >> 3;
    flags.P = (operand & 0x04) >> 2;
    flags.N = (operand & 0x02) >> 1;
    flags.C = (operand & 0x01);
}
void PICOM8_Z80_FUNC(set_flags_prime)(int operand) {
    flags_prime.S = (operand & 0x80) >> 7;
    flags_prime.Z = (operand & 0x40) >> 6;
    flags_prime.Y = (operand & 0x20) >> 5;
    flags_prime.H = (operand & 0x10) >> 4;
    flags_prime.X = (operand & 0x08) >> 3;
    flags_prime.P = (operand & 0x04) >> 2;
    flags_prime.N = (operand & 0x02) >> 1;
    flags_prime.C = (operand & 0x01);
}
void PICOM8_Z80_FUNC(update_xy_flags)(int result) {
    flags.Y = (result & 0x20) >> 5;
    flags.X = (result & 0x08) >> 3;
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

void PICOM8_Z80_FUNC(do_add)(uint8_t operand) {
    int result = a + operand;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = (((operand & 0x0f) + (a & 0x0f)) & 0x10) ? 1 : 0;
    flags.P = ((a & 0x80) == (operand & 0x80)) && ((a & 0x80) != (result & 0x80)) ? 1 : 0;
    flags.N = 0;
    flags.C = (result & 0x100) ? 1 : 0;
    a = result & 0xff;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_adc)(uint8_t operand) {
    int result = a + operand + flags.C;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = (((operand & 0x0f) + (a & 0x0f) + flags.C) & 0x10) ? 1 : 0;
    flags.P = ((a & 0x80) == (operand & 0x80)) && ((a & 0x80) != (result & 0x80)) ? 1 : 0;
    flags.N = 0;
    flags.C = (result & 0x100) ? 1 : 0;
    a = result & 0xff;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_sub)(uint8_t operand) {
    int result = a - operand;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = (((a & 0x0f) - (operand & 0x0f)) & 0x10) ? 1 : 0;
    flags.P = ((a & 0x80) != (operand & 0x80)) && ((a & 0x80) != (result & 0x80)) ? 1 : 0;
    flags.N = 1;
    flags.C = (result & 0x100) ? 1 : 0;
    a = result & 0xff;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_sbc)(uint8_t operand) {
    int result = a - operand - flags.C;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = (((a & 0x0f) - (operand & 0x0f) - flags.C) & 0x10) ? 1 : 0;
    flags.P = ((a & 0x80) != (operand & 0x80)) && ((a & 0x80) != (result & 0x80)) ? 1 : 0;
    flags.N = 1;
    flags.C = (result & 0x100) ? 1 : 0;
    a = result & 0xff;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_cp)(uint8_t operand) {
    int temp = a;
    do_sub(operand);
    a = temp;
    update_xy_flags(operand);
}
void PICOM8_Z80_FUNC(do_and)(uint8_t operand) {
    a &= operand & 0xff;
    flags.S = (a & 0x80) ? 1 : 0;
    flags.Z = !a ? 1 : 0;
    flags.H = 1;
    flags.P = get_parity(a);
    flags.N = 0;
    flags.C = 0;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_or)(uint8_t operand) {
    a = (operand | a) & 0xff;
    flags.S = (a & 0x80) ? 1 : 0;
    flags.Z = !a ? 1 : 0;
    flags.H = 0;
    flags.P = get_parity(a);
    flags.N = 0;
    flags.C = 0;
    update_xy_flags(a);
}
void PICOM8_Z80_FUNC(do_xor)(uint8_t operand) {
    a = (operand ^ a) & 0xff;
    flags.S = (a & 0x80) ? 1 : 0;
    flags.Z = !a ? 1 : 0;
    flags.H = 0;
    flags.P = get_parity(a);
    flags.N = 0;
    flags.C = 0;
    update_xy_flags(a);
}
uint8_t PICOM8_Z80_FUNC(do_inc)(uint8_t operand) {
    int result = operand + 1;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = ((operand & 0x0f) == 0x0f) ? 1 : 0;
    flags.P = (operand == 0x7f) ? 1 : 0;
    flags.N = 0;
    result &= 0xff;
    update_xy_flags(result);
    return result;
}
uint8_t PICOM8_Z80_FUNC(do_dec)(uint8_t operand) {
    int result = operand - 1;
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = !(result & 0xff) ? 1 : 0;
    flags.H = ((operand & 0x0f) == 0x00) ? 1 : 0;
    flags.P = (operand == 0x80) ? 1 : 0;
    flags.N = 1;
    result &= 0xff;
    update_xy_flags(result);
    return result;
}
void PICOM8_Z80_FUNC(do_hl_add)(int operand) {
    int hl = l | (h << 8), result = hl + operand;
    flags.N = 0;
    flags.C = (result & 0x10000) ? 1 : 0;
    flags.H = (((hl & 0x0fff) + (operand & 0x0fff)) & 0x1000) ? 1 : 0;
    l = result & 0xff;
    h = (result & 0xff00) >> 8;
    update_xy_flags(h);
}
void PICOM8_Z80_FUNC(do_hl_adc)(int operand) {
    operand += flags.C;
    int hl = l | (h << 8), result = hl + operand;
    flags.S = (result & 0x8000) ? 1 : 0;
    flags.Z = !(result & 0xffff) ? 1 : 0;
    flags.H = (((hl & 0x0fff) + (operand & 0x0fff)) & 0x1000) ? 1 : 0;
    flags.P = ((hl & 0x8000) == (operand & 0x8000)) && ((result & 0x8000) != (hl & 0x8000)) ? 1 : 0;
    flags.N = 0;
    flags.C = (result & 0x10000) ? 1 : 0;
    l = result & 0xff;
    h = (result >> 8) & 0xff;
    update_xy_flags(h);
}
void PICOM8_Z80_FUNC(do_hl_sbc)(int operand) {
    operand += flags.C;
    int hl = l | (h << 8), result = hl - operand;
    flags.S = (result & 0x8000) ? 1 : 0;
    flags.Z = !(result & 0xffff) ? 1 : 0;
    flags.H = (((hl & 0x0fff) - (operand & 0x0fff)) & 0x1000) ? 1 : 0;
    flags.P = ((hl & 0x8000) != (operand & 0x8000)) && ((result & 0x8000) != (hl & 0x8000)) ? 1 : 0;
    flags.N = 1;
    flags.C = (result & 0x10000) ? 1 : 0;
    l = result & 0xff;
    h = (result >> 8) & 0xff;
    update_xy_flags(h);
}
uint8_t PICOM8_Z80_FUNC(do_in)(int port) {
    int result = io_read(port);
    flags.S = (result & 0x80) ? 1 : 0;
    flags.Z = result ? 0 : 1;
    flags.H = 0;
    flags.P = get_parity(result) ? 1 : 0;
    flags.N = 0;
    update_xy_flags(result);
    return result;
}
void PICOM8_Z80_FUNC(do_neg)(void) {
    if (a != 0x80) {
        a = get_signed_offset_byte(a);
        a = (-a) & 0xff;
    }
    flags.S = (a & 0x80) ? 1 : 0;
    flags.Z = !a ? 1 : 0;
    flags.H = (((-a) & 0x0f) > 0) ? 1 : 0;
    flags.P = (a == 0x80) ? 1 : 0;
    flags.N = 1;
    flags.C = a ? 1 : 0;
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
    flags.H = 0;
    flags.P = (c || b) ? 1 : 0;
    flags.N = 0;
    flags.Y = ((a + read_value) & 0x02) >> 1;
    flags.X = ((a + read_value) & 0x08) >> 3;
}
void PICOM8_Z80_FUNC(do_cpi)(void) {
    int temp_carry = flags.C;
    int read_value = mem_read(l | (h << 8));
    do_cp(read_value);
    flags.C = temp_carry;
    flags.Y = ((a - read_value - flags.H) & 0x02) >> 1;
    flags.X = ((a - read_value - flags.H) & 0x08) >> 3;
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    flags.P = result ? 1 : 0;
}
void PICOM8_Z80_FUNC(do_ini)(void) {
    b = do_dec(b);
    mem_write(l | (h << 8), io_read((b << 8) | c));
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    flags.N = 1;
}
void PICOM8_Z80_FUNC(do_outi)(void) {
    z80_io_write((b << 8) | c, mem_read(l | (h << 8)));
    int result = (l | (h << 8)) + 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    b = do_dec(b);
    flags.N = 1;
}
void PICOM8_Z80_FUNC(do_ldd)(void) {
    flags.N = 0; flags.H = 0;
    int read_value = mem_read(l | (h << 8));
    mem_write(e | (d << 8), read_value);
    int result = (e | (d << 8)) - 1;
    e = result & 0xff; d = (result & 0xff00) >> 8;
    result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    flags.P = (c || b) ? 1 : 0;
    flags.Y = ((a + read_value) & 0x02) >> 1;
    flags.X = ((a + read_value) & 0x08) >> 3;
}
void PICOM8_Z80_FUNC(do_cpd)(void) {
    int temp_carry = flags.C;
    int read_value = mem_read(l | (h << 8));
    do_cp(read_value);
    flags.C = temp_carry;
    flags.Y = ((a - read_value - flags.H) & 0x02) >> 1;
    flags.X = ((a - read_value - flags.H) & 0x08) >> 3;
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    result = (c | (b << 8)) - 1;
    c = result & 0xff; b = (result & 0xff00) >> 8;
    flags.P = result ? 1 : 0;
}
void PICOM8_Z80_FUNC(do_ind)(void) {
    b = do_dec(b);
    mem_write(l | (h << 8), io_read((b << 8) | c));
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    flags.N = 1;
}
void PICOM8_Z80_FUNC(do_outd)(void) {
    z80_io_write((b << 8) | c, mem_read(l | (h << 8)));
    int result = (l | (h << 8)) - 1;
    l = result & 0xff; h = (result & 0xff00) >> 8;
    b = do_dec(b);
    flags.N = 1;
}
uint8_t PICOM8_Z80_FUNC(do_rlc)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = (operand & 0x80) >> 7;
    operand = ((operand << 1) | flags.C) & 0xff;
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_rrc)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = operand & 1;
    operand = ((operand >> 1) & 0x7f) | (flags.C << 7);
    flags.Z = !(operand & 0xff) ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand & 0xff;
}
uint8_t PICOM8_Z80_FUNC(do_rl)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    int temp = flags.C;
    flags.C = (operand & 0x80) >> 7;
    operand = ((operand << 1) | temp) & 0xff;
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_rr)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    int temp = flags.C;
    flags.C = operand & 1;
    operand = ((operand >> 1) & 0x7f) | (temp << 7);
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_sla)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = (operand & 0x80) >> 7;
    operand = (operand << 1) & 0xff;
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_sra)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = operand & 1;
    operand = ((operand >> 1) & 0x7f) | (operand & 0x80);
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_sll)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = (operand & 0x80) >> 7;
    operand = ((operand << 1) & 0xff) | 1;
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = (operand & 0x80) ? 1 : 0;
    update_xy_flags(operand);
    return operand;
}
uint8_t PICOM8_Z80_FUNC(do_srl)(uint8_t operand) {
    flags.N = 0; flags.H = 0;
    flags.C = operand & 1;
    operand = (operand >> 1) & 0x7f;
    flags.Z = !operand ? 1 : 0;
    flags.P = get_parity(operand);
    flags.S = 0;
    update_xy_flags(operand);
    return operand;
}
void PICOM8_Z80_FUNC(do_ix_add)(int operand) {
    flags.N = 0;
    int result = ix + operand;
    flags.C = (result & 0x10000) ? 1 : 0;
    flags.H = (((ix & 0xfff) + (operand & 0xfff)) & 0x1000) ? 1 : 0;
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

static inline void decode_cb_instruction(int opcode) {
    switch (opcode) {
        case 0x16: {                                      // RL (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            uint8_t value = mem_read(addr);
            int old_carry = flags.C;
            flags.N = 0;
            flags.H = 0;
            flags.C = (value & 0x80) >> 7;
            value = (uint8_t)((value << 1) | old_carry);
            flags.Z = value ? 0 : 1;
            flags.P = get_parity(value);
            flags.S = (value & 0x80) ? 1 : 0;
            update_xy_flags(value);
            mem_write(addr, value);
            return;
        }
        case 0x1e: {                                      // RR (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            uint8_t value = mem_read(addr);
            int old_carry = flags.C;
            flags.N = 0;
            flags.H = 0;
            flags.C = value & 1;
            value = (uint8_t)(((value >> 1) & 0x7f) | (old_carry << 7));
            flags.Z = value ? 0 : 1;
            flags.P = get_parity(value);
            flags.S = (value & 0x80) ? 1 : 0;
            update_xy_flags(value);
            mem_write(addr, value);
            return;
        }
        case 0x3e: {                                      // SRL (HL)
            uint16_t addr = (uint16_t)(l | (h << 8));
            uint8_t value = mem_read(addr);
            flags.N = 0;
            flags.H = 0;
            flags.C = value & 1;
            value = (uint8_t)((value >> 1) & 0x7f);
            flags.Z = value ? 0 : 1;
            flags.P = get_parity(value);
            flags.S = 0;
            update_xy_flags(value);
            mem_write(addr, value);
            return;
        }
        case 0x56: {                                      // BIT 2,(HL)
            int value = mem_read(l | (h << 8));
            flags.Z = (value & 0x04) ? 0 : 1;
            flags.N = 0;
            flags.H = 1;
            flags.P = flags.Z;
            flags.S = 0;
            flags.Y = 0;
            flags.X = 0;
            return;
        }
        case 0x6f:                                        // BIT 5,A
            flags.Z = (a & 0x20) ? 0 : 1;
            flags.N = 0;
            flags.H = 1;
            flags.P = flags.Z;
            flags.S = 0;
            flags.Y = flags.Z ? 0 : 1;
            flags.X = 0;
            return;
        case 0x7e: {                                      // BIT 7,(HL)
            int value = mem_read(l | (h << 8));
            flags.Z = (value & 0x80) ? 0 : 1;
            flags.N = 0;
            flags.H = 1;
            flags.P = flags.Z;
            flags.S = flags.Z ? 0 : 1;
            flags.Y = 0;
            flags.X = 0;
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
        int value = cb_read_reg(reg_code);
        flags.Z = !(value & (1 << bit_number)) ? 1 : 0;
        flags.N = 0;
        flags.H = 1;
        flags.P = flags.Z;
        flags.S = ((bit_number == 7) && !flags.Z) ? 1 : 0;
        flags.Y = ((bit_number == 5) && !flags.Z) ? 1 : 0;
        flags.X = ((bit_number == 3) && !flags.Z) ? 1 : 0;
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

void PICOM8_Z80_FUNC(decode_instruction)(int opcode) {
    if (opcode == 0x76) {
        halted = 1;
        cycle_counter += cycle_counts[opcode];
        return;
    }
    if (opcode >= 0x40 && opcode < 0x80) {
        decode_ld_register(opcode);
        cycle_counter += cycle_counts[opcode];
        return;
    }
    if (opcode >= 0x80 && opcode < 0xc0) {
        decode_alu_register(opcode);
        cycle_counter += cycle_counts[opcode];
        return;
    }
    if (opcode == 0x10) {
        b = (b - 1) & 0xff;
        if (b != 0) {
            cycle_counter += 5;
            uint8_t raw = mem_read((pc + 1) & 0xffff);
            int offset = (raw & 0x80) ? (int)raw - 0x100 : (int)raw;
            pc = (pc + offset + 1) & 0xffff;
        } else {
            pc = (pc + 1) & 0xffff;
        }
        cycle_counter += cycle_counts[opcode];
        return;
    }
    if (opcode == 0xd3) {
        pc = (pc + 1) & 0xffff;
        z80_io_write((a << 8) | mem_read(pc), a);
        cycle_counter += cycle_counts[opcode];
        return;
    }

    int handled = 1;

    switch (opcode) {
        case 0x00: break;                                      // NOP
        case 0x01: pc = (pc + 1) & 0xffff; c = mem_read(pc);
                   pc = (pc + 1) & 0xffff; b = mem_read(pc); break;
        case 0x0c: c = do_inc(c); break;
        case 0x11: pc = (pc + 1) & 0xffff; e = mem_read(pc);
                   pc = (pc + 1) & 0xffff; d = mem_read(pc); break;
        case 0x13: { int result = (e | (d << 8)) + 1;
                     e = result & 0xff; d = (result & 0xff00) >> 8; break; }
        case 0x16: pc = (pc + 1) & 0xffff; d = mem_read(pc); break;
        case 0x18: { int offset = get_signed_offset_byte(mem_read((pc + 1) & 0xffff));
                     pc = (pc + offset + 1) & 0xffff; break; }
        case 0x19: do_hl_add(e | (d << 8)); break;
        case 0x1a: a = mem_read(e | (d << 8)); break;
        case 0x20: do_conditional_relative_jump(!flags.Z); break;
        case 0x21: pc = (pc + 1) & 0xffff; l = mem_read(pc);
                   pc = (pc + 1) & 0xffff; h = mem_read(pc); break;
        case 0x22: { pc = (pc + 1) & 0xffff; int address = mem_read(pc);
                     pc = (pc + 1) & 0xffff; address |= mem_read(pc) << 8;
                     mem_write(address, l);
                     mem_write((address + 1) & 0xffff, h); break; }
        case 0x23: { int result = (l | (h << 8)) + 1;
                     l = result & 0xff; h = (result & 0xff00) >> 8; break; }
        case 0x26: pc = (pc + 1) & 0xffff; h = mem_read(pc); break;
        case 0x28: do_conditional_relative_jump(!!flags.Z); break;
        case 0x2a: { pc = (pc + 1) & 0xffff; int address = mem_read(pc);
                     pc = (pc + 1) & 0xffff; address |= mem_read(pc) << 8;
                     l = mem_read(address);
                     h = mem_read((address + 1) & 0xffff); break; }
        case 0x2b: { int result = (l | (h << 8)) - 1;
                     l = result & 0xff; h = (result & 0xff00) >> 8; break; }
        case 0x30: do_conditional_relative_jump(!flags.C); break;
        case 0x32: { pc = (pc + 1) & 0xffff; int address = mem_read(pc);
                     pc = (pc + 1) & 0xffff; address |= mem_read(pc) << 8;
                     mem_write(address, a); break; }
        case 0x38: do_conditional_relative_jump(!!flags.C); break;
        case 0x3a: { pc = (pc + 1) & 0xffff; int address = mem_read(pc);
                     pc = (pc + 1) & 0xffff; address |= mem_read(pc) << 8;
                     a = mem_read(address); break; }
        case 0x3e: a = mem_read((pc + 1) & 0xffff); pc = (pc + 1) & 0xffff; break;
        case 0xc0: do_conditional_return(!flags.Z); break;
        case 0xc4: do_conditional_call(!flags.Z); break;
        case 0xc5: push_word(c | (b << 8)); break;
        case 0xc9: pc = (pop_word() - 1) & 0xffff; break;
        case 0xcd: push_word((pc + 3) & 0xffff);
                   pc = mem_read((pc + 1) & 0xffff) |
                        (mem_read((pc + 2) & 0xffff) << 8);
                   pc = (pc - 1) & 0xffff; break;
        case 0xcc: do_conditional_call(!!flags.Z); break;
        case 0xd0: do_conditional_return(!flags.C); break;
        case 0xd1: { int result = pop_word();
                     e = result & 0xff; d = (result & 0xff00) >> 8; break; }
        case 0xd5: push_word(e | (d << 8)); break;
        case 0xd6: pc = (pc + 1) & 0xffff; do_sub(mem_read(pc)); break;
        case 0xe1: { int result = pop_word();
                     l = result & 0xff; h = (result & 0xff00) >> 8; break; }
        case 0xe3: { int temp = mem_read(sp);
                     mem_write(sp, l);
                     l = temp;
                     temp = mem_read((sp + 1) & 0xffff);
                     mem_write((sp + 1) & 0xffff, h);
                     h = temp; break; }
        case 0xe5: push_word(l | (h << 8)); break;
        case 0xe6: pc = (pc + 1) & 0xffff; do_and(mem_read(pc)); break;
        case 0xf1: { int result = pop_word();
                     set_flags_register(result & 0xff);
                     a = (result & 0xff00) >> 8; break; }
        case 0xf5: push_word(get_flags_register() | (a << 8)); break;
        case 0xf6: pc = (pc + 1) & 0xffff; do_or(mem_read(pc)); break;
        case 0xfb: do_delayed_ei = 1; break;
        default: handled = 0; break;
    }

    if (handled) {
        cycle_counter += cycle_counts[opcode];
        return;
    }

    instructions[opcode]();
    cycle_counter += cycle_counts[opcode];
}

// =====================================================================
// Veřejné API
// =====================================================================
static void PICOM8_Z80_FUNC(reset_impl)(void) {
    sp = 0xdff0; pc = 0x0000; a = 0x00; r = 0x00;
    set_flags_register(0);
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
        if (opcode == 0x00) {
            cycle_counter += cycle_counts[0x00];
        } else if (opcode == 0x76) {
            // HALT leží uvnitř rozsahu 8bitových LD, ale LD (HL),(HL) není.
            // Bez této větve by rychlá cesta místo zastavení CPU zapsala
            // bajt zpět na (HL) a program by pokračoval dál.
            halted = 1;
            cycle_counter += cycle_counts[0x76];
        } else if (opcode >= 0x40 && opcode < 0x80) {
            decode_ld_register(opcode);
            cycle_counter += cycle_counts[opcode];
        } else if (opcode >= 0x80 && opcode < 0xc0) {
            decode_alu_register(opcode);
            cycle_counter += cycle_counts[opcode];
        } else if (opcode == 0x10) {
            b = (b - 1) & 0xff;
            if (b != 0) {
                cycle_counter += 5;
                uint8_t raw = mem_read((pc + 1) & 0xffff);
                int offset = (raw & 0x80) ? (int)raw - 0x100 : (int)raw;
                pc = (pc + offset + 1) & 0xffff;
            } else {
                pc = (pc + 1) & 0xffff;
            }
            cycle_counter += cycle_counts[0x10];
        } else if (opcode == 0xd3) {
            pc = (pc + 1) & 0xffff;
            z80_io_write((a << 8) | mem_read(pc), a);
            cycle_counter += cycle_counts[0xd3];
        } else if (opcode == 0xcb) {
            r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
            pc = (pc + 1) & 0xffff;
            int cb_opcode = mem_read(pc);
#if PICOM8_Z80_OPCODE_HISTOGRAM
            ++cb_opcode_histogram[cb_opcode & 0xff];
#endif
            decode_cb_instruction(cb_opcode);
            cycle_counter += cycle_counts_cb[cb_opcode];
        } else if (opcode == 0xed) {
            int ed_opcode = mem_read((pc + 1) & 0xffff);
            if (is_fast_ed_instruction(ed_opcode)) {
                r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
                pc = (pc + 1) & 0xffff;
#if PICOM8_Z80_OPCODE_HISTOGRAM
                ++ed_opcode_histogram[ed_opcode & 0xff];
#endif
                (void)decode_ed_instruction(ed_opcode);
            } else {
                decode_instruction(opcode);
            }
        } else if (opcode == 0xdd) {
            int dd_opcode = mem_read((pc + 1) & 0xffff);
            if (is_fast_dd_instruction(dd_opcode)) {
                r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
                pc = (pc + 1) & 0xffff;
#if PICOM8_Z80_OPCODE_HISTOGRAM
                ++dd_opcode_histogram[dd_opcode & 0xff];
#endif
                (void)decode_dd_instruction(dd_opcode);
            } else {
                decode_instruction(opcode);
            }
        } else {
            decode_instruction(opcode);
        }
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

void PICOM8_Z80_FUNC(z80_reset)(void) { reset_impl(); }

void PICOM8_Z80_FUNC(z80_init)(uint8_t (*mr)(uint16_t), void (*mw)(uint16_t, uint8_t),
              uint8_t (*ir)(uint16_t), void (*iw)(uint16_t, uint8_t)) {
    mem_read = mr; mem_write = mw; io_read = ir; io_write = iw;
    io_write_fast = 0;
    z80_init_tables();
    reset_impl();
}

void PICOM8_Z80_FUNC(z80_set_fast_io_write)(z80_fast_io_write_t fast_write) {
    io_write_fast = fast_write;
}

void PICOM8_Z80_FUNC(z80_get_state)(z80_state_t *s) {
    s->a=a; s->b=b; s->c=c; s->d=d; s->e=e; s->h=h; s->l=l;
    s->f = get_flags_register();
    s->a_prime=a_prime; s->b_prime=b_prime; s->c_prime=c_prime;
    s->d_prime=d_prime; s->e_prime=e_prime; s->h_prime=h_prime; s->l_prime=l_prime;
    s->f_prime = get_flags_prime();
    s->ix=ix; s->iy=iy; s->i=i; s->r=r; s->sp=sp; s->pc=pc;
    s->imode=imode; s->iff1=iff1; s->iff2=iff2; s->halted=halted;
}
void PICOM8_Z80_FUNC(z80_set_state)(const z80_state_t *s) {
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
void PICOM8_Z80_FUNC(z80_take_frame_stats)(z80_frame_stats_t *s) {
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
