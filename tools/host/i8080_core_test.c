#include "../../src/cpu/i8080/i8080.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[65536];
static uint8_t read_memory(uint16_t address) { return memory[address]; }
static void write_memory(uint16_t address, uint8_t value) { memory[address] = value; }

static uint8_t result_flags(uint8_t value) {
    unsigned ones = 0;
    for (unsigned bit = 0; bit < 8; ++bit) ones += (value >> bit) & 1;
    return 2 | (value & 0x80) | (value == 0 ? 0x40 : 0) | (ones % 2 == 0 ? 4 : 0);
}

static void arithmetic(void) {
    for (unsigned form = 0; form < 3; ++form) {
        for (unsigned operation = 0; operation < 8; ++operation) {
            memory[0] = (uint8_t)((form == 2 ? 0xc6 : form == 1 ? 0x86 : 0x80) + 8 * operation);
            for (unsigned lhs = 0; lhs < 256; ++lhs) for (unsigned rhs = 0; rhs < 256; ++rhs)
                for (unsigned carry = 0; carry < 2; ++carry) {
                    i8080_state_t s = {0};
                    s.a = (uint8_t)lhs; s.b = (uint8_t)rhs; s.h = 0x20;
                    s.f = 0xd4 | carry; s.pending_irq_vector = -1;
                    memory[1] = memory[0x2000] = (uint8_t)rhs;
                    i8080_set_state(&s);
                    assert(i8080_step() == (form ? 7 : 4));
                    i8080_get_state(&s);
                    unsigned result, cy = 0, ac = 0;
                    if (operation <= 1) {
                        unsigned input = operation == 1 ? carry : 0;
                        result = lhs + rhs + input;
                        cy = result > 255; ac = (lhs & 15) + (rhs & 15) + input > 15;
                    } else if (operation <= 3 || operation == 7) {
                        unsigned input = operation == 3 ? carry : 0;
                        result = lhs - rhs - input;
                        cy = lhs < rhs + input;
                        ac = (lhs & 15) >= (rhs & 15) + input; // 8080 subtract auxiliary carry.
                    } else if (operation == 4) {
                        result = lhs & rhs; ac = ((lhs | rhs) & 8) != 0;
                    } else if (operation == 5) result = lhs ^ rhs;
                    else result = lhs | rhs;
                    assert(s.a == (operation == 7 ? lhs : (uint8_t)result));
                    assert(s.f == (result_flags((uint8_t)result) | (cy ? 1 : 0) | (ac ? 16 : 0)));
                    assert(s.pc == (form == 2 ? 2 : 1));
                    assert(s.cycles == (form ? 7 : 4));
                }
        }
    }
}

static void increment_decrement(void) {
    for (unsigned indirect = 0; indirect < 2; ++indirect)
        for (unsigned decrement = 0; decrement < 2; ++decrement)
            for (unsigned value = 0; value < 256; ++value) for (unsigned carry = 0; carry < 2; ++carry) {
                memory[0] = (uint8_t)((indirect ? 0x34 : 0x04) + decrement);
                memory[0x2000] = (uint8_t)value;
                i8080_state_t s = {0};
                s.b = (uint8_t)value; s.h = 0x20; s.f = 0xd4 | carry; s.pending_irq_vector = -1;
                i8080_set_state(&s); assert(i8080_step() == (indirect ? 10 : 5)); i8080_get_state(&s);
                uint8_t result = (uint8_t)(value + (decrement ? -1 : 1));
                unsigned ac = decrement ? (value & 15) != 0 : (value & 15) == 15;
                assert((indirect ? memory[0x2000] : s.b) == result);
                assert(s.f == (result_flags(result) | carry | (ac ? 16 : 0)));
            }
}

static uint8_t bcd(unsigned value) { return (uint8_t)(((value / 10) << 4) | value % 10); }

static void decimal_adjust(void) {
    for (unsigned lhs = 0; lhs < 100; ++lhs) for (unsigned rhs = 0; rhs < 100; ++rhs)
        for (unsigned carry = 0; carry < 2; ++carry) {
            memory[0] = 0xce; memory[1] = bcd(rhs); memory[2] = 0x27;
            i8080_state_t s = {0}; s.a = bcd(lhs); s.f = carry; s.pending_irq_vector = -1;
            i8080_set_state(&s); assert(i8080_step() == 7); assert(i8080_step() == 4); i8080_get_state(&s);
            unsigned sum = lhs + rhs + carry;
            assert(s.a == bcd(sum % 100) && (s.f & 1) == (sum >= 100));
            assert((s.f & 0xc6) == (result_flags(s.a) & 0xc6));
        }
}

static void control_and_wrap(void) {
    memset(memory, 0, sizeof memory);
    i8080_reset(); memory[0] = 0xfb;
    i8080_interrupt(1);
    assert(i8080_step() == 4); // EI: interrupt waits for one more instruction.
    assert(i8080_step() == 4);
    assert(i8080_step() == 11);
    i8080_state_t s = {0}; i8080_get_state(&s);
    assert(s.pc == 8 && s.sp == 0xfffd && !s.inte && memory[0xfffd] == 2 && !memory[0xfffe]);
    memory[8] = 0x76; assert(i8080_step() == 7); assert(i8080_step() == 4);
    i8080_get_state(&s); assert(s.halted && s.pc == 9);
    s.pc = 0xffff; s.halted = 0; s.pending_irq_vector = -1;
    memory[0xffff] = 0x3e; memory[0] = 0x42;
    i8080_set_state(&s); assert(i8080_step() == 7); i8080_get_state(&s);
    assert(s.a == 0x42 && s.pc == 1);
    s.pc = 0; s.sp = 0; s.h = 0x12; s.l = 0x34;
    memory[0] = 0xe5; i8080_set_state(&s); assert(i8080_step() == 11); i8080_get_state(&s);
    assert(s.sp == 0xfffe && memory[0xfffe] == 0x34 && memory[0xffff] == 0x12);
}

int main(void) {
    i8080_init(read_memory, write_memory, NULL, NULL);
    arithmetic(); increment_decrement(); decimal_adjust(); control_and_wrap();
    puts("8080 core: exhaustive register/memory/immediate ALU flags, carry-preserving INC/DEC, BCD, EI/interrupt/HALT and address wrap passed");
    return 0;
}
