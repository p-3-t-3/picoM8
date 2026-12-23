// Test: reset Z80 musí dát stejný stav jako zapnutí (všechny registry).
// Spouští se přes „make test“ v ports/libretro.
#include <stdio.h>
#include <string.h>
#include "z80.h"
static uint8_t mem[65536];
static uint8_t mr(uint16_t a){return mem[a];} static void mw(uint16_t a,uint8_t v){mem[a]=v;}
static uint8_t ir(uint16_t p){return 0xFF;} static void iw(uint16_t p,uint8_t v){}
static void dump(const char *t, const z80_state_t *s){
 printf("%-10s AF=%02X%02X BC=%02X%02X DE=%02X%02X HL=%02X%02X AF'=%02X%02X BC'=%02X%02X DE'=%02X%02X HL'=%02X%02X IX=%04X IY=%04X I=%02X R=%02X SP=%04X PC=%04X IM=%d IFF=%d%d\n",t,
 s->a,s->f,s->b,s->c,s->d,s->e,s->h,s->l,s->a_prime,s->f_prime,s->b_prime,s->c_prime,s->d_prime,s->e_prime,s->h_prime,s->l_prime,s->ix,s->iy,s->i,s->r,s->sp,s->pc,s->imode,s->iff1,s->iff2);}
int main(){
 z80_init(mr,mw,ir,iw);
 z80_state_t on, g, after; z80_get_state(&on); dump("zapnuti",&on);
 /* program: nastavi vsechny registry na nenulove a skonci HALT */
 const uint8_t prog[]={0x31,0x34,0x12, 0x01,0x11,0x11, 0x11,0x22,0x22, 0x21,0x33,0x33, 0xDD,0x21,0x44,0x44, 0xFD,0x21,0x55,0x55,
  0x3E,0x66, 0xED,0x47, 0xED,0x5E, 0xFB, 0xD9, 0x01,0x77,0x77, 0x11,0x88,0x88, 0x21,0x99,0x99, 0x08, 0x3E,0xAA, 0x37, 0x76};
 memcpy(mem,prog,sizeof prog);
 for(int k=0;k<40;k++) z80_run_instruction();
 z80_get_state(&g); dump("po behu",&g);
 z80_reset(); z80_get_state(&after); dump("po resetu",&after);
 /* porovnat bez R? R se po resetu nuluje, zapnuti take */
 int same = !memcmp(&on,&after,sizeof on);
 printf("reset == zapnuti: %s\n", same?"ANO":"NE");
 return !same;
}
