// AUTOGENEROVÁNO transpile.py z Z80.js — needitovat ručně.
#include "z80_internal.h"
#include "pico.h"

// ===== instructions (128 entries) =====
static void PICOM8_Z80_FUNC(i_00)(void)
{ }

static void PICOM8_Z80_FUNC(i_01)(void)
{
   pc = (pc + 1) & 0xffff;
   c = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   b = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_02)(void)
{
   mem_write(c | (b << 8), a);
}

static void PICOM8_Z80_FUNC(i_03)(void)
{
   int result = (c | (b << 8));
   result += 1;
   c = result & 0xff;
   b = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_04)(void)
{
   b = do_inc(b);
}

static void PICOM8_Z80_FUNC(i_05)(void)
{
   b = do_dec(b);
}

static void PICOM8_Z80_FUNC(i_06)(void)
{
   pc = (pc + 1) & 0xffff;
   b = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_07)(void)
{
   // This instruction is implemented as a special case of the
   //  more general Z80-specific RLC instruction.
   // Specifially, RLCA is a version of RLC A that affects fewer flags.
   // The same applies to RRCA, RLA, and RRA.
   // RLC A, but S, Z and P stay.
   uint8_t keep = z80_f & (F_S | F_Z | F_P);
   a = do_rlc(a);
   z80_f = (uint8_t)((z80_f & ~(F_S | F_Z | F_P)) | keep);
}

static void PICOM8_Z80_FUNC(i_08)(void)
{
   int temp = a;
   a = a_prime;
   a_prime = temp;
   
   temp = get_flags_register();
   set_flags_register(get_flags_prime());
   set_flags_prime(temp);
}

static void PICOM8_Z80_FUNC(i_09)(void)
{
   do_hl_add(c | (b << 8));
}

static void PICOM8_Z80_FUNC(i_0a)(void)
{
   a = mem_read(c | (b << 8));
}

static void PICOM8_Z80_FUNC(i_0b)(void)
{
   int result = (c | (b << 8));
   result -= 1;
   c = result & 0xff;
   b = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_0c)(void)
{
   c = do_inc(c);
}

static void PICOM8_Z80_FUNC(i_0d)(void)
{
   c = do_dec(c);
}

static void PICOM8_Z80_FUNC(i_0e)(void)
{
   pc = (pc + 1) & 0xffff;
   c = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_0f)(void)
{
   uint8_t keep = z80_f & (F_S | F_Z | F_P);
   a = do_rrc(a);
   z80_f = (uint8_t)((z80_f & ~(F_S | F_Z | F_P)) | keep);
}

static void PICOM8_Z80_FUNC(i_10)(void)
{
   b = (b - 1) & 0xff;
   do_conditional_relative_jump(b != 0);
}

static void PICOM8_Z80_FUNC(i_11)(void)
{
   pc = (pc + 1) & 0xffff;
   e = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   d = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_12)(void)
{
   mem_write(e | (d << 8), a);
}

static void PICOM8_Z80_FUNC(i_13)(void)
{
   int result = (e | (d << 8));
   result += 1;
   e = result & 0xff;
   d = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_14)(void)
{
   d = do_inc(d);
}

static void PICOM8_Z80_FUNC(i_15)(void)
{
   d = do_dec(d);
}

static void PICOM8_Z80_FUNC(i_16)(void)
{
   pc = (pc + 1) & 0xffff;
   d = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_17)(void)
{
   uint8_t keep = z80_f & (F_S | F_Z | F_P);
   a = do_rl(a);
   z80_f = (uint8_t)((z80_f & ~(F_S | F_Z | F_P)) | keep);
}

static void PICOM8_Z80_FUNC(i_18)(void)
{
   int offset = get_signed_offset_byte(mem_read((pc + 1) & 0xffff));
   pc = (pc + offset + 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_19)(void)
{
   do_hl_add(e | (d << 8));
}

static void PICOM8_Z80_FUNC(i_1a)(void)
{
   a = mem_read(e | (d << 8));
}

static void PICOM8_Z80_FUNC(i_1b)(void)
{
   int result = (e | (d << 8));
   result -= 1;
   e = result & 0xff;
   d = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_1c)(void)
{
   e = do_inc(e);
}

static void PICOM8_Z80_FUNC(i_1d)(void)
{
   e = do_dec(e);
}

static void PICOM8_Z80_FUNC(i_1e)(void)
{
   pc = (pc + 1) & 0xffff;
   e = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_1f)(void)
{
   uint8_t keep = z80_f & (F_S | F_Z | F_P);
   a = do_rr(a);
   z80_f = (uint8_t)((z80_f & ~(F_S | F_Z | F_P)) | keep);
}

static void PICOM8_Z80_FUNC(i_20)(void)
{
   do_conditional_relative_jump(!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_21)(void)
{
   pc = (pc + 1) & 0xffff;
   l = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   h = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_22)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, l);
   mem_write((address + 1) & 0xffff, h);
}

static void PICOM8_Z80_FUNC(i_23)(void)
{
   int result = (l | (h << 8));
   result += 1;
   l = result & 0xff;
   h = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_24)(void)
{
   h = do_inc(h);
}

static void PICOM8_Z80_FUNC(i_25)(void)
{
   h = do_dec(h);
}

static void PICOM8_Z80_FUNC(i_26)(void)
{
   pc = (pc + 1) & 0xffff;
   h = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_27)(void)
{
   int temp = a;
   if (!FGET(N))
   {
      if (FGET(H) || ((a & 0x0f) > 9))
         temp += 0x06;
      if (FGET(C) || (a > 0x99))
         temp += 0x60;
   }
   else
   {
      if (FGET(H) || ((a & 0x0f) > 9))
         temp -= 0x06;
      if (FGET(C) || (a > 0x99))
         temp -= 0x60;
   }
   
   FSET(S, (temp & 0x80) ? 1 : 0);
   FSET(Z, !(temp & 0xff) ? 1 : 0);
   FSET(H, ((a & 0x10) ^ (temp & 0x10)) ? 1 : 0);
   FSET(P, get_parity(temp & 0xff));
   // DAA never clears the carry flag if it was already set,
   //  but it is able to set the carry flag if it was clear.
   // Don't ask me, I don't know.
   // Note also that we check for a BCD carry, instead of the usual.
   FSET(C, (FGET(C) || (a > 0x99)) ? 1 : 0);
   
   a = temp & 0xff;
   
   update_xy_flags(a);
}

static void PICOM8_Z80_FUNC(i_28)(void)
{
   do_conditional_relative_jump(!!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_29)(void)
{
   do_hl_add(l | (h << 8));
}

static void PICOM8_Z80_FUNC(i_2a)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   l = mem_read(address);
   h = mem_read((address + 1) & 0xffff);
}

static void PICOM8_Z80_FUNC(i_2b)(void)
{
   int result = (l | (h << 8));
   result -= 1;
   l = result & 0xff;
   h = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_2c)(void)
{
   l = do_inc(l);
}

static void PICOM8_Z80_FUNC(i_2d)(void)
{
   l = do_dec(l);
}

static void PICOM8_Z80_FUNC(i_2e)(void)
{
   pc = (pc + 1) & 0xffff;
   l = mem_read(pc);
}

static void PICOM8_Z80_FUNC(i_2f)(void)
{
   a = (~a) & 0xff;
   z80_f = (uint8_t)((z80_f & (F_S | F_Z | F_P | F_C)) | F_H | F_N | (a & (F_Y | F_X)));
}

static void PICOM8_Z80_FUNC(i_30)(void)
{
   do_conditional_relative_jump(!FGET(C));
}

static void PICOM8_Z80_FUNC(i_31)(void)
{
   sp =  mem_read((pc + 1) & 0xffff) | 
            (mem_read((pc + 2) & 0xffff) << 8);
   pc = (pc + 2) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_32)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, a);
}

static void PICOM8_Z80_FUNC(i_33)(void)
{
   sp = (sp + 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_34)(void)
{
   int address = l | (h << 8);
   mem_write(address, do_inc(mem_read(address)));
}

static void PICOM8_Z80_FUNC(i_35)(void)
{
   int address = l | (h << 8);
   mem_write(address, do_dec(mem_read(address)));
}

static void PICOM8_Z80_FUNC(i_36)(void)
{
   pc = (pc + 1) & 0xffff;
   mem_write(l | (h << 8), mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_37)(void)
{
   z80_f = (uint8_t)((z80_f & (F_S | F_Z | F_P)) | F_C | (a & (F_Y | F_X)));
}

static void PICOM8_Z80_FUNC(i_38)(void)
{
   do_conditional_relative_jump(!!FGET(C));
}

static void PICOM8_Z80_FUNC(i_39)(void)
{
   do_hl_add(sp);
}

static void PICOM8_Z80_FUNC(i_3a)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   a = mem_read(address);
}

static void PICOM8_Z80_FUNC(i_3b)(void)
{
   sp = (sp - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_3c)(void)
{
   a = do_inc(a);
}

static void PICOM8_Z80_FUNC(i_3d)(void)
{
   a = do_dec(a);
}

static void PICOM8_Z80_FUNC(i_3e)(void)
{
   a = mem_read((pc + 1) & 0xffff);
   pc = (pc + 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_3f)(void)
{
   // H takes the old carry, C is inverted.
   z80_f = (uint8_t)(((z80_f & (F_S | F_Z | F_P | F_C)) | ((z80_f & F_C) << 4) | (a & (F_Y | F_X))) ^ F_C);
}

static void PICOM8_Z80_FUNC(i_c0)(void)
{
   do_conditional_return(!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_c1)(void)
{
   int result = pop_word();
   c = result & 0xff;
   b = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_c2)(void)
{
   do_conditional_absolute_jump(!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_c3)(void)
{
   pc =  mem_read((pc + 1) & 0xffff) |
            (mem_read((pc + 2) & 0xffff) << 8);
   pc = (pc - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_c4)(void)
{
   do_conditional_call(!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_c5)(void)
{
   push_word(c | (b << 8));
}

static void PICOM8_Z80_FUNC(i_c6)(void)
{
   pc = (pc + 1) & 0xffff;
   do_add(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_c7)(void)
{
   do_reset(0x00);
}

static void PICOM8_Z80_FUNC(i_c8)(void)
{
   do_conditional_return(!!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_c9)(void)
{
   pc = (pop_word() - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_ca)(void)
{
   do_conditional_absolute_jump(!!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_cb)(void)
{
   // R is incremented at the start of the second instruction cycle,
   //  before the instruction actually runs.
   // The high bit of R is not affected by this increment,
   //  it can only be changed using the LD R, A instruction.
   r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);

   // We don't have a table for this prefix,
   //  the instructions are all so uniform that we can directly decode them.
   pc = (pc + 1) & 0xffff;
   int opcode = mem_read(pc); int bit_number = (opcode & 0x38) >> 3; int reg_code = opcode & 0x07;
#if PICOM8_Z80_OPCODE_HISTOGRAM
   ++cb_opcode_histogram[opcode & 0xff];
#endif
   
   if (opcode < 0x40)
   {
      // Shift/rotate instructions
      static uint8_t (*const op_array[])(uint8_t) = {do_rlc, do_rrc, do_rl, do_rr,
                      do_sla, do_sra, do_sll, do_srl};
      
      if (reg_code == 0)
         b = op_array[bit_number]( b);
      else if (reg_code == 1)
         c = op_array[bit_number]( c);
      else if (reg_code == 2)
         d = op_array[bit_number]( d);
      else if (reg_code == 3)
         e = op_array[bit_number]( e);
      else if (reg_code == 4)
         h = op_array[bit_number]( h);
      else if (reg_code == 5)
         l = op_array[bit_number]( l);
      else if (reg_code == 6)
         mem_write(l | (h << 8),
                            op_array[bit_number]( mem_read(l | (h << 8))));
      else if (reg_code == 7)
         a = op_array[bit_number]( a);
   }
   else if (opcode < 0x80)
   {
      // BIT instructions
      if (reg_code == 0)
         FSET(Z, !(b & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 1)
         FSET(Z, !(c & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 2)
         FSET(Z, !(d & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 3)
         FSET(Z, !(e & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 4)
         FSET(Z, !(h & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 5)
         FSET(Z, !(l & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 6)
         FSET(Z, !((mem_read(l | (h << 8))) & (1 << bit_number)) ? 1 : 0);
      else if (reg_code == 7)
         FSET(Z, !(a & (1 << bit_number)) ? 1 : 0);
         
      FSET(N, 0);
      FSET(H, 1);
      FSET(P, FGET(Z));
      FSET(S, ((bit_number == 7) && !FGET(Z)) ? 1 : 0);
      // For the BIT n, (HL) instruction, the X and Y flags are obtained
      //  from what is apparently an internal temporary register used for
      //  some of the 16-bit arithmetic instructions.
      // I haven't implemented that register here,
      //  so for now we'll set X and Y the same way for every BIT opcode,
      //  which means that they will usually be wrong for BIT n, (HL).
      FSET(Y, ((bit_number == 5) && !FGET(Z)) ? 1 : 0);
      FSET(X, ((bit_number == 3) && !FGET(Z)) ? 1 : 0);
   }
   else if (opcode < 0xc0)
   {
      // RES instructions
      if (reg_code == 0)
         b &= (0xff & ~(1 << bit_number));
      else if (reg_code == 1)
         c &= (0xff & ~(1 << bit_number));
      else if (reg_code == 2)
         d &= (0xff & ~(1 << bit_number));
      else if (reg_code == 3)
         e &= (0xff & ~(1 << bit_number));
      else if (reg_code == 4)
         h &= (0xff & ~(1 << bit_number));
      else if (reg_code == 5)
         l &= (0xff & ~(1 << bit_number));
      else if (reg_code == 6)
         mem_write(l | (h << 8),
                            mem_read(l | (h << 8)) & ~(1 << bit_number));
      else if (reg_code == 7)
         a &= (0xff & ~(1 << bit_number));
   }
   else
   {
      // SET instructions
      if (reg_code == 0)
         b |= (1 << bit_number);
      else if (reg_code == 1)
         c |= (1 << bit_number);
      else if (reg_code == 2)
         d |= (1 << bit_number);
      else if (reg_code == 3)
         e |= (1 << bit_number);
      else if (reg_code == 4)
         h |= (1 << bit_number);
      else if (reg_code == 5)
         l |= (1 << bit_number);
      else if (reg_code == 6)
         mem_write(l | (h << 8),
                            mem_read(l | (h << 8)) | (1 << bit_number));
      else if (reg_code == 7)
         a |= (1 << bit_number);
   }
   
   cycle_counter += cycle_counts_cb[opcode];
}

static void PICOM8_Z80_FUNC(i_cc)(void)
{
   do_conditional_call(!!FGET(Z));
}

static void PICOM8_Z80_FUNC(i_cd)(void)
{
   push_word((pc + 3) & 0xffff);
   pc =  mem_read((pc + 1) & 0xffff) |
            (mem_read((pc + 2) & 0xffff) << 8);
   pc = (pc - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_ce)(void)
{
   pc = (pc + 1) & 0xffff;
   do_adc(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_cf)(void)
{
   do_reset(0x08);
}

static void PICOM8_Z80_FUNC(i_d0)(void)
{
   do_conditional_return(!FGET(C));
}

static void PICOM8_Z80_FUNC(i_d1)(void)
{
   int result = pop_word();
   e = result & 0xff;
   d = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_d2)(void)
{
   do_conditional_absolute_jump(!FGET(C));
}

static void PICOM8_Z80_FUNC(i_d3)(void)
{
   pc = (pc + 1) & 0xffff;
   z80_io_write((a << 8) | mem_read(pc), a);
}

static void PICOM8_Z80_FUNC(i_d4)(void)
{
   do_conditional_call(!FGET(C));
}

static void PICOM8_Z80_FUNC(i_d5)(void)
{
   push_word(e | (d << 8));
}

static void PICOM8_Z80_FUNC(i_d6)(void)
{
   pc = (pc + 1) & 0xffff;
   do_sub(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_d7)(void)
{
   do_reset(0x10);
}

static void PICOM8_Z80_FUNC(i_d8)(void)
{
   do_conditional_return(!!FGET(C));
}

static void PICOM8_Z80_FUNC(i_d9)(void)
{
   int temp = b;
   b = b_prime;
   b_prime = temp;
   temp = c;
   c = c_prime;
   c_prime = temp;
   temp = d;
   d = d_prime;
   d_prime = temp;
   temp = e;
   e = e_prime;
   e_prime = temp;
   temp = h;
   h = h_prime;
   h_prime = temp;
   temp = l;
   l = l_prime;
   l_prime = temp;
}

static void PICOM8_Z80_FUNC(i_da)(void)
{
   do_conditional_absolute_jump(!!FGET(C));
}

static void PICOM8_Z80_FUNC(i_db)(void)
{
   pc = (pc + 1) & 0xffff;
   a = io_read((a << 8) | mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_dc)(void)
{
   do_conditional_call(!!FGET(C));
}

static void PICOM8_Z80_FUNC(i_dd)(void)
{
   // R is incremented at the start of the second instruction cycle,
   //  before the instruction actually runs.
   // The high bit of R is not affected by this increment,
   //  it can only be changed using the LD R, A instruction.
   r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);

   pc = (pc + 1) & 0xffff;
   int opcode = mem_read(pc); Z80Fn func = dd_instructions[opcode];
#if PICOM8_Z80_OPCODE_HISTOGRAM
   ++dd_opcode_histogram[opcode & 0xff];
#endif
       
   if (func)
   {
      //func = func.bind(this);
      func();
      cycle_counter += cycle_counts_dd[opcode];
   }
   else
   {
      // Apparently if a DD opcode doesn't exist,
      //  it gets treated as an unprefixed opcode.
      // What we'll do to handle that is just back up the 
      //  program counter, so that this byte gets decoded
      //  as a normal instruction.
      pc = (pc - 1) & 0xffff;
      // And we'll add in the cycle count for a NOP.
      cycle_counter += cycle_counts[0];
   }
}

static void PICOM8_Z80_FUNC(i_de)(void)
{
   pc = (pc + 1) & 0xffff;
   do_sbc(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_df)(void)
{
   do_reset(0x18);
}

static void PICOM8_Z80_FUNC(i_e0)(void)
{
   do_conditional_return(!FGET(P));
}

static void PICOM8_Z80_FUNC(i_e1)(void)
{
   int result = pop_word();
   l = result & 0xff;
   h = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_e2)(void)
{
   do_conditional_absolute_jump(!FGET(P));
}

static void PICOM8_Z80_FUNC(i_e3)(void)
{
   int temp = mem_read(sp);
   mem_write(sp, l);
   l = temp;
   temp = mem_read((sp + 1) & 0xffff);
   mem_write((sp + 1) & 0xffff, h);
   h = temp;
}

static void PICOM8_Z80_FUNC(i_e4)(void)
{
   do_conditional_call(!FGET(P));
}

static void PICOM8_Z80_FUNC(i_e5)(void)
{
   push_word(l | (h << 8));
}

static void PICOM8_Z80_FUNC(i_e6)(void)
{
   pc = (pc + 1) & 0xffff;
   do_and(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_e7)(void)
{
   do_reset(0x20);
}

static void PICOM8_Z80_FUNC(i_e8)(void)
{
   do_conditional_return(!!FGET(P));
}

static void PICOM8_Z80_FUNC(i_e9)(void)
{
   pc = l | (h << 8);
   pc = (pc - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(i_ea)(void)
{
   do_conditional_absolute_jump(!!FGET(P));
}

static void PICOM8_Z80_FUNC(i_eb)(void)
{
   int temp = d;
   d = h;
   h = temp;
   temp = e;
   e = l;
   l = temp;
}

static void PICOM8_Z80_FUNC(i_ec)(void)
{
   do_conditional_call(!!FGET(P));
}

static void PICOM8_Z80_FUNC(i_ed)(void)
{
   // R is incremented at the start of the second instruction cycle,
   //  before the instruction actually runs.
   // The high bit of R is not affected by this increment,
   //  it can only be changed using the LD R, A instruction.
   r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);

   pc = (pc + 1) & 0xffff;
   int opcode = mem_read(pc); Z80Fn func = ed_instructions[opcode];
#if PICOM8_Z80_OPCODE_HISTOGRAM
   ++ed_opcode_histogram[opcode & 0xff];
#endif
       
   if (func)
   {
      //func = func.bind(this);
      func();
      cycle_counter += cycle_counts_ed[opcode];
   }
   else
   {
      // If the opcode didn't exist, the whole thing is a two-byte NOP.
      cycle_counter += cycle_counts[0];
   }
}

static void PICOM8_Z80_FUNC(i_ee)(void)
{
   pc = (pc + 1) & 0xffff;
   do_xor(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_ef)(void)
{
   do_reset(0x28);
}

static void PICOM8_Z80_FUNC(i_f0)(void)
{
   do_conditional_return(!FGET(S));
}

static void PICOM8_Z80_FUNC(i_f1)(void)
{
   int result = pop_word();
   set_flags_register(result & 0xff);
   a = (result & 0xff00) >> 8;
}

static void PICOM8_Z80_FUNC(i_f2)(void)
{
   do_conditional_absolute_jump(!FGET(S));
}

static void PICOM8_Z80_FUNC(i_f3)(void)
{
   // DI doesn't actually take effect until after the next instruction.
   do_delayed_di = 1;
}

static void PICOM8_Z80_FUNC(i_f4)(void)
{
   do_conditional_call(!FGET(S));
}

static void PICOM8_Z80_FUNC(i_f5)(void)
{
   push_word(get_flags_register() | (a << 8));
}

static void PICOM8_Z80_FUNC(i_f6)(void)
{
   pc = (pc + 1) & 0xffff;
   do_or(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_f7)(void)
{
   do_reset(0x30);
}

static void PICOM8_Z80_FUNC(i_f8)(void)
{
   do_conditional_return(!!FGET(S));
}

static void PICOM8_Z80_FUNC(i_f9)(void)
{
   sp = l | (h << 8);
}

static void PICOM8_Z80_FUNC(i_fa)(void)
{
   do_conditional_absolute_jump(!!FGET(S));
}

static void PICOM8_Z80_FUNC(i_fb)(void)
{
   // EI doesn't actually take effect until after the next instruction.
   do_delayed_ei = 1;
}

static void PICOM8_Z80_FUNC(i_fc)(void)
{
   do_conditional_call(!!FGET(S));
}

static void PICOM8_Z80_FUNC(i_fd)(void)
{
   // R is incremented at the start of the second instruction cycle,
   //  before the instruction actually runs.
   // The high bit of R is not affected by this increment,
   //  it can only be changed using the LD R, A instruction.
   r = (r & 0x80) | (((r & 0x7f) + 1) & 0x7f);
   
   pc = (pc + 1) & 0xffff;
   int opcode = mem_read(pc); Z80Fn func = dd_instructions[opcode];
#if PICOM8_Z80_OPCODE_HISTOGRAM
   ++fd_opcode_histogram[opcode & 0xff];
#endif
       
   if (func)
   {
      // Rather than copy and paste all the IX instructions into IY instructions,
      //  what we'll do is sneakily copy IY into IX, run the IX instruction,
      //  and then copy the result into IY and restore the old IX.
      int temp = ix;
      ix = iy;
      //func = func.bind(this);
      func();
      iy = ix;
      ix = temp;
      
      cycle_counter += cycle_counts_dd[opcode];
   }
   else
   {
      // Apparently if an FD opcode doesn't exist,
      //  it gets treated as an unprefixed opcode.
      // What we'll do to handle that is just back up the 
      //  program counter, so that this byte gets decoded
      //  as a normal instruction.
      pc = (pc - 1) & 0xffff;
      // And we'll add in the cycle count for a NOP.
      cycle_counter += cycle_counts[0];
   }
}

static void PICOM8_Z80_FUNC(i_fe)(void)
{
   pc = (pc + 1) & 0xffff;
   do_cp(mem_read(pc));
}

static void PICOM8_Z80_FUNC(i_ff)(void)
{
   do_reset(0x38);
}

// ===== ed_instructions (78 entries) =====
static void PICOM8_Z80_FUNC(ed_40)(void)
{
   b = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_41)(void)
{
   z80_io_write((b << 8) | c, b);
}

static void PICOM8_Z80_FUNC(ed_42)(void)
{
   do_hl_sbc(c | (b << 8));
}

static void PICOM8_Z80_FUNC(ed_43)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, c);
   mem_write((address + 1) & 0xffff, b);
}

static void PICOM8_Z80_FUNC(ed_44)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_45)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_46)(void)
{
   imode = 0;
}

static void PICOM8_Z80_FUNC(ed_47)(void)
{
   i = a;
}

static void PICOM8_Z80_FUNC(ed_48)(void)
{
   c = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_49)(void)
{
   z80_io_write((b << 8) | c, c);
}

static void PICOM8_Z80_FUNC(ed_4a)(void)
{
   do_hl_adc(c | (b << 8));
}

static void PICOM8_Z80_FUNC(ed_4b)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   c = mem_read(address);
   b = mem_read((address + 1) & 0xffff);
}

static void PICOM8_Z80_FUNC(ed_4c)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_4d)(void)
{
   pc = (pop_word() - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(ed_4e)(void)
{
   imode = 0;
}

static void PICOM8_Z80_FUNC(ed_4f)(void)
{
   r = a;
}

static void PICOM8_Z80_FUNC(ed_50)(void)
{
   d = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_51)(void)
{
   z80_io_write((b << 8) | c, d);
}

static void PICOM8_Z80_FUNC(ed_52)(void)
{
   do_hl_sbc(e | (d << 8));
}

static void PICOM8_Z80_FUNC(ed_53)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, e);
   mem_write((address + 1) & 0xffff, d);
}

static void PICOM8_Z80_FUNC(ed_54)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_55)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_56)(void)
{
   imode = 1;
}

static void PICOM8_Z80_FUNC(ed_57)(void)
{
   a = i;
   FSET(S, a & 0x80 ? 1 : 0);
   FSET(Z, a ? 0 : 1);
   FSET(H, 0);
   FSET(P, iff2);
   FSET(N, 0);
   update_xy_flags(a);
}

static void PICOM8_Z80_FUNC(ed_58)(void)
{
   e = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_59)(void)
{
   z80_io_write((b << 8) | c, e);
}

static void PICOM8_Z80_FUNC(ed_5a)(void)
{
   do_hl_adc(e | (d << 8));
}

static void PICOM8_Z80_FUNC(ed_5b)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   e = mem_read(address);
   d = mem_read((address + 1) & 0xffff);
}

static void PICOM8_Z80_FUNC(ed_5c)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_5d)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_5e)(void)
{
   imode = 2;
}

static void PICOM8_Z80_FUNC(ed_5f)(void)
{
   a = r;
   FSET(S, a & 0x80 ? 1 : 0);
   FSET(Z, a ? 0 : 1);
   FSET(H, 0);
   FSET(P, iff2);
   FSET(N, 0);
   update_xy_flags(a);
}

static void PICOM8_Z80_FUNC(ed_60)(void)
{
   h = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_61)(void)
{
   z80_io_write((b << 8) | c, h);
}

static void PICOM8_Z80_FUNC(ed_62)(void)
{
   do_hl_sbc(l | (h << 8));
}

static void PICOM8_Z80_FUNC(ed_63)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, l);
   mem_write((address + 1) & 0xffff, h);
}

static void PICOM8_Z80_FUNC(ed_64)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_65)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_66)(void)
{
   imode = 0;
}

static void PICOM8_Z80_FUNC(ed_67)(void)
{
   int hl_value = mem_read(l | (h << 8));
   int temp1 = hl_value & 0x0f, temp2 = a & 0x0f;
   hl_value = ((hl_value & 0xf0) >> 4) | (temp2 << 4);
   a = (a & 0xf0) | temp1;
   mem_write(l | (h << 8), hl_value);
   
   FSET(S, (a & 0x80) ? 1 : 0);
   FSET(Z, a ? 0 : 1);
   FSET(H, 0);
   FSET(P, get_parity(a) ? 1 : 0);
   FSET(N, 0);
   update_xy_flags(a);
}

static void PICOM8_Z80_FUNC(ed_68)(void)
{
   l = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_69)(void)
{
   z80_io_write((b << 8) | c, l);
}

static void PICOM8_Z80_FUNC(ed_6a)(void)
{
   do_hl_adc(l | (h << 8));
}

static void PICOM8_Z80_FUNC(ed_6b)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   l = mem_read(address);
   h = mem_read((address + 1) & 0xffff);
}

static void PICOM8_Z80_FUNC(ed_6c)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_6d)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_6e)(void)
{
   imode = 0;
}

static void PICOM8_Z80_FUNC(ed_6f)(void)
{
   int hl_value = mem_read(l | (h << 8));
   int temp1 = hl_value & 0xf0, temp2 = a & 0x0f;
   hl_value = ((hl_value & 0x0f) << 4) | temp2;
   a = (a & 0xf0) | (temp1 >> 4);
   mem_write(l | (h << 8), hl_value);
   
   FSET(S, (a & 0x80) ? 1 : 0);
   FSET(Z, a ? 0 : 1);
   FSET(H, 0);
   FSET(P, get_parity(a) ? 1 : 0);
   FSET(N, 0);
   update_xy_flags(a);
}

static void PICOM8_Z80_FUNC(ed_70)(void)
{
   do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_71)(void)
{
   z80_io_write((b << 8) | c, 0);
}

static void PICOM8_Z80_FUNC(ed_72)(void)
{
   do_hl_sbc(sp);
}

static void PICOM8_Z80_FUNC(ed_73)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   mem_write(address, sp & 0xff);
   mem_write((address + 1) & 0xffff, (sp >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(ed_74)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_75)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_76)(void)
{
   imode = 1;
}

static void PICOM8_Z80_FUNC(ed_78)(void)
{
   a = do_in((b << 8) | c);
}

static void PICOM8_Z80_FUNC(ed_79)(void)
{
   z80_io_write((b << 8) | c, a);
}

static void PICOM8_Z80_FUNC(ed_7a)(void)
{
   do_hl_adc(sp);
}

static void PICOM8_Z80_FUNC(ed_7b)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= mem_read(pc) << 8;
   
   sp = mem_read(address);
   sp |= mem_read((address + 1) & 0xffff) << 8;
}

static void PICOM8_Z80_FUNC(ed_7c)(void)
{
   do_neg();
}

static void PICOM8_Z80_FUNC(ed_7d)(void)
{
   pc = (pop_word() - 1) & 0xffff;
   iff1 = iff2;
}

static void PICOM8_Z80_FUNC(ed_7e)(void)
{
   imode = 2;
}

static void PICOM8_Z80_FUNC(ed_a0)(void)
{
   do_ldi();
}

static void PICOM8_Z80_FUNC(ed_a1)(void)
{
   do_cpi();
}

static void PICOM8_Z80_FUNC(ed_a2)(void)
{
   do_ini();
}

static void PICOM8_Z80_FUNC(ed_a3)(void)
{
   do_outi();
}

static void PICOM8_Z80_FUNC(ed_a8)(void)
{
   do_ldd();
}

static void PICOM8_Z80_FUNC(ed_a9)(void)
{
   do_cpd();
}

static void PICOM8_Z80_FUNC(ed_aa)(void)
{
   do_ind();
}

static void PICOM8_Z80_FUNC(ed_ab)(void)
{
   do_outd();
}

static void PICOM8_Z80_FUNC(ed_b0)(void)
{
   do_ldi();
   if (b || c)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_b1)(void)
{
   do_cpi();
   if (!FGET(Z) && (b || c))
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_b2)(void)
{
   do_ini();
   if (b)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_b3)(void)
{
   do_outi();
   if (b)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_b8)(void)
{
   do_ldd();
   if (b || c)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_b9)(void)
{
   do_cpd();
   if (!FGET(Z) && (b || c))
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_ba)(void)
{
   do_ind();
   if (b)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

static void PICOM8_Z80_FUNC(ed_bb)(void)
{
   do_outd();
   if (b)
   {
      cycle_counter += 5;
      pc = (pc - 2) & 0xffff;
   }
}

// ===== dd_instructions (86 entries) =====
static void PICOM8_Z80_FUNC(dd_09)(void)
{
   do_ix_add(c | (b << 8));
}

static void PICOM8_Z80_FUNC(dd_19)(void)
{
   do_ix_add(e | (d << 8));
}

static void PICOM8_Z80_FUNC(dd_21)(void)
{
   pc = (pc + 1) & 0xffff;
   ix = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   ix |= (mem_read(pc) << 8);
}

static void PICOM8_Z80_FUNC(dd_22)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= (mem_read(pc) << 8);
   
   mem_write(address, ix & 0xff);
   mem_write((address + 1) & 0xffff, (ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_23)(void)
{
   ix = (ix + 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(dd_24)(void)
{
   ix = (do_inc(ix >> 8) << 8) | (ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_25)(void)
{
   ix = (do_dec(ix >> 8) << 8) | (ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_26)(void)
{
   pc = (pc + 1) & 0xffff;
   ix = (mem_read(pc) << 8) | (ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_29)(void)
{
   do_ix_add(ix);
}

static void PICOM8_Z80_FUNC(dd_2a)(void)
{
   pc = (pc + 1) & 0xffff;
   int address = mem_read(pc);
   pc = (pc + 1) & 0xffff;
   address |= (mem_read(pc) << 8);
   
   ix = mem_read(address);
   ix |= (mem_read((address + 1) & 0xffff) << 8);
}

static void PICOM8_Z80_FUNC(dd_2b)(void)
{
   ix = (ix - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(dd_2c)(void)
{
   ix = do_inc(ix & 0xff) | (ix & 0xff00);
}

static void PICOM8_Z80_FUNC(dd_2d)(void)
{
   ix = do_dec(ix & 0xff) | (ix & 0xff00);
}

static void PICOM8_Z80_FUNC(dd_2e)(void)
{
   pc = (pc + 1) & 0xffff;
   ix = (mem_read(pc) & 0xff) | (ix & 0xff00);
}

static void PICOM8_Z80_FUNC(dd_34)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc)),
       value = mem_read((offset + ix) & 0xffff);
   mem_write((offset + ix) & 0xffff, do_inc(value));
}

static void PICOM8_Z80_FUNC(dd_35)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc)),
       value = mem_read((offset + ix) & 0xffff);
   mem_write((offset + ix) & 0xffff, do_dec(value));
}

static void PICOM8_Z80_FUNC(dd_36)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   pc = (pc + 1) & 0xffff;
   mem_write((ix + offset) & 0xffff, mem_read(pc));   
}

static void PICOM8_Z80_FUNC(dd_39)(void)
{
   do_ix_add(sp);
}

static void PICOM8_Z80_FUNC(dd_44)(void)
{
   b = (ix >> 8) & 0xff;
}

static void PICOM8_Z80_FUNC(dd_45)(void)
{
   b = ix & 0xff;
}

static void PICOM8_Z80_FUNC(dd_46)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   b = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_4c)(void)
{
   c = (ix >> 8) & 0xff;
}

static void PICOM8_Z80_FUNC(dd_4d)(void)
{
   c = ix & 0xff;
}

static void PICOM8_Z80_FUNC(dd_4e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   c = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_54)(void)
{
   d = (ix >> 8) & 0xff;
}

static void PICOM8_Z80_FUNC(dd_55)(void)
{
   d = ix & 0xff;
}

static void PICOM8_Z80_FUNC(dd_56)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   d = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_5c)(void)
{
   e = (ix >> 8) & 0xff;
}

static void PICOM8_Z80_FUNC(dd_5d)(void)
{
   e = ix & 0xff;
}

static void PICOM8_Z80_FUNC(dd_5e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   e = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_60)(void)
{
   ix = (ix & 0xff) | (b << 8);
}

static void PICOM8_Z80_FUNC(dd_61)(void)
{
   ix = (ix & 0xff) | (c << 8);
}

static void PICOM8_Z80_FUNC(dd_62)(void)
{
   ix = (ix & 0xff) | (d << 8);
}

static void PICOM8_Z80_FUNC(dd_63)(void)
{
   ix = (ix & 0xff) | (e << 8);
}

static void PICOM8_Z80_FUNC(dd_64)(void)
{
   // No-op.;
}

static void PICOM8_Z80_FUNC(dd_65)(void)
{
   ix = (ix & 0xff) | ((ix & 0xff) << 8);
}

static void PICOM8_Z80_FUNC(dd_66)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   h = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_67)(void)
{
   ix = (ix & 0xff) | (a << 8);
}

static void PICOM8_Z80_FUNC(dd_68)(void)
{
   ix = (ix & 0xff00) | b;
}

static void PICOM8_Z80_FUNC(dd_69)(void)
{
   ix = (ix & 0xff00) | c;
}

static void PICOM8_Z80_FUNC(dd_6a)(void)
{
   ix = (ix & 0xff00) | d;
}

static void PICOM8_Z80_FUNC(dd_6b)(void)
{
   ix = (ix & 0xff00) | e;
}

static void PICOM8_Z80_FUNC(dd_6c)(void)
{
   ix = (ix & 0xff00) | (ix >> 8);
}

static void PICOM8_Z80_FUNC(dd_6d)(void)
{
   // No-op.;
}

static void PICOM8_Z80_FUNC(dd_6e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   l = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_6f)(void)
{
   ix = (ix & 0xff00) | a;
}

static void PICOM8_Z80_FUNC(dd_70)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, b);
}

static void PICOM8_Z80_FUNC(dd_71)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, c);
}

static void PICOM8_Z80_FUNC(dd_72)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, d);
}

static void PICOM8_Z80_FUNC(dd_73)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, e);
}

static void PICOM8_Z80_FUNC(dd_74)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, h);
}

static void PICOM8_Z80_FUNC(dd_75)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, l);
}

static void PICOM8_Z80_FUNC(dd_77)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   mem_write((ix + offset) & 0xffff, a);
}

static void PICOM8_Z80_FUNC(dd_7c)(void)
{
   a = (ix >> 8) & 0xff;
}

static void PICOM8_Z80_FUNC(dd_7d)(void)
{
   a = ix & 0xff;
}

static void PICOM8_Z80_FUNC(dd_7e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   a = mem_read((ix + offset) & 0xffff);
}

static void PICOM8_Z80_FUNC(dd_84)(void)
{
   do_add((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_85)(void)
{
   do_add(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_86)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_add(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_8c)(void)
{
   do_adc((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_8d)(void)
{
   do_adc(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_8e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_adc(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_94)(void)
{
   do_sub((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_95)(void)
{
   do_sub(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_96)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_sub(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_9c)(void)
{
   do_sbc((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_9d)(void)
{
   do_sbc(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_9e)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_sbc(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_a4)(void)
{
   do_and((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_a5)(void)
{
   do_and(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_a6)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_and(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_ac)(void)
{
   do_xor((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_ad)(void)
{
   do_xor(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_ae)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_xor(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_b4)(void)
{
   do_or((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_b5)(void)
{
   do_or(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_b6)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_or(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_bc)(void)
{
   do_cp((ix >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_bd)(void)
{
   do_cp(ix & 0xff);
}

static void PICOM8_Z80_FUNC(dd_be)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   do_cp(mem_read((ix + offset) & 0xffff));
}

static void PICOM8_Z80_FUNC(dd_cb)(void)
{
   pc = (pc + 1) & 0xffff;
   int offset = get_signed_offset_byte(mem_read(pc));
   pc = (pc + 1) & 0xffff;
   int opcode = mem_read(pc); int value = -1;
   
   // As with the "normal" CB prefix, we implement the DDCB prefix
   //  by decoding the opcode directly, rather than using a table.
   if (opcode < 0x40)
   {
      // Shift and rotate instructions.
      static uint8_t (*const ddcb_functions[])(uint8_t) = {do_rlc, do_rrc, do_rl, do_rr,
                            do_sla, do_sra, do_sll, do_srl};
      
      // Most of the opcodes in this range are not valid,
      //  so we map this opcode onto one of the ones that is.
      uint8_t (*func)(uint8_t) = ddcb_functions[(opcode & 0x38) >> 3]; value = func( mem_read((ix + offset) & 0xffff));
      
      mem_write((ix + offset) & 0xffff, value);
   }
   else
   {
      int bit_number = (opcode & 0x38) >> 3;
      
      if (opcode < 0x80)
      {
         // BIT
         FSET(N, 0);
         FSET(H, 1);
         FSET(Z, !(mem_read((ix + offset) & 0xffff) & (1 << bit_number)) ? 1 : 0);
         FSET(P, FGET(Z));
         FSET(S, ((bit_number == 7) && !FGET(Z)) ? 1 : 0);
      }
      else if (opcode < 0xc0)
      {
         // RES
         value = mem_read((ix + offset) & 0xffff) & ~(1 << bit_number) & 0xff;
         mem_write((ix + offset) & 0xffff, value);
      }
      else
      {
         // SET
         value = mem_read((ix + offset) & 0xffff) | (1 << bit_number);
         mem_write((ix + offset) & 0xffff, value);
      }
   }
   
   // This implements the undocumented shift, RES, and SET opcodes,
   //  which write their result to memory and also to an 8080 register.
   if (value != -1)
   {
      if ((opcode & 0x07) == 0)
         b = value;
      else if ((opcode & 0x07) == 1)
         c = value;
      else if ((opcode & 0x07) == 2)
         d = value;
      else if ((opcode & 0x07) == 3)
         e = value;
      else if ((opcode & 0x07) == 4)
         h = value;
      else if ((opcode & 0x07) == 5)
         l = value;
      // 6 is the documented opcode, which doesn't set a register.
      else if ((opcode & 0x07) == 7)
         a = value;
   }
   
   cycle_counter += cycle_counts_cb[opcode] + 8;
}

static void PICOM8_Z80_FUNC(dd_e1)(void)
{
   ix = pop_word();
}

static void PICOM8_Z80_FUNC(dd_e3)(void)
{
   int temp = ix;
   ix = mem_read(sp);
   ix |= mem_read((sp + 1) & 0xffff) << 8;
   mem_write(sp, temp & 0xff);
   mem_write((sp + 1) & 0xffff, (temp >> 8) & 0xff);
}

static void PICOM8_Z80_FUNC(dd_e5)(void)
{
   push_word(ix);
}

static void PICOM8_Z80_FUNC(dd_e9)(void)
{
   pc = (ix - 1) & 0xffff;
}

static void PICOM8_Z80_FUNC(dd_f9)(void)
{
   sp = ix;
}

// One unprefixed opcode from the table above (PC at the opcode, cycles added
// by the caller). Each i_XX has this single call site, so the compiler inlines
// its body here: one switch instead of a call through a pointer table.
void PICOM8_Z80_FUNC(z80_exec_table)(int opcode)
{
  switch (opcode) {
    case 0x00: i_00(); break;
    case 0x01: i_01(); break;
    case 0x02: i_02(); break;
    case 0x03: i_03(); break;
    case 0x04: i_04(); break;
    case 0x05: i_05(); break;
    case 0x06: i_06(); break;
    case 0x07: i_07(); break;
    case 0x08: i_08(); break;
    case 0x09: i_09(); break;
    case 0x0a: i_0a(); break;
    case 0x0b: i_0b(); break;
    case 0x0c: i_0c(); break;
    case 0x0d: i_0d(); break;
    case 0x0e: i_0e(); break;
    case 0x0f: i_0f(); break;
    case 0x10: i_10(); break;
    case 0x11: i_11(); break;
    case 0x12: i_12(); break;
    case 0x13: i_13(); break;
    case 0x14: i_14(); break;
    case 0x15: i_15(); break;
    case 0x16: i_16(); break;
    case 0x17: i_17(); break;
    case 0x18: i_18(); break;
    case 0x19: i_19(); break;
    case 0x1a: i_1a(); break;
    case 0x1b: i_1b(); break;
    case 0x1c: i_1c(); break;
    case 0x1d: i_1d(); break;
    case 0x1e: i_1e(); break;
    case 0x1f: i_1f(); break;
    case 0x20: i_20(); break;
    case 0x21: i_21(); break;
    case 0x22: i_22(); break;
    case 0x23: i_23(); break;
    case 0x24: i_24(); break;
    case 0x25: i_25(); break;
    case 0x26: i_26(); break;
    case 0x27: i_27(); break;
    case 0x28: i_28(); break;
    case 0x29: i_29(); break;
    case 0x2a: i_2a(); break;
    case 0x2b: i_2b(); break;
    case 0x2c: i_2c(); break;
    case 0x2d: i_2d(); break;
    case 0x2e: i_2e(); break;
    case 0x2f: i_2f(); break;
    case 0x30: i_30(); break;
    case 0x31: i_31(); break;
    case 0x32: i_32(); break;
    case 0x33: i_33(); break;
    case 0x34: i_34(); break;
    case 0x35: i_35(); break;
    case 0x36: i_36(); break;
    case 0x37: i_37(); break;
    case 0x38: i_38(); break;
    case 0x39: i_39(); break;
    case 0x3a: i_3a(); break;
    case 0x3b: i_3b(); break;
    case 0x3c: i_3c(); break;
    case 0x3d: i_3d(); break;
    case 0x3e: i_3e(); break;
    case 0x3f: i_3f(); break;
    case 0xc0: i_c0(); break;
    case 0xc1: i_c1(); break;
    case 0xc2: i_c2(); break;
    case 0xc3: i_c3(); break;
    case 0xc4: i_c4(); break;
    case 0xc5: i_c5(); break;
    case 0xc6: i_c6(); break;
    case 0xc7: i_c7(); break;
    case 0xc8: i_c8(); break;
    case 0xc9: i_c9(); break;
    case 0xca: i_ca(); break;
    case 0xcb: i_cb(); break;
    case 0xcc: i_cc(); break;
    case 0xcd: i_cd(); break;
    case 0xce: i_ce(); break;
    case 0xcf: i_cf(); break;
    case 0xd0: i_d0(); break;
    case 0xd1: i_d1(); break;
    case 0xd2: i_d2(); break;
    case 0xd3: i_d3(); break;
    case 0xd4: i_d4(); break;
    case 0xd5: i_d5(); break;
    case 0xd6: i_d6(); break;
    case 0xd7: i_d7(); break;
    case 0xd8: i_d8(); break;
    case 0xd9: i_d9(); break;
    case 0xda: i_da(); break;
    case 0xdb: i_db(); break;
    case 0xdc: i_dc(); break;
    case 0xdd: i_dd(); break;
    case 0xde: i_de(); break;
    case 0xdf: i_df(); break;
    case 0xe0: i_e0(); break;
    case 0xe1: i_e1(); break;
    case 0xe2: i_e2(); break;
    case 0xe3: i_e3(); break;
    case 0xe4: i_e4(); break;
    case 0xe5: i_e5(); break;
    case 0xe6: i_e6(); break;
    case 0xe7: i_e7(); break;
    case 0xe8: i_e8(); break;
    case 0xe9: i_e9(); break;
    case 0xea: i_ea(); break;
    case 0xeb: i_eb(); break;
    case 0xec: i_ec(); break;
    case 0xed: i_ed(); break;
    case 0xee: i_ee(); break;
    case 0xef: i_ef(); break;
    case 0xf0: i_f0(); break;
    case 0xf1: i_f1(); break;
    case 0xf2: i_f2(); break;
    case 0xf3: i_f3(); break;
    case 0xf4: i_f4(); break;
    case 0xf5: i_f5(); break;
    case 0xf6: i_f6(); break;
    case 0xf7: i_f7(); break;
    case 0xf8: i_f8(); break;
    case 0xf9: i_f9(); break;
    case 0xfa: i_fa(); break;
    case 0xfb: i_fb(); break;
    case 0xfc: i_fc(); break;
    case 0xfd: i_fd(); break;
    case 0xfe: i_fe(); break;
    case 0xff: i_ff(); break;
    default: break;
  }
}

void z80_init_tables(void)
{
    ed_instructions[0x40] = ed_40;
    ed_instructions[0x41] = ed_41;
    ed_instructions[0x42] = ed_42;
    ed_instructions[0x43] = ed_43;
    ed_instructions[0x44] = ed_44;
    ed_instructions[0x45] = ed_45;
    ed_instructions[0x46] = ed_46;
    ed_instructions[0x47] = ed_47;
    ed_instructions[0x48] = ed_48;
    ed_instructions[0x49] = ed_49;
    ed_instructions[0x4a] = ed_4a;
    ed_instructions[0x4b] = ed_4b;
    ed_instructions[0x4c] = ed_4c;
    ed_instructions[0x4d] = ed_4d;
    ed_instructions[0x4e] = ed_4e;
    ed_instructions[0x4f] = ed_4f;
    ed_instructions[0x50] = ed_50;
    ed_instructions[0x51] = ed_51;
    ed_instructions[0x52] = ed_52;
    ed_instructions[0x53] = ed_53;
    ed_instructions[0x54] = ed_54;
    ed_instructions[0x55] = ed_55;
    ed_instructions[0x56] = ed_56;
    ed_instructions[0x57] = ed_57;
    ed_instructions[0x58] = ed_58;
    ed_instructions[0x59] = ed_59;
    ed_instructions[0x5a] = ed_5a;
    ed_instructions[0x5b] = ed_5b;
    ed_instructions[0x5c] = ed_5c;
    ed_instructions[0x5d] = ed_5d;
    ed_instructions[0x5e] = ed_5e;
    ed_instructions[0x5f] = ed_5f;
    ed_instructions[0x60] = ed_60;
    ed_instructions[0x61] = ed_61;
    ed_instructions[0x62] = ed_62;
    ed_instructions[0x63] = ed_63;
    ed_instructions[0x64] = ed_64;
    ed_instructions[0x65] = ed_65;
    ed_instructions[0x66] = ed_66;
    ed_instructions[0x67] = ed_67;
    ed_instructions[0x68] = ed_68;
    ed_instructions[0x69] = ed_69;
    ed_instructions[0x6a] = ed_6a;
    ed_instructions[0x6b] = ed_6b;
    ed_instructions[0x6c] = ed_6c;
    ed_instructions[0x6d] = ed_6d;
    ed_instructions[0x6e] = ed_6e;
    ed_instructions[0x6f] = ed_6f;
    ed_instructions[0x70] = ed_70;
    ed_instructions[0x71] = ed_71;
    ed_instructions[0x72] = ed_72;
    ed_instructions[0x73] = ed_73;
    ed_instructions[0x74] = ed_74;
    ed_instructions[0x75] = ed_75;
    ed_instructions[0x76] = ed_76;
    ed_instructions[0x78] = ed_78;
    ed_instructions[0x79] = ed_79;
    ed_instructions[0x7a] = ed_7a;
    ed_instructions[0x7b] = ed_7b;
    ed_instructions[0x7c] = ed_7c;
    ed_instructions[0x7d] = ed_7d;
    ed_instructions[0x7e] = ed_7e;
    ed_instructions[0xa0] = ed_a0;
    ed_instructions[0xa1] = ed_a1;
    ed_instructions[0xa2] = ed_a2;
    ed_instructions[0xa3] = ed_a3;
    ed_instructions[0xa8] = ed_a8;
    ed_instructions[0xa9] = ed_a9;
    ed_instructions[0xaa] = ed_aa;
    ed_instructions[0xab] = ed_ab;
    ed_instructions[0xb0] = ed_b0;
    ed_instructions[0xb1] = ed_b1;
    ed_instructions[0xb2] = ed_b2;
    ed_instructions[0xb3] = ed_b3;
    ed_instructions[0xb8] = ed_b8;
    ed_instructions[0xb9] = ed_b9;
    ed_instructions[0xba] = ed_ba;
    ed_instructions[0xbb] = ed_bb;
    dd_instructions[0x09] = dd_09;
    dd_instructions[0x19] = dd_19;
    dd_instructions[0x21] = dd_21;
    dd_instructions[0x22] = dd_22;
    dd_instructions[0x23] = dd_23;
    dd_instructions[0x24] = dd_24;
    dd_instructions[0x25] = dd_25;
    dd_instructions[0x26] = dd_26;
    dd_instructions[0x29] = dd_29;
    dd_instructions[0x2a] = dd_2a;
    dd_instructions[0x2b] = dd_2b;
    dd_instructions[0x2c] = dd_2c;
    dd_instructions[0x2d] = dd_2d;
    dd_instructions[0x2e] = dd_2e;
    dd_instructions[0x34] = dd_34;
    dd_instructions[0x35] = dd_35;
    dd_instructions[0x36] = dd_36;
    dd_instructions[0x39] = dd_39;
    dd_instructions[0x44] = dd_44;
    dd_instructions[0x45] = dd_45;
    dd_instructions[0x46] = dd_46;
    dd_instructions[0x4c] = dd_4c;
    dd_instructions[0x4d] = dd_4d;
    dd_instructions[0x4e] = dd_4e;
    dd_instructions[0x54] = dd_54;
    dd_instructions[0x55] = dd_55;
    dd_instructions[0x56] = dd_56;
    dd_instructions[0x5c] = dd_5c;
    dd_instructions[0x5d] = dd_5d;
    dd_instructions[0x5e] = dd_5e;
    dd_instructions[0x60] = dd_60;
    dd_instructions[0x61] = dd_61;
    dd_instructions[0x62] = dd_62;
    dd_instructions[0x63] = dd_63;
    dd_instructions[0x64] = dd_64;
    dd_instructions[0x65] = dd_65;
    dd_instructions[0x66] = dd_66;
    dd_instructions[0x67] = dd_67;
    dd_instructions[0x68] = dd_68;
    dd_instructions[0x69] = dd_69;
    dd_instructions[0x6a] = dd_6a;
    dd_instructions[0x6b] = dd_6b;
    dd_instructions[0x6c] = dd_6c;
    dd_instructions[0x6d] = dd_6d;
    dd_instructions[0x6e] = dd_6e;
    dd_instructions[0x6f] = dd_6f;
    dd_instructions[0x70] = dd_70;
    dd_instructions[0x71] = dd_71;
    dd_instructions[0x72] = dd_72;
    dd_instructions[0x73] = dd_73;
    dd_instructions[0x74] = dd_74;
    dd_instructions[0x75] = dd_75;
    dd_instructions[0x77] = dd_77;
    dd_instructions[0x7c] = dd_7c;
    dd_instructions[0x7d] = dd_7d;
    dd_instructions[0x7e] = dd_7e;
    dd_instructions[0x84] = dd_84;
    dd_instructions[0x85] = dd_85;
    dd_instructions[0x86] = dd_86;
    dd_instructions[0x8c] = dd_8c;
    dd_instructions[0x8d] = dd_8d;
    dd_instructions[0x8e] = dd_8e;
    dd_instructions[0x94] = dd_94;
    dd_instructions[0x95] = dd_95;
    dd_instructions[0x96] = dd_96;
    dd_instructions[0x9c] = dd_9c;
    dd_instructions[0x9d] = dd_9d;
    dd_instructions[0x9e] = dd_9e;
    dd_instructions[0xa4] = dd_a4;
    dd_instructions[0xa5] = dd_a5;
    dd_instructions[0xa6] = dd_a6;
    dd_instructions[0xac] = dd_ac;
    dd_instructions[0xad] = dd_ad;
    dd_instructions[0xae] = dd_ae;
    dd_instructions[0xb4] = dd_b4;
    dd_instructions[0xb5] = dd_b5;
    dd_instructions[0xb6] = dd_b6;
    dd_instructions[0xbc] = dd_bc;
    dd_instructions[0xbd] = dd_bd;
    dd_instructions[0xbe] = dd_be;
    dd_instructions[0xcb] = dd_cb;
    dd_instructions[0xe1] = dd_e1;
    dd_instructions[0xe3] = dd_e3;
    dd_instructions[0xe5] = dd_e5;
    dd_instructions[0xe9] = dd_e9;
    dd_instructions[0xf9] = dd_f9;
}
