// z80_internal.h — sdílené deklarace mezi jádrem a tabulkami.
// Registry jsou globální (sdílené napříč překladovými jednotkami),
// aby transpilované tabulky byly doslovným přepisem JS.
#ifndef Z80_INTERNAL_H
#define Z80_INTERNAL_H

#include <stdint.h>
#include "picom8_sections.h"
#include "z80.h"

typedef void (*Z80Fn)(void);

// --- registrové globály (jména shodná s JS `let`) ---
extern int a, b, c, d, e, h, l;
extern int a_prime, b_prime, c_prime, d_prime, e_prime, h_prime, l_prime;
extern int ix, iy;
extern int i, r;
extern int sp, pc;

// Flags live in one byte, laid out as the F register.
enum { FB_C = 0, FB_N = 1, FB_P = 2, FB_X = 3, FB_H = 4, FB_Y = 5, FB_Z = 6, FB_S = 7 };
#define F_C 0x01
#define F_N 0x02
#define F_P 0x04
#define F_X 0x08
#define F_H 0x10
#define F_Y 0x20
#define F_Z 0x40
#define F_S 0x80
extern uint8_t z80_f, z80_f_prime;
extern uint8_t z80_sz53[256], z80_sz53p[256];
#define FGET(x) ((z80_f >> FB_##x) & 1)
#define FSET(x, v) (z80_f = (uint8_t)((v) ? (z80_f | (1u << FB_##x)) : (z80_f & ~(1u << FB_##x))))
#define FGET_PRIME(x) ((z80_f_prime >> FB_##x) & 1)
#define FSET_PRIME(x, v) (z80_f_prime = (uint8_t)((v) ? (z80_f_prime | (1u << FB_##x)) : (z80_f_prime & ~(1u << FB_##x))))

extern int imode, iff1, iff2;
extern int halted, do_delayed_di, do_delayed_ei;
extern int cycle_counter;

// --- core callbacky (jako core.mem_read atd. v JS) ---
extern uint8_t (*mem_read)(uint16_t addr);
extern void    (*mem_write)(uint16_t addr, uint8_t val);
extern uint8_t (*io_read)(uint16_t port);
extern void    (*io_write)(uint16_t port, uint8_t val);
extern z80_fast_io_write_t io_write_fast;

static inline void z80_io_write(uint16_t port, uint8_t value) {
    if (io_write_fast && io_write_fast(port, value)) return;
    io_write(port, value);
}

// --- helpery (přepis z JS) ---
int  get_signed_offset_byte(int value);
int  get_flags_register(void);
int  get_flags_prime(void);
void set_flags_register(int operand);
void set_flags_prime(int operand);
void update_xy_flags(int result);
int  get_parity(int value);
void push_word(int operand);
int  pop_word(void);
void do_conditional_absolute_jump(int condition);
void do_conditional_relative_jump(int condition);
void do_conditional_call(int condition);
void do_conditional_return(int condition);
void do_reset(int address);
void do_add(uint8_t operand);
void do_adc(uint8_t operand);
void do_sub(uint8_t operand);
void do_sbc(uint8_t operand);
void do_cp(uint8_t operand);
void do_and(uint8_t operand);
void do_or(uint8_t operand);
void do_xor(uint8_t operand);
uint8_t do_inc(uint8_t operand);
uint8_t do_dec(uint8_t operand);
void do_hl_add(int operand);
void do_hl_adc(int operand);
void do_hl_sbc(int operand);
uint8_t do_in(int port);
void do_neg(void);
void do_ldi(void);
void do_cpi(void);
void do_ini(void);
void do_outi(void);
void do_ldd(void);
void do_cpd(void);
void do_ind(void);
void do_outd(void);
uint8_t do_rlc(uint8_t operand);
uint8_t do_rrc(uint8_t operand);
uint8_t do_rl(uint8_t operand);
uint8_t do_rr(uint8_t operand);
uint8_t do_sla(uint8_t operand);
uint8_t do_sra(uint8_t operand);
uint8_t do_sll(uint8_t operand);
uint8_t do_srl(uint8_t operand);
void do_ix_add(int operand);
void do_daa(void);           // 0x27 — bude v tabulce, ale píšu ručně

// --- tabulky ---
extern Z80Fn ed_instructions[256];
extern Z80Fn dd_instructions[256];
extern const uint8_t cycle_counts[256];
extern const uint8_t cycle_counts_ed[256];
extern const uint8_t cycle_counts_cb[256];
extern const uint8_t cycle_counts_dd[256];
void z80_init_tables(void);
void z80_exec_table(int opcode);   // unprefixed opcodes 00-3F, C0-FF

void decode_instruction(int opcode);
#if PICOM8_Z80_OPCODE_HISTOGRAM
extern uint32_t cb_opcode_histogram[256];
extern uint32_t ed_opcode_histogram[256];
extern uint32_t dd_opcode_histogram[256];
extern uint32_t fd_opcode_histogram[256];
#endif

#endif
