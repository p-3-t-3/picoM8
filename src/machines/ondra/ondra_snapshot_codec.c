#include "ondra_snapshot.h"
#include <limits.h>
#include <string.h>

static const char machine_id[] = "ondra-spo186";
static const char variant[] = "default";

int ondra_esnap_decode(const char type[4], const uint8_t *p, size_t len,
                       ondra_snapshot_state_t *state) {
    if (!memcmp(type, "SYS ", 4)) {
        return len == 4 + sizeof machine_id - 1 + sizeof variant - 1 &&
               esnap_u16(p) == sizeof machine_id - 1 && esnap_u16(p + 2) == sizeof variant - 1 &&
               !memcmp(p + 4, machine_id, sizeof machine_id - 1) &&
               !memcmp(p + 4 + sizeof machine_id - 1, variant, sizeof variant - 1);
    }
    if (!memcmp(type, "TIME", 4)) {
        if (len != 16) return 0;
        state->master_tstates = esnap_u64(p); state->total_frames = esnap_u64(p + 8);
    } else if (!memcmp(type, "CPU ", 4)) {
        /* Generic CPU envelope precedes the unchanged Z80 state layout. */
        if (len != 40 || memcmp(p, "Z80 ", 4) || esnap_u16(p+4) != 1 || esnap_u16(p+6)) return 0;
        p += 8;
        if (p[26] > 2 || (p[27] & ~31u) || esnap_u32(p + 28) > INT_MAX) return 0;
        z80_state_t *r = &state->cpu.registers;
        r->a=p[0]; r->f=p[1]; r->b=p[2]; r->c=p[3];
        r->d=p[4]; r->e=p[5]; r->h=p[6]; r->l=p[7];
        r->a_prime=p[8]; r->f_prime=p[9]; r->b_prime=p[10]; r->c_prime=p[11];
        r->d_prime=p[12]; r->e_prime=p[13]; r->h_prime=p[14]; r->l_prime=p[15];
        r->ix=esnap_u16(p+16); r->iy=esnap_u16(p+18);
        r->sp=esnap_u16(p+20); r->pc=esnap_u16(p+22);
        r->i=p[24]; r->r=p[25]; r->imode=p[26];
        r->iff1=p[27]&1; r->iff2=(p[27]>>1)&1; r->halted=(p[27]>>2)&1;
        state->cpu.delayed_di=(p[27]>>3)&1; state->cpu.delayed_ei=(p[27]>>4)&1;
        state->cpu.cycle_counter=(int)esnap_u32(p+28);
    } else if (!memcmp(type, "MACH", 4)) {
        if (len != 8 || p[3] > 1 || p[5] > 7 || p[6] > 1) return 0;
        state->bus.port03=p[0]; state->bus.port0a=p[1]; state->bus.port09=p[2];
        state->bus.melodik_stb=p[3]; state->bus.rows=p[4];
        state->bus.sound_tone=p[5]; state->bus.cassette_out=p[6];
    } else if (!memcmp(type, "PSG ", 4)) {
        if (len != 48 || p[16] > 7 || esnap_u32(p+36) > 0x1FFFFu) return 0;
        sn76489_snapshot_t *s = &state->psg;
        for (unsigned k=0; k<8; ++k) {
            unsigned max = k & 1 ? 15 : k == 6 ? 7 : 1023;
            s->registers[k]=esnap_u16(p+k*2);
            if (s->registers[k] > max) return 0;
        }
        s->latched_register=p[16];
        for (unsigned k=0; k<3; ++k) s->tone_phases[k]=esnap_u32(p+20+k*4);
        s->noise_phase=esnap_u32(p+32); s->noise_shift_register=esnap_u32(p+36);
        s->write_count=esnap_u32(p+40);
        unsigned last=esnap_u16(p+44);
        if (last > 255 && last != 65535) return 0;
        s->last_write=last == 65535 ? -1 : (int)last;
        state->has_psg=1;
    } else if (!memcmp(type, "EXEC", 4)) {
        if (len != 1 || p[0] > 1) return 0;
        state->paused=p[0];
    } else return 0;
    return 1;
}

size_t ondra_esnap_encode(const char type[4], uint8_t *p, const ondra_snapshot_state_t *state) {
    /* Caller provides at least 48 bytes. Reserved bytes are always zero. */
    memset(p, 0, 48);
    if (!memcmp(type, "SYS ", 4)) {
        esnap_put16(p, sizeof machine_id - 1); esnap_put16(p+2, sizeof variant - 1);
        memcpy(p+4, machine_id, sizeof machine_id - 1);
        memcpy(p+4+sizeof machine_id-1, variant, sizeof variant-1);
        return 4 + sizeof machine_id - 1 + sizeof variant - 1;
    }
    if (!memcmp(type, "TIME", 4)) {
        esnap_put64(p, state->master_tstates); esnap_put64(p+8, state->total_frames); return 16;
    }
    if (!memcmp(type, "CPU ", 4)) {
        memcpy(p, "Z80 ", 4); esnap_put16(p+4, 1);
        p += 8; /* CPU flags at envelope offsets 6..7 remain zero. */
        const z80_state_t *r=&state->cpu.registers;
        p[0]=r->a; p[1]=r->f; p[2]=r->b; p[3]=r->c;
        p[4]=r->d; p[5]=r->e; p[6]=r->h; p[7]=r->l;
        p[8]=r->a_prime; p[9]=r->f_prime; p[10]=r->b_prime; p[11]=r->c_prime;
        p[12]=r->d_prime; p[13]=r->e_prime; p[14]=r->h_prime; p[15]=r->l_prime;
        esnap_put16(p+16,r->ix); esnap_put16(p+18,r->iy);
        esnap_put16(p+20,r->sp); esnap_put16(p+22,r->pc);
        p[24]=r->i; p[25]=r->r; p[26]=r->imode;
        p[27]=r->iff1 | r->iff2<<1 | r->halted<<2 |
              state->cpu.delayed_di<<3 | state->cpu.delayed_ei<<4;
        esnap_put32(p+28,(uint32_t)state->cpu.cycle_counter); return 40;
    }
    if (!memcmp(type, "MACH", 4)) {
        p[0]=state->bus.port03; p[1]=state->bus.port0a; p[2]=state->bus.port09;
        p[3]=state->bus.melodik_stb; p[4]=state->bus.rows;
        p[5]=state->bus.sound_tone; p[6]=state->bus.cassette_out; return 8;
    }
    if (!memcmp(type, "PSG ", 4)) {
        const sn76489_snapshot_t *s=&state->psg;
        for (unsigned k=0;k<8;++k) esnap_put16(p+k*2,s->registers[k]);
        p[16]=s->latched_register;
        for (unsigned k=0;k<3;++k) esnap_put32(p+20+k*4,s->tone_phases[k]);
        esnap_put32(p+32,s->noise_phase); esnap_put32(p+36,s->noise_shift_register);
        esnap_put32(p+40,s->write_count); esnap_put16(p+44,s->last_write<0?65535:s->last_write);
        return 48;
    }
    if (!memcmp(type, "EXEC", 4)) { p[0]=!!state->paused; return 1; }
    return 0;
}
