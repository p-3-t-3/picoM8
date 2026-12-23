// Test: joystick SORDu. Port 37h = jen směry (bit 0 vpravo, 1 nahoru,
// 2 vlevo, 3 dolů), tlačítka = klávesy 1 a 2 (řádek 1, bit 0 a 1),
// numerická 2/4/6/8 nepíše číslice.
// Spouští se přes „make test“ v ports/libretro.
#include <stdio.h>
#include "sordm5.h"
#include "usb_keyboard_input.h"

int main(void) {
    static const struct {
        unsigned char kp; const char *name;
        unsigned char port37, row0, row1, row5;
    } t[] = {
        { 0x5e, "vpravo (KP6)",  0x01, 0x00, 0x00, 0x00 },
        { 0x60, "nahoru (KP8)",  0x02, 0x00, 0x00, 0x00 },
        { 0x5c, "vlevo  (KP4)",  0x04, 0x00, 0x00, 0x00 },
        { 0x5a, "dolu   (KP2)",  0x08, 0x00, 0x00, 0x00 },
        { 0x5d, "tlac.1 (KP5)",  0x00, 0x00, 0x01, 0x00 },
        { 0x62, "tlac.2 (KP0)",  0x00, 0x00, 0x02, 0x00 },
        { 0x59, "cislo 1 (KP1)", 0x00, 0x00, 0x01, 0x00 },
        { 0x00, "klid",          0x00, 0x00, 0x00, 0x00 },
    };
    int bad = 0;
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; ++i) {
        uint8_t keys[6] = { t[i].kp };
        usb_keyboard_input_set_report(0, keys);
        sordm5_keyboard_update();
        uint8_t p = sordm5_joystick(), r0 = sordm5_keyboard_row(0),
                r1 = sordm5_keyboard_row(1), r5 = sordm5_keyboard_row(5);
        int ok = p == t[i].port37 && r0 == t[i].row0 && r1 == t[i].row1 &&
                 r5 == t[i].row5;
        printf("%-14s port37=%02X Y0=%02X Y1=%02X Y5=%02X  %s\n",
               t[i].name, p, r0, r1, r5, ok ? "OK" : "CHYBA");
        bad |= !ok;
    }
    return bad;
}
