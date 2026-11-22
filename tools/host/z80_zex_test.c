// z80_zex_test.c — Frank Cringle's ZEXALL / ZEXDOC on the picoM8 Z80 core.
//
// The test binary is not part of picoM8 (GPL); the Makefile includes MAME's
// zexall.h from ZEX_DIR. A tiny CP/M BDOS (functions 2 and 9) prints the
// results. Every group must report "OK", except one known difference: the
// core has no MEMPTR register, so the undocumented X/Y bits of BIT n,(HL)
// differ from the real chip. That group must keep exactly its current CRC,
// so any other change in the core is still caught. An extra argument limits
// the run to the first N groups.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cpu/z80/z80.h"
#include ZEX_HEADER

#define KNOWN_GROUP "bit n,<b,c,d,e,h,l,(hl),a>"
#define KNOWN_CRC   "found:e6624aeb"

static uint8_t mem[0x10000];
static int ok, errors, known;

static void result_line(const char *line) {
    fputs(line, stdout);
    fflush(stdout);
    if (strstr(line, "OK")) ++ok;
    if (!strstr(line, "ERROR")) return;
    while (*line == '\r') ++line;
    if (!strncmp(line, KNOWN_GROUP, strlen(KNOWN_GROUP)) && strstr(line, KNOWN_CRC)) ++known;
    else ++errors;
}
static uint8_t rd(uint16_t a) { return mem[a]; }
static void wr(uint16_t a, uint8_t v) { mem[a] = v; }
static uint8_t in(uint16_t p) { (void)p; return 0xff; }
static void out(uint16_t p, uint8_t v) { (void)p; (void)v; }

int main(int argc, char **argv) {
    int max_groups = argc > 1 ? atoi(argv[1]) : 0;
    memcpy(mem + 0x100, zexall_binary, sizeof zexall_binary);
    mem[5] = 0xc9;                      // BDOS entry (trapped below)
    mem[6] = 0x00; mem[7] = 0xf0;       // top of TPA: the test's stack
    z80_init(rd, wr, in, out);
    z80_reset();
    z80_state_t s;
    z80_get_state(&s);
    s.pc = 0x100;
    s.sp = 0xf000;
    z80_set_state(&s);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    unsigned long long instructions = 0, tstates = 0;
    int line_len = 0;
    char line[128];
    for (;;) {
        int pc = z80_get_pc();
        if (pc == 0) break;
        if (pc == 5) {
            z80_get_state(&s);
            if (s.c == 2) {
                char ch = (char)s.e;
                if (line_len < (int)sizeof line - 1) line[line_len++] = ch;
                if (ch == '\n') {
                    line[line_len] = 0;
                    result_line(line);
                    line_len = 0;
                    if (max_groups && ok + errors + known >= max_groups) break;
                }
            } else if (s.c == 9) {
                for (uint16_t a = (uint16_t)((s.d << 8) | s.e); mem[a] != '$'; ++a) {
                    char ch = (char)mem[a];
                    if (line_len < (int)sizeof line - 1) line[line_len++] = ch;
                    if (ch == '\n') {
                        line[line_len] = 0;
                        result_line(line);
                        line_len = 0;
                    }
                }
                if (max_groups && ok + errors + known >= max_groups) break;
            }
        }
        tstates += (unsigned)z80_run_instruction();
        ++instructions;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double sec = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    printf("\n%d OK, %d known (no MEMPTR), %d ERROR; %llu instructions, %llu T in %.1f s (%.1f ns/instruction)\n",
           ok, known, errors, instructions, tstates, sec, sec * 1e9 / (double)instructions);
    if (errors || !ok || (!max_groups && ok + known != 67)) {
        puts("FAIL: ZEXALL");
        return 1;
    }
    puts("PASS: ZEXALL");
    return 0;
}
