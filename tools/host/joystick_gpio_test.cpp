#include "../../ports/raspi/src/circle_joystick.h"
#include "joystick.h"
#include <circle/gpiopin.h>
#include "fb_draw.h"
#include "usb_keyboard_input.h"
#include "hid_keys.h"
#include <cstdio>
#include <cstring>
#include <vector>

uint32_t test_gpio_levels;
TGPIOMode test_gpio_modes[32];
unsigned test_gpio_assignments;

struct Step { uint8_t joystick, modifiers, key, slot; };
static std::vector<Step> script;
static unsigned poll, draws, contacts, prompts, clears;
static bool menu_active;
static const unsigned pins[] = { 6, 7, 8, 9, 16 };
static uint8_t drawn_state;

extern "C" {
void vga_menu_view(int active) { menu_active=active!=0; }
void vga_clear(uint8_t color) { assert(menu_active && color==C_BG); }
void fb_draw_begin(void) {
    assert(menu_active && poll>0);
    if(draws) assert(contacts==31);
    contacts=0; ++draws; drawn_state=script[poll-1].joystick;
}
void fb_draw_text(int x,int y,const char *text,uint8_t fg,uint8_t bg,int scale,int opaque) {
    (void)scale; (void)opaque;
    assert(menu_active && bg==C_BG);
    if(x==240) {
        unsigned contact=(unsigned)(y-88)/24;
        assert(contact<5 && !(contacts&(1u<<contact)));
        bool pressed=drawn_state&(1u<<contact);
        assert(!std::strcmp(text,pressed?"PRESS":"---"));
        assert(fg==(pressed?C_ACCENT:C_DIM));
        contacts|=1u<<contact;
    }
    if(y==224) { assert(std::strstr(text,"Any key") && std::strstr(text,"picoM8")); ++prompts; }
}
void usb_keyboard_host_task(void) {
    assert(menu_active && poll<script.size());
    const Step &step=script[poll++];
    test_gpio_levels=~uint32_t(0);
    for(unsigned i=0;i<5;++i)
        if(step.joystick&(1u<<i)) test_gpio_levels&=~(1u<<pins[i]);
}
void usb_keyboard_input_get_report(uint8_t *modifiers,uint8_t keys[6]) {
    assert(poll && modifiers && keys);
    const Step &step=script[poll-1];
    *modifiers=step.modifiers; std::memset(keys,0,6); keys[step.slot]=step.key;
}
void usb_keyboard_input_clear_report(void) {
    assert(poll==script.size() && !script.back().modifiers && !script.back().key); ++clears;
}
void sleep_ms(uint32_t delay) { assert(delay==1 || delay==10); }
}

static void diagnostic(const std::vector<Step> &steps) {
    script=steps; poll=draws=contacts=prompts=clears=0; menu_active=false;
    raspim8_joystick_test();
    assert(poll==script.size() && clears==1 && !menu_active);
    assert(draws && contacts==31 && draws==prompts);
}

int main() {
    assert(joystick_read() == 0); // Safe before hardware initialization.
    raspim8_joystick_init();
    raspim8_joystick_init();
    assert(test_gpio_assignments == 5);
    const unsigned pins[] = { 6, 7, 8, 9, 16 };
    uint32_t input_mask = 0;
    for (unsigned pin : pins) input_mask |= 1u << pin;
    for (unsigned pin = 0; pin < 32; ++pin)
        assert(test_gpio_modes[pin] == ((input_mask & (1u << pin))
               ? GPIOModeInputPullUp : GPIOModeUnknown));

    // Exercise every contact combination, including diagonals and fire.
    for (unsigned state = 0; state < 32; ++state) {
        test_gpio_levels = ~uint32_t(0);
        for (unsigned i = 0; i < 5; ++i)
            if (state & (1u << i)) test_gpio_levels &= ~(1u << pins[i]);
        assert(joystick_read() == state);
        // Unrelated low pins (including future fire 2 and the video switch)
        // must not affect the result.
        test_gpio_levels &= input_mask;
        assert(joystick_read() == state);
    }
    std::puts("PASS: joystick GPIO pull-ups, isolation and all 32 contact combinations");
    // Joystick changes never dismiss the page: all 32 combinations are
    // displayed live before an ordinary keyboard key acknowledges it.
    std::vector<Step> live;
    for(unsigned state=0;state<32;++state) live.push_back({(uint8_t)state,0,0,0});
    live.push_back({31,0,0x04,5}); live.push_back({31,0,0x04,5}); live.push_back({31,0,0,0});
    diagnostic(live); assert(draws==32);
    const uint8_t keys[]={HID_ENTER,HID_KP_ENTER,HID_ESC,HID_SCROLL_LOCK,HID_DOWN,0x39};
    for(uint8_t key:keys) diagnostic({{0,0,0,0},{0,0,key,0},{0,0,0,0}});
    for(unsigned bit=0;bit<8;++bit)
        diagnostic({{0,0,0,0},{0,(uint8_t)(1u<<bit),0,0},{0,0,0,0}});
    // Keys held during boot cannot skip the page. A fresh press is needed,
    // and every modifier/key must be released before the logo can start.
    diagnostic({{0,0,HID_ENTER,0},{0,0,HID_ENTER,0},{0,0,0,0},
                {0,HID_MOD_LSHIFT,0x04,0},{0,HID_MOD_LSHIFT,0,0},{0,0,0,0}});
    diagnostic({{0,HID_MOD_LCTRL,0,0},{0,0,0,0},{0,0,HID_ESC,0},{0,0,0,0}});
    // HID rollover/error usages are not a keyboard acknowledgement.
    diagnostic({{0,0,1,0},{0,0,2,0},{0,0,3,0},{0,0,0x04,0},{0,0,0,0}});
    std::puts("PASS: boot joystick live display, any key/modifier, held-key guard, full release and HID error handling");

}
