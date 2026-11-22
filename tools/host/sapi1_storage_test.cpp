#include "ondra_test_support.h"
#include "machines/sapi1/sapi1.h"
#include "cpu/i8080/i8080.h"
#include "platform/menu.h"

struct event_t { const char *title; int selection; };
static std::vector<event_t> events;
static size_t event_index;
static unsigned messages;
static int item_id(const char *label) {
    for (int i = 0; i < sapi1_menu.count; ++i)
        if (!strcmp(sapi1_menu.items[i].label, label)) return i;
    assert(!"Missing SAPI-1 menu item");
    return -1;
}
extern "C" {
void menu_message(const char *, const char *) { ++messages; }
void menu_set_subtitle(const char *) {}
int menu_select_list(const char *title, const char *, int count, int,
                     menu_row_fn row, void *ctx, unsigned) {
    assert(event_index < events.size());
    event_t next = events[event_index++];
    assert(!strcmp(title, next.title));
    assert(next.selection < count);
    char line[128];
    for (int i = 0; i < count; ++i) {
        memset(line, 0, sizeof line); row(i, line, sizeof line, ctx);
        assert(line[0] && memchr(line, 0, sizeof line));
    }
    return next.selection;
}
}

static void run_menu(int item, std::initializer_list<event_t> script) {
    events = script; event_index = 0;
    sapi1_menu.select(item);
    assert(event_index == events.size());
}

static void preserved(const sapi1_config_t &before, const i8080_state_t &cpu) {
    assert(!memcmp(&before, &sapi1->config, sizeof before));
    i8080_state_t after = {}; i8080_get_state(&after);
    assert(after.pc == cpu.pc && after.cycles == cpu.cycles);
    assert(machine_ram[0x4000] == 0xa5);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    root = ".sapi1-test/sd";
    ::mkdir(".sapi1-test", 0700); ::mkdir(root.c_str(), 0700);
    ::mkdir((root + "/sapi1").c_str(), 0700);
    ::mkdir((root + "/sapi1/roms").c_str(), 0700);
    ::mkdir((root + "/sapi1/tapes").c_str(), 0700);
    sapi1_config_t c;
    sapi1_config_preset(&c, SAPI1_ZPS1);
    assert(sapi1_storage_apply(&c)); sapi1_bus_boot();
    assert(sapi1_storage_save_config(&c));
    sapi1_config_t loaded = {};
    assert(sapi1_storage_load_config(&loaded));
    assert(!memcmp(&c, &loaded, sizeof c));
    sapi1_config_t other; sapi1_config_preset(&other, SAPI1_ZPS2);
    write_budget = 8;
    assert(!sapi1_storage_save_config(&other));
    write_budget = -1;
    assert(sapi1_storage_load_config(&loaded));
    assert(!memcmp(&c, &loaded, sizeof c)); /* Short writes retain the previous setup. */

    machine_ram[0x4000] = 0xa5;
    i8080_state_t cpu = {}; i8080_get_state(&cpu);
    sapi1_config_t before = sapi1->config;
    sapi1_menu.open();
    int screen = item_id("Obraz");
    int initial_color = sapi1_monitor_color_get();
    for (int i = 1; i <= SAPI1_MONITOR_COUNT; ++i) {
        assert(sapi1_menu.select(screen) == MACHINE_MENU_STAY);
        assert(sapi1_monitor_color_get() == (initial_color + i) % SAPI1_MONITOR_COUNT);
        assert(!strcmp(sapi1_menu.items[screen].detail(), sapi1_monitor_color_name(sapi1_monitor_color_get())));
        assert(sapi1_menu.items[screen].swatch() == sapi1_monitor_color_value());
        preserved(before, cpu);
    }
    sapi1_menu.select(screen);
    sapi1_menu.cancel();
    assert(sapi1_monitor_color_get() != initial_color); /* Display choices are immediate. */
    sapi1_monitor_color_set(initial_color);
    sapi1_menu.open();
    sapi1->pending.rem[0].ram_window = 0;
    unsigned old_messages = messages;
    assert(sapi1_menu.select(item_id("Použít změny")) == MACHINE_MENU_STAY && messages == old_messages + 1);
    preserved(before, cpu);
    sapi1_menu.cancel();
    assert(!memcmp(&sapi1->pending, &before, sizeof before));

    sapi1_menu.open();
    run_menu(item_id("Sestava"), {{"SAPI-1 sestava", SAPI1_ZPS2}});
    assert(!memcmp(&sapi1->config, &before, sizeof before));
    assert(sapi1_menu.select(item_id("Použít změny")) == MACHINE_MENU_RESET);
    sapi1_bus_reset(0); assert(machine_ram[0x4000] == 0);
    sapi1_menu.open();
    run_menu(item_id("Klávesnice"), {{"SAPI-1 klávesnice", 1}});
    assert(sapi1->pending.keyboard_consul && !sapi1->config.keyboard_consul);
    sapi1_menu.cancel(); assert(!sapi1->pending.keyboard_consul);
    sapi1_menu.open();
    run_menu(item_id("Sloty"), {{"SAPI-1 sloty", 6}, {"SAPI-1 slot X7", 0},
                 {"Osazená deska", SAPI1_AND}, {"SAPI-1 slot X7", -1},
                 {"SAPI-1 sloty", -1}});
    assert(sapi1->pending.slots[6] == SAPI1_AND && !sapi1->pending.slots[1]);
    assert(sapi1_menu.select(item_id("Použít změny")) == MACHINE_MENU_RESET);
    sapi1_bus_reset(0);

    /* Missing, oversized and partially readable ROMs never alter the live machine. */
    machine_ram[0x4000] = 0xa5; i8080_get_state(&cpu); before = sapi1->config;
    sapi1_menu.open(); sapi1->pending.rom[1].source = SAPI1_ROM_SD;
    strcpy(sapi1->pending.rom[1].path, "/sapi1/roms/no-such-file.rom");
    assert(!sapi1_storage_apply(&sapi1->pending)); preserved(before, cpu);
    write_file(root + "/sapi1/roms/oversize.rom", std::vector<uint8_t>(8193, 0xff));
    strcpy(sapi1->pending.rom[1].path, "/sapi1/roms/oversize.rom");
    assert(!sapi1_storage_apply(&sapi1->pending)); preserved(before, cpu);
    write_file(root + "/sapi1/roms/valid.rom", std::vector<uint8_t>(sapi1_basic_rom, sapi1_basic_rom + 4096));
    strcpy(sapi1->pending.rom[1].path, "/sapi1/roms/valid.rom");
    read_budget = 10;
    assert(!sapi1_storage_apply(&sapi1->pending)); read_budget = -1;
    preserved(before, cpu);
    assert(sapi1_storage_apply(&sapi1->pending));
    assert(sapi1->rom[1].owned && sapi1->rom[1].size == 4096);
    assert(!memcmp(sapi1->rom[1].data, sapi1_basic_rom, 4096));

    /* Real cached SD cassette reader, including corruption and failed replacement. */
    std::string fixture = std::string(argv[1]) + "/tapes/sapi-hadej-microbasic2k.s1t";
    if (!std::ifstream(fixture).good())
        fixture = std::string(argv[1]) + "/tape/sapi-hadej-microbasic2k.s1t";
    std::vector<uint8_t> tape = read_file(fixture);
    write_file(root + "/sapi1/tapes/game.s1t", tape);
    assert(sapi1_storage_mount("/sapi1/tapes/game.s1t"));
    machine_tape_status_t tape_status = {};
    assert(sapi1_machine.tape_status(&tape_status));
    assert(!strcmp(tape_status.name, "game.s1t") && tape_status.percent == 0);
    void *old_reader = sapi1->tape.ctx;
    tape.push_back(0x80); write_file(root + "/sapi1/tapes/broken.s1t", tape);
    assert(!sapi1_storage_mount("/sapi1/tapes/broken.s1t") && sapi1->tape.ctx == old_reader);
    sapi1->dsm_control = 0x38; sapi1->uart_control = 0x0f;
    int got = 0;
    for (unsigned i = 0; i < 40000000 && !got; i += 1000) {
        sapi1_tape_advance(1000);
        if (sapi1_tape_byte() >= 0) got = 1;
    }
    assert(got && !sapi1->tape.failed);
    assert(sapi1_machine.tape_status(&tape_status));
    assert(tape_status.percent > 0 && tape_status.percent < 100);
    sapi1_tape_rewind();
    assert(sapi1_machine.tape_status(&tape_status) && !tape_status.percent);
    assert(sapi1_storage_mount("") && !sapi1->tape.read);
    assert(!sapi1_machine.tape_status(&tape_status));

    /* Applying remembers the active setup; edits left by Esc are not saved. */
    sapi1_menu.open(); sapi1->pending.keyboard_consul ^= 1;
    uint8_t applied_keyboard = sapi1->pending.keyboard_consul;
    assert(sapi1_menu.select(item_id("Použít změny")) == MACHINE_MENU_RESET);
    sapi1_menu.open(); sapi1->pending.keyboard_consul ^= 1; sapi1_menu.cancel();
    assert(sapi1_storage_load_config(&loaded));
    assert(!memcmp(&loaded, &sapi1->config, sizeof loaded));
    assert(loaded.keyboard_consul == applied_keyboard);
    events = {{"SAPI-1 nastavení", -1}}; event_index = 0;
    assert(!sapi1_menu_prepare() && !sapi1 && event_index == events.size());
    events = {{"SAPI-1 nastavení", 3}}; event_index = 0;
    assert(sapi1_menu_prepare() && sapi1 && event_index == events.size());
    assert(!memcmp(&loaded, &sapi1->config, sizeof loaded));
    sapi1_release(); assert(!sapi1);
    puts("SAPI-1: nested menus, pending/apply/cancel, ROM failures, SD tape and remembered setup passed");
    return 0;
}
