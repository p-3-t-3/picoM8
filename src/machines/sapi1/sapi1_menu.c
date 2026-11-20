#include "sapi1.h"
#include "../../platform/menu.h"
#include <stdio.h>
#include <string.h>

static const char *const presets[] = {"ZPS-1 / MicroBASIC 2.4", "ZPS-2 / MIKOS + RAM-1", "MicroBASIC / JPR-1 RAM"};
static const char *const rom_names[] = {"prázdná", "MicroBASIC 2.4 / 2K RAM", "Monitor + MIKOS V4", "MicroBASIC 2.4 / 1K RAM"};

static const char *preset_name(void) {
    sapi1_config_t c;
    for (unsigned i = 0; i < SAPI1_PRESET_COUNT; ++i) {
        sapi1_config_preset(&c, i);
        if (!memcmp(&c, &sapi1->pending, sizeof c)) return presets[i];
    }
    return "vlastní";
}

static void preset_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    snprintf(line, size, "%s", presets[index]);
}

static void choose_preset(void) {
    int selected = menu_select_list("SAPI-1 sestava", "Sestava", SAPI1_PRESET_COUNT,
                                    0, preset_row, NULL, MENU_FLAG_CANCEL);
    if (selected >= 0) sapi1_config_preset(&sapi1->pending, (unsigned)selected);
}

static const char *keyboard_name(void) {
    return sapi1->pending.keyboard_consul ? "Consul ASCII" : "ANK-1 matrix";
}

static void keyboard_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    snprintf(line, size, "%s", index ? "Consul ASCII" : "ANK-1 matrix");
}

static void choose_keyboard(void) {
    int selected = menu_select_list("SAPI-1 klávesnice", "Klávesnice", 2,
        sapi1->pending.keyboard_consul, keyboard_row, NULL, MENU_FLAG_CANCEL);
    if (selected >= 0) sapi1->pending.keyboard_consul = (uint8_t)selected;
}

enum { VALUE_KB, VALUE_WINDOW, VALUE_DSM };
static void number_row(int index, char *line, size_t size, void *ctx) {
    unsigned kind = *(unsigned *)ctx;
    if (kind == VALUE_WINDOW)
        snprintf(line, size, "%d: %04X-%04X", index, index * 8192, index * 8192 + 8191);
    else if (kind == VALUE_DSM) snprintf(line, size, "%02X-%02X", 0x10 + index * 4, 0x13 + index * 4);
    else snprintf(line, size, "%d KB%s", index, index ? "" : " / vypnuto");
}

static void choose_number(const char *title, uint8_t *value, int count, unsigned kind) {
    int selected = menu_select_list(title, "Volba", count, *value, number_row, &kind, MENU_FLAG_CANCEL);
    if (selected >= 0) *value = (uint8_t)selected;
}

static const char *rom_name(unsigned index) {
    const sapi1_rom_ref_t *ref = &sapi1->pending.rom[index];
    return ref->source == SAPI1_ROM_SD ? sd_base_name(ref->path) : rom_names[ref->source];
}

static void rom_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    if (index < SAPI1_ROM_SD) snprintf(line, size, "%s", rom_names[index]);
    else {
        const sd_file_entry_t *entry = sd_file_browser_get(index - SAPI1_ROM_SD);
        snprintf(line, size, "SD %s", entry ? entry->name : "?");
    }
}

static void choose_rom(unsigned bank) {
    sd_file_browser_scan("/sapi1/roms", "rom,bin");
    int selected = menu_select_list("SAPI-1 obraz ROM", "ROM", SAPI1_ROM_SD + sd_file_browser_count(),
        sapi1->pending.rom[bank].source == SAPI1_ROM_SD ? 0 : sapi1->pending.rom[bank].source,
        rom_row, NULL, MENU_FLAG_CANCEL);
    if (selected >= 0) {
        sapi1_rom_ref_t ref;
        memset(&ref, 0, sizeof ref);
        if (selected < SAPI1_ROM_SD) ref.source = (uint8_t)selected;
        else {
            const sd_file_entry_t *entry = sd_file_browser_get(selected - SAPI1_ROM_SD);
            if (!sd_file_entry_usable(entry)) {
                menu_message("ROM nelze vybrat:", sd_file_entry_error(entry));
                sd_file_browser_release(); return;
            }
            ref.source = SAPI1_ROM_SD;
            sd_copy_name(ref.path, sizeof ref.path, entry->path);
        }
        sapi1->pending.rom[bank] = ref;
    }
    sd_file_browser_release();
}

static void slots_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    snprintf(line, size, "X%d   %s", index + 1, sapi1_board_name(sapi1->pending.slots[index]));
}

static void inventory_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    int slot = -1;
    for (unsigned i = 0; index && i < 8; ++i)
        if (sapi1->pending.slots[i] == index) slot = (int)i;
    if (slot >= 0) snprintf(line, size, "%s / v X%d (přesunout)", sapi1_board_name(index), slot + 1);
    else snprintf(line, size, "%s", sapi1_board_name(index));
}

static void choose_board(unsigned slot) {
    int board = menu_select_list("Osazená deska", "Deska", SAPI1_BOARD_COUNT,
        sapi1->pending.slots[slot], inventory_row, NULL, MENU_FLAG_CANCEL);
    if (board < 0) return;
    if (board) {
        for (unsigned i = 0; i < 8; ++i)
            if (i != slot && sapi1->pending.slots[i] == board)
                sapi1->pending.slots[i] = sapi1->pending.slots[slot];
    }
    sapi1->pending.slots[slot] = (uint8_t)board;
}

static sapi1_rem_config_t *slot_rem(unsigned slot) {
    return &sapi1->pending.rem[sapi1->pending.slots[slot] == SAPI1_REM_B];
}

static void board_row(int index, char *line, size_t size, void *ctx) {
    unsigned slot = *(unsigned *)ctx;
    unsigned board = sapi1->pending.slots[slot];
    sapi1_config_t *c = &sapi1->pending;
    if (!index) { snprintf(line, size, "Deska: %s", sapi1_board_name(board)); return; }
    if (board == SAPI1_JPR) {
        if (index == 1) snprintf(line, size, "Dekódování ROM: %d KB", c->jpr_rom_8k ? 8 : 4);
        if (index == 2) snprintf(line, size, "ROM: %s", rom_name(0));
        if (index == 3) snprintf(line, size, "RAM na desce: %s", c->jpr_ram ? "1 KB / 2000-23FF" : "vypnuta");
    } else if (board == SAPI1_REM_A || board == SAPI1_REM_B) {
        sapi1_rem_config_t *r = slot_rem(slot);
        unsigned bank = board == SAPI1_REM_B ? 3 : 1;
        if (index == 1) snprintf(line, size, "Osazená RAM: %d KB", r->ram_kb);
        if (index == 2) snprintf(line, size, "RAM R-%d: %04X", r->ram_window, r->ram_window * 8192);
        if (index == 3) snprintf(line, size, "Typ EPROM: %s", r->eprom_2716 ? "2716 / řady E+F" : "2708 / řada E");
        if (index >= 4) {
            unsigned row = (unsigned)(index - 4) / 3;
            switch ((index - 4) % 3) {
            case 0: snprintf(line, size, "Řada %c připojena: %s", 'E' + row, r->enabled[row] ? "ano" : "ne"); break;
            case 1: snprintf(line, size, "Řada %c okno: %d / %04X", 'E' + row, r->window[row], r->window[row] * 8192); break;
            case 2: snprintf(line, size, "Řada %c ROM: %s", 'E' + row, rom_name(bank + row)); break;
            }
        }
    } else if (board == SAPI1_RAM) {
        if (index == 1) snprintf(line, size, "Osazená RAM: %d KB", c->ram_kb);
        if (index == 2) snprintf(line, size, "Propojka S1: %d", (c->ram_jumpers >> 1) & 1);
        if (index == 3) snprintf(line, size, "Propojka S2: %d", c->ram_jumpers & 1);
    } else if (board == SAPI1_DSM) snprintf(line, size, "Adresa I/O: %02X-%02X", c->dsm_base, c->dsm_base + 3);
}

static void configure_slot(unsigned slot) {
    int selected = 0;
    char title[32];
    snprintf(title, sizeof title, "SAPI-1 slot X%u", slot + 1);
    for (;;) {
        unsigned board = sapi1->pending.slots[slot];
        int count = board == SAPI1_JPR || board == SAPI1_RAM ? 4 :
                    board == SAPI1_DSM ? 2 :
                    board == SAPI1_REM_A || board == SAPI1_REM_B ?
                    (slot_rem(slot)->eprom_2716 ? 10 : 7) : 1;
        selected = menu_select_list(title, "Volba", count, selected < count ? selected : 0,
                                    board_row, &slot, MENU_FLAG_CANCEL);
        if (selected < 0) return;
        if (!selected) { choose_board(slot); continue; }
        sapi1_config_t *c = &sapi1->pending;
        if (board == SAPI1_JPR) {
            if (selected == 1) c->jpr_rom_8k ^= 1;
            if (selected == 2) choose_rom(0);
            if (selected == 3) c->jpr_ram ^= 1;
        } else if (board == SAPI1_REM_A || board == SAPI1_REM_B) {
            sapi1_rem_config_t *r = slot_rem(slot);
            if (selected == 1) choose_number("REM-1 osazená RAM", &r->ram_kb, 9, VALUE_KB);
            if (selected == 2) choose_number("REM-1 okno RAM", &r->ram_window, 8, VALUE_WINDOW);
            if (selected == 3) { r->eprom_2716 ^= 1; if (!r->eprom_2716) r->enabled[1] = 0; }
            if (selected >= 4) {
                unsigned row = (unsigned)(selected - 4) / 3;
                switch ((selected - 4) % 3) {
                case 0: r->enabled[row] ^= 1; break;
                case 1: choose_number("REM-1 okno EPROM", &r->window[row], 8, VALUE_WINDOW); break;
                case 2: choose_rom((board == SAPI1_REM_B ? 3 : 1) + row); break;
                }
            }
        } else if (board == SAPI1_RAM) {
            if (selected == 1) choose_number("RAM-1 osazená RAM", &c->ram_kb, 49, VALUE_KB);
            if (selected == 2) c->ram_jumpers ^= 2;
            if (selected == 3) c->ram_jumpers ^= 1;
        } else if (board == SAPI1_DSM) {
            uint8_t base = (c->dsm_base - 0x10) / 4;
            choose_number("DSM-1 adresa I/O", &base, 4, VALUE_DSM);
            c->dsm_base = 0x10 + base * 4;
        }
    }
}

static void choose_slots(void) {
    int selected = 0;
    for (;;) {
        selected = menu_select_list("SAPI-1 sloty", "Slot", 8, selected,
                                    slots_row, NULL, MENU_FLAG_CANCEL);
        if (selected < 0) return;
        configure_slot((unsigned)selected);
    }
}

static void tape_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    const sd_file_entry_t *entry = index ? sd_file_browser_get(index - 1) : NULL;
    snprintf(line, size, "%s", index ? (entry ? entry->name : "?") : "-- vyjmout kazetu");
}

static void choose_tape(void) {
    sd_file_browser_scan("/sapi1/tapes", "s1t");
    int selected = menu_select_list("SAPI-1 kazeta", "S1T", 1 + sd_file_browser_count(),
                                    0, tape_row, NULL, MENU_FLAG_CANCEL);
    if (selected >= 0) {
        const sd_file_entry_t *entry = selected ? sd_file_browser_get(selected - 1) : NULL;
        if (selected && !sd_file_entry_usable(entry))
            menu_message("Kazetu nelze vybrat:", sd_file_entry_error(entry));
        else if (!sapi1_storage_mount(entry ? entry->path : ""))
            menu_message("Kazetu nelze vložit:", sapi1_storage_error());
    }
    sd_file_browser_release();
}

static void open_menu(void) { sapi1->pending = sapi1->config; }
static void cancel_menu(void) { sapi1->pending = sapi1->config; }
static const char *slots_detail(void) { return "X1-X8"; }
static const char *screen_detail(void) {
    return sapi1_monitor_color_name(sapi1_monitor_color_get());
}
static const char *apply_detail(void) {
    return memcmp(&sapi1->pending, &sapi1->config, sizeof sapi1->config) ? "s resetem" : "beze změn";
}
enum { ITEM_PRESET, ITEM_SLOTS, ITEM_KEYBOARD, ITEM_APPLY, ITEM_TAPE,
       ITEM_REWIND, ITEM_SCREEN };
static const machine_menu_item_t items[] = {
    [ITEM_PRESET]   = {"Sestava", preset_name, NULL},
    [ITEM_SLOTS]    = {"Sloty", slots_detail, NULL},
    [ITEM_KEYBOARD] = {"Klávesnice", keyboard_name, NULL},
    [ITEM_APPLY]    = {"Použít změny", apply_detail, NULL},
    [ITEM_TAPE]     = {"Kazeta", sapi1_storage_tape_name, NULL},
    [ITEM_REWIND]   = {"Převinout kazetu", NULL, NULL},
    [ITEM_SCREEN]   = {"Obraz", screen_detail, sapi1_monitor_color_value},
};

// The active setup is remembered on SD like every machine's last choice.
static void remember_setup(void) {
    if (!sapi1_storage_save_config(&sapi1->config))
        menu_message("Nastavení nelze uložit:", sapi1_storage_error());
}

static machine_menu_result_t select_item(int index) {
    switch (index) {
    case ITEM_PRESET: choose_preset(); break;
    case ITEM_SLOTS: choose_slots(); break;
    case ITEM_KEYBOARD: choose_keyboard(); break;
    case ITEM_TAPE: choose_tape(); break;
    case ITEM_REWIND: sapi1_tape_rewind(); break;
    case ITEM_SCREEN:
        sapi1_monitor_color_set((sapi1_monitor_color_get() + 1) % SAPI1_MONITOR_COUNT);
        break;
    case ITEM_APPLY:
        if (!memcmp(&sapi1->pending, &sapi1->config, sizeof sapi1->config)) return MACHINE_MENU_RESUME;
        if (sapi1_storage_apply(&sapi1->pending)) {
            remember_setup();
            return MACHINE_MENU_RESET;
        }
        menu_message("Nastavení nelze použít:", sapi1_storage_error());
        break;
    }
    return MACHINE_MENU_STAY;
}

const machine_menu_t sapi1_menu = {
    .items = items, .count = sizeof items / sizeof items[0],
    .open = open_menu, .select = select_item, .cancel = cancel_menu,
};

static void startup_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    if (index == 0) snprintf(line, size, "Sestava: %s", preset_name());
    if (index == 1) snprintf(line, size, "Sloty: X1-X8");
    if (index == 2) snprintf(line, size, "Klávesnice: %s", keyboard_name());
    if (index == 3) snprintf(line, size, "Spustit SAPI-1");
}

int sapi1_menu_prepare(void) {
    if (!sapi1_allocate()) { menu_message("SAPI-1 nelze spustit:", "Málo paměti"); return 0; }
    sapi1_config_preset(&sapi1->pending, SAPI1_ZPS1);
    int saved = sapi1_storage_load_config(&sapi1->pending);
    if (!saved && sapi1_storage_error()[0])
        menu_message("Použije se výchozí ZPS-1:", sapi1_storage_error());
    sapi1_config_t loaded = sapi1->pending;
    int selected = 3;
    for (;;) {
        selected = menu_select_list("SAPI-1 nastavení", "Volba", 4, selected,
                                    startup_row, NULL, MENU_FLAG_CANCEL);
        if (selected < 0) { sapi1_release(); return 0; }
        if (selected == 0) choose_preset();
        if (selected == 1) choose_slots();
        if (selected == 2) choose_keyboard();
        if (selected == 3) {
            if (sapi1_storage_apply(&sapi1->pending)) {
                if (!saved || memcmp(&loaded, &sapi1->config, sizeof loaded))
                    remember_setup();
                return 1;
            }
            menu_message("SAPI-1 nelze spustit:", sapi1_storage_error());
        }
    }
}
