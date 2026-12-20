#if defined(PICOM8_PMD85_HOST_SD)
// The PMD regression build reuses Circle's SD API with ordinary host files.
#include "../../ports/raspi/src/compat/SD.h"
#include "../../src/platform/sd_files.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <algorithm>

struct RaspiM8FileImpl { FILE *file; unsigned refs; };
static std::string test_root, hidden_file;
static int card_present = 1, read_budget = -1;
extern "C" void pmd85_host_root(const char *root) { test_root = root; }
extern "C" void pmd85_host_card(int value) { card_present = value; }
extern "C" void pmd85_host_hide(const char *name) { hidden_file = name; }
extern "C" void pmd85_host_read_budget(int value) { read_budget = value; }
static std::string host_path(const char *path) {
    if (!hidden_file.empty() && hidden_file == sd_base_name(path)) return "";
    return std::strncmp(path, "/pmd85/", 7) == 0 ? test_root + "/" + (path+7) : path;
}
File::File(const File &other) : impl_(other.impl_) { if (impl_) ++impl_->refs; }
File &File::operator=(const File &other) {
    if (this != &other) { release(); impl_ = other.impl_; if (impl_) ++impl_->refs; }
    return *this;
}
File::~File() { release(); }
void File::release() {
    if (impl_ && --impl_->refs == 0) { close(); delete impl_; }
    impl_ = nullptr;
}
File::operator bool() const { return impl_ && impl_->file; }
void File::close() { if (*this) { fclose(impl_->file); impl_->file = nullptr; } }
int File::read(void *buf, size_t size) {
    if (!*this || read_budget == 0) return -1;
    if (read_budget > 0) size = std::min(size, (size_t)read_budget);
    int got = (int)fread(buf, 1, size, impl_->file);
    if (read_budget > 0) read_budget -= got;
    return got;
}
bool File::seek(uint32_t pos) { return *this && fseek(impl_->file, pos, SEEK_SET) == 0; }
uint32_t File::size() {
    if (!*this) return 0;
    long pos = ftell(impl_->file);
    fseek(impl_->file, 0, SEEK_END);
    long size = ftell(impl_->file);
    fseek(impl_->file, pos, SEEK_SET);
    return (uint32_t)size;
}
SDClass SD;
File SDClass::open(const char *path, int) {
    FILE *file = card_present ? fopen(host_path(path).c_str(), "rb") : nullptr;
    return file ? File(new RaspiM8FileImpl{file, 1}) : File();
}
bool SDClass::exists(const char *path) { return (bool)open(path); }
extern "C" int sd_card_init(void) { return card_present; }
extern "C" const char *sd_card_last_error(void) { return "No test SD card"; }
extern "C" void sd_copy_name(char *dst, size_t size, const char *src) { snprintf(dst,size,"%s",src); }
extern "C" int sd_name_compare(const char *a, const char *b) { return strcasecmp(a,b); }
extern "C" const char *sd_base_name(const char *path) { const char *s = strrchr(path,'/'); return s ? s+1 : path; }
extern "C" void sd_join_path(char *dst, size_t size, const char *dir, const char *name) { snprintf(dst,size,"%s/%s",dir,name); }
int sd_read_exact(File &file, uint8_t *dst, size_t size) {
    while (size) {
        int got = file.read(dst, std::min(size, (size_t)512));
        if (got <= 0) return 0;
        dst += got; size -= (size_t)got;
    }
    return 1;
}
extern "C" int sd_file_browser_scan(const char *, const char *) { return 1; }
extern "C" int sd_file_browser_count(void) { return 0; }
extern "C" const sd_file_entry_t *sd_file_browser_get(int) { return nullptr; }
extern "C" void sd_file_browser_release(void) {}
extern "C" int sd_file_entry_usable(const sd_file_entry_t *) { return 1; }
extern "C" const char *sd_file_entry_error(const sd_file_entry_t *) { return ""; }

#elif defined(PICOM8_PMD85_MODEL_TEST)
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../src/machines/pmd85/pmd85_storage.h"
#include "../../src/platform/usb_keyboard_input.h"
#include "../../src/platform/menu.h"
// Include the real bus so tests can inspect address decoding without adding
// test-only memory/I/O accessors to the firmware's public API.
#include "../../src/machines/pmd85/pmd85_bus.c"

extern const machine_iface_t pmd85_machine;
extern void pmd85_host_root(const char *);
extern void pmd85_host_card(int);
extern void pmd85_host_hide(const char *);
extern void pmd85_host_read_budget(int);
static int next_model = -1, messages;
static uint8_t sound_bits;
static unsigned sound_changes;
void sn76489_pmd85_reset(void) { sound_bits = 0; }
void sn76489_pmd85_set_bits(uint8_t bits) { sound_bits = bits; ++sound_changes; }
void sn76489_pmd85_advance(uint32_t cycles) { (void)cycles; }
int menu_select_list(const char *title, const char *unit, int count, int selected,
                     menu_row_fn row, void *ctx, unsigned flags) {
    (void)title; (void)unit; (void)count; (void)selected; (void)flags;
    int choice = next_model;
    next_model = -1;
    if (choice >= 0) { char text[80]; row(choice,text,sizeof text,ctx); assert(text[0]); }
    return choice;
}
void menu_message(const char *title, const char *detail) { (void)title; (void)detail; ++messages; }
void menu_set_subtitle(const char *text) { (void)text; }

static uint8_t framebuffer[320*256];
static void frames(int count) {
    while (count--) {
        pmd85_machine.read_input();
        pmd85_machine.run_frame();
        video_consume(framebuffer,320);
    }
}
static void press_key(uint8_t modifiers, uint8_t usage) {
    uint8_t keys[6] = {usage,0,0,0,0,0};
    usb_keyboard_input_set_report(modifiers,keys);
    pmd85_keyboard_update();
    for (unsigned n=0;n<30000;++n) pmd85_bus_advance((uint32_t)i8080_step());
    usb_keyboard_input_clear_report();
    pmd85_keyboard_update();
    for (unsigned n=0;n<100000;++n) pmd85_bus_advance((uint32_t)i8080_step());
}
static void type_text(const char *text) {
    for (; *text; ++text) {
        uint8_t usage = *text == ' ' ? 0x2c : *text == '\n' ? 0x28 :
                        *text == ',' ? 0x36 :
                        *text >= 'A' && *text <= 'Z' ? (uint8_t)(*text-'A'+4) :
                        *text == '0' ? 0x27 : (uint8_t)(*text-'1'+0x1e);
        uint8_t keys[6] = {usage,0,0,0,0,0};
        usb_keyboard_input_set_report(0,keys);
        pmd85_keyboard_update();
        for (unsigned n=0;n<30000;++n) pmd85_bus_advance((uint32_t)i8080_step());
        usb_keyboard_input_clear_report();
        pmd85_keyboard_update();
        for (unsigned n=0;n<30000;++n) pmd85_bus_advance((uint32_t)i8080_step());
    }
    for (unsigned n=0;n<500000;++n) pmd85_bus_advance((uint32_t)i8080_step());
    video_publish();
    video_consume(framebuffer,320);
}

static void mapping_test(pmd85_variant_id_t id) {
    const pmd85_variant_t *variant = pmd85_variant_get(id);
    uint8_t rom[PMD85_MONITOR_MAX_SIZE];
    for (unsigned i=0;i<sizeof rom;++i) rom[i] = (uint8_t)((i>>8)^0xa5);
    assert(pmd85_load_monitor(rom,variant->monitor_size));
    pmd85_bus_init(variant);
    memset(machine_ram,0x5a,PMD85_RAM_SIZE);
    assert(mem_read(0) == rom[0]);
    assert(mem_read(0x2000) == rom[0]);
    if (id == PMD85_VARIANT_3) {
        for (unsigned addr=0;addr<0x10000;++addr) assert(mem_read((uint16_t)addr)==rom[addr&0x1fff]);
        mem_write(0xe000,0x12);
        mem_write(0xffff,0x34);
    } else {
        assert(mem_read(0x1000)==0xff);
        assert(mem_read(0x3000)==0xff);
        mem_write(0x8000,0x12);
        mem_write(0xafff,0x34);
    }
    io_write(0xf7,0x8a); // PCH inputs: both paging lines must stay high.
    io_write(0xf7,0x08); // BSR cannot override an input pin's pull-up.
    if (variant->all_ram) assert((io_read(0xf6)&0x30u)==0x30u);
    assert(mem_read(id==PMD85_VARIANT_3 ? 0xe000 : 0x8000)==rom[0]);
    io_write(0xf7,0x82); // PCH outputs; cleared latches disconnect ROM on 2A/3.
    assert(mem_read(0)==0x5a);
    if (variant->all_ram) {
        assert(mem_read(id==PMD85_VARIANT_3 ? 0xe000 : 0x8000)==0x12);
        assert(mem_read(id==PMD85_VARIANT_3 ? 0xffff : 0xafff)==0x34);
        for (unsigned addr=0x8000;addr<0x10000;++addr) {
            mem_write((uint16_t)addr,(uint8_t)(addr>>8));
            assert(mem_read((uint16_t)addr)==(uint8_t)(addr>>8));
        }
        io_write(0xf7,0x09); // ROM on, RAM underneath retained.
        assert(mem_read(id==PMD85_VARIANT_3 ? 0xe000 : 0x8000)==rom[0]);
        if (id==PMD85_VARIANT_2A) { assert(mem_read(0x9000)==0x90); assert(mem_read(0xb000)==0xb0); }
        if (id==PMD85_VARIANT_3) {
            io_write(0xf7,0x0b); // PC5 takes precedence over PC4.
            io_write(0xf7,0x08);
            assert(mem_read(0)==rom[0] && mem_read(0xc000)==rom[0]);
            io_write(0xf7,0x0a);
            assert(mem_read(0xe000)==0xe0);
        }
    } else {
        assert(mem_read(0x8000)==rom[0] && mem_read(0xa000)==rom[0]);
        assert(mem_read(0x9000)==0xff && mem_read(0xb000)==0xff);
        assert(machine_ram[0x8000]==0x5a && machine_ram[0xafff]==0x5a);
    }
    io_write(0x87,0x82); // Real PIO aliases used by BASIC sound routines.
    io_write(0x86,3);
    assert(io_read(0xf6)==3 && sound_bits==3 && sound_changes);
    io_write(0xf6,4);
    assert(io_read(0x86)==4 && sound_bits==4);
    mem_write(0x4000,0x77);
    pmd85_bus_reset(0);
    assert(machine_ram[0x4000]==0x77 && mem_read(0)==rom[0]);
    pmd85_bus_reset(1);
    assert(machine_ram[0x4000]==0 && mem_read(0)==rom[0]);
}

static int item_named(const char *name) {
    for (int i=0;i<pmd85_menu.count;++i) if (!strcmp(pmd85_menu.items[i].label,name)) return i;
    assert(!"PMD menu item missing"); return -1;
}

static void web_mapping_test(pmd85_variant_id_t id) {
    // Golden FNV-1a hashes from ../pmd85/src/memory.js + systempio.js.
    // Each state reads all 65536 addresses after 64 deterministic writes.
    static const uint32_t expected[4][12] = {
        {0xdddc8ac5u,0xc9bfdcefu,0x18b75018u,0x27cf7cbeu,0x3b6a5f02u,0x516c75d6u,0x77448863u,0x322f0427u,0x1a2fb108u,0x5bca8ab6u,0xf4d1f245u,0x3b6f7022u},
        {0xdddc8ac5u,0xc9bfdcefu,0x18b75018u,0x27cf7cbeu,0x3b6a5f02u,0x516c75d6u,0x77448863u,0x322f0427u,0x1a2fb108u,0x5bca8ab6u,0xf4d1f245u,0x3b6f7022u},
        {0xa53b3fd6u,0x992ed708u,0x9d20fdcdu,0xe1c7ca36u,0x83894c1au,0x0f45bc31u,0xf815b873u,0x49e07e1cu,0x5b602d14u,0x2bf70740u,0x79830930u,0x99601574u},
        {0x7bff1dc5u,0x7bff1dc5u,0x7bff1dc5u,0xe1c7ca36u,0x08a71586u,0x7bff1dc5u,0x7bff1dc5u,0x49e07e1cu,0x7bff1dc5u,0x27459d5bu,0x7bff1dc5u,0x7bff1dc5u}
    };
    static const uint8_t regs[] = {0,3,2,3,3,3,3,3,2,2,3};
    static const uint8_t values[] = {0,0x8a,0,0x82,9,11,8,10,0x30,0x10,0x9b};
    const pmd85_variant_t *variant=pmd85_variant_get(id);
    uint8_t rom[PMD85_MONITOR_MAX_SIZE];
    for(unsigned i=0;i<sizeof rom;++i) rom[i]=(uint8_t)((i>>8)^0xa5);
    assert(pmd85_load_monitor(rom,variant->monitor_size));
    pmd85_bus_init(variant);
    memset(machine_ram,0x5a,PMD85_RAM_SIZE);
    uint32_t seed=0x12345678u;
    for(unsigned state=0;state<12;++state) {
        if(state==11) pmd85_bus_reset(0);
        else if(state) io_write((uint16_t)(0xf4+regs[state]),values[state]);
        for(unsigned n=0;n<64;++n) {
            seed=seed*1664525u+1013904223u;
            mem_write((uint16_t)seed,(uint8_t)(seed>>24));
        }
        uint32_t hash=2166136261u;
        for(unsigned addr=0;addr<0x10000;++addr)
            hash=(hash^mem_read((uint16_t)addr))*16777619u;
        assert(hash==expected[id][state]);
    }
}

// --- Mato ------------------------------------------------------------------
extern const machine_iface_t mato_machine;

static void mato_frames(int count) {
    while (count--) {
        mato_machine.read_input();
        mato_machine.run_frame();
        video_consume(framebuffer,320);
    }
}

static void mato_hold(uint8_t modifiers, uint8_t usage, int hold, int gap) {
    uint8_t keys[6] = {usage,0,0,0,0,0};
    usb_keyboard_input_set_report(modifiers,keys);
    mato_frames(hold);
    usb_keyboard_input_clear_report();
    mato_frames(gap);
}

static uint32_t mato_vram_hash(void) {
    uint32_t h = 0;
    for (unsigned y=0;y<256;++y)
        for (unsigned x=0;x<48;++x) h = h*31u + machine_ram[0xc000+y*64+x];
    return h;
}

// Runs the webulator (node mato_trace.mjs) and this core side by side, frame
// by frame: PC, total T-states (video brake included) and the screen.
static int mato_trace_compare(const char *webulator, const char *rom_path,
                              int count, int eol_from, int eol_to) {
    char command[1024];
    snprintf(command,sizeof command,"node mato_trace.mjs '%s' '%s' %d %d %d",
             webulator,rom_path,count,eol_from,eol_to);
    FILE *trace = popen(command,"r");
    if (!trace) return 0;
    int frame_no; unsigned pc; unsigned long long cycles; unsigned long hash;
    int checked = 0;
    for (int f=0;f<count;++f) {
        if (f==eol_from) { uint8_t keys[6]={0x28,0,0,0,0,0}; usb_keyboard_input_set_report(0,keys); }
        if (f==eol_to) usb_keyboard_input_clear_report();
        mato_frames(1);
        if (fscanf(trace,"%d %u %llu %lu",&frame_no,&pc,&cycles,&hash)!=4) break;
        i8080_state_t state;
        i8080_get_state(&state);
        if (frame_no!=f || pc!=state.pc || cycles!=state.cycles || hash!=mato_vram_hash()) {
            fprintf(stderr,"Mato trace differs at frame %d: web PC=%04x T=%llu hash=%08lx, "
                    "picoM8 PC=%04x T=%llu hash=%08x\n",f,pc,cycles,hash,state.pc,
                    (unsigned long long)state.cycles,mato_vram_hash());
            pclose(trace);
            return -1;
        }
        ++checked;
    }
    usb_keyboard_input_clear_report();
    pclose(trace);
    return checked;
}

static void mato_test(const char *pmd85_reference, const char *webulator) {
    pmd85_host_card(1);
    assert(mato_machine.prepare());             // no /mato/roms: built-in BASIC-G
    assert(!pmd85_storage_path(PMD85_MEDIA_MONITOR)[0]);
    assert(!strcmp(pmd85_storage_name(PMD85_MEDIA_MONITOR),"vestavěný BASIC-G"));
    mato_machine.boot();
    assert(pmd85_current_variant()->id==PMD85_VARIANT_MATO);
    assert(pmd85_video_mode_get()==PMD85_VIDEO_MATO_WHITE);

    // Memory map: ROM mirrored from 0000h until the CPU runs above 7FFFh.
    assert(pmd85_bus_rom_mirrored() && mem_read(0x0000)==0x31 && mem_read(0x4000)==0x31);
    mato_frames(1);
    assert(!pmd85_bus_rom_mirrored() && mem_read(0x8000)==0x31);
    machine_ram[0x0000]=0x5a; assert(mem_read(0x0000)==0x5a);
    mem_write(0x9000,0x12); assert(mem_read(0x9000)==pmd85_mato_rom[0x1000]);
    mem_write(0xc000,0x34); assert(machine_ram[0xc000]==0x34);
    assert(io_read(0x1f)==0xff);                // no 8251 on Mato
    mato_machine.reset(1);

    // Keyboard: the ROM's decoding table places the PC keys.
    uint8_t keys[6]={0x04,0,0,0,0,0};          // A: row 01h, column 2
    usb_keyboard_input_set_report(0,keys); mato_keyboard_update();
    assert(mato_keyboard_read_b(0xfb)==0xfe && mato_keyboard_read_b(0xfd)==0xff);
    assert(mato_keyboard_read_c()==0x70);
    usb_keyboard_input_set_report(0x02,keys); mato_keyboard_update();
    assert(mato_keyboard_read_c()==0x50);       // Shift: PC5 low
    keys[0]=0x1c;                               // US Y position = Mato Z (row 20h, col 1)
    usb_keyboard_input_set_report(0,keys); mato_keyboard_update();
    assert(mato_keyboard_read_b(0xfd)==0xdf);
    keys[0]=0x3a;                               // F1 = CNT+1 (row 01h, col 0)
    usb_keyboard_input_set_report(0,keys); mato_keyboard_update();
    assert(mato_keyboard_read_b(0xfe)==0xfe && mato_keyboard_read_c()==0x30);
    keys[0]=0x28;                               // Enter = EOL on PB7 for any column
    usb_keyboard_input_set_report(0,keys); mato_keyboard_update();
    assert(mato_keyboard_read_b(0xff)==0x7f);
    keys[0]=0x29;                               // Esc = STOP (PC4)
    usb_keyboard_input_set_report(0,keys); mato_keyboard_update();
    assert(mato_keyboard_read_c()==0x60);
    usb_keyboard_input_clear_report(); mato_keyboard_update();
    puts("PASS: Mato memory map, ROM mirror after reset and keyboard matrix from the ROM table");
    assert(pmd85_video_mode_next(PMD85_VIDEO_GREY)==PMD85_VIDEO_COLOR);

    // Both ROMs against the webulator, frame by frame.
    if (webulator && webulator[0] && system("node --version >/dev/null 2>&1")==0) {
        char rom_path[512];
        snprintf(rom_path,sizeof rom_path,"%s/roms/Mato-BASIC-G.rom",webulator);
        mato_machine.reset(1);
        int checked = mato_trace_compare(webulator,rom_path,200,100,105);
        assert(checked==200);
        snprintf(rom_path,sizeof rom_path,"%s/roms/Mato-hry.rom",webulator);
        FILE *file=fopen(rom_path,"rb");
        assert(file);
        static uint8_t games[PMD85_MATO_ROM_SIZE];
        assert(fread(games,1,sizeof games,file)==sizeof games);
        fclose(file);
        assert(pmd85_load_monitor(games,sizeof games));
        mato_machine.reset(1);
        checked = mato_trace_compare(webulator,rom_path,500,-1,-1);
        assert(checked==500);
        puts("PASS: Mato BASIC-G (with EOL) and games ROM match the webulator for 700 frames: PC, T-states incl. video brake, screen");
        assert(pmd85_load_builtin_monitor(PMD85_VARIANT_MATO));
    } else {
        puts("SKIP: Mato webulator trace (no webulator or node)");
    }

    // Monitor, LEDs, buzzer and the PMD 85 tape through PC7.
    mato_machine.reset(1);
    mato_frames(100);
    assert(mato_machine.led_count==2 && mato_machine.led_state()==0);
    unsigned changes = sound_changes;
    mato_hold(0,0x28,3,30);                     // EOL: the monitor clicks PC1
    assert(sound_changes-changes>4 && sound_bits==0);

    // Menu: no model choice; the screen colours stay Mato's own.
    mato_menu.open();
    assert(mato_menu.count==5 && !strcmp(mato_menu.items[0].label,"ROM"));
    assert(!strcmp(mato_menu.items[0].detail(),"vestavěný BASIC-G"));
    assert(mato_menu.select(4)==MACHINE_MENU_STAY && pmd85_video_mode_get()==PMD85_VIDEO_MATO_GREEN);
    assert(mato_menu.select(4)==MACHINE_MENU_STAY && pmd85_video_mode_get()==PMD85_VIDEO_MATO_AMBER);
    assert(mato_menu.select(4)==MACHINE_MENU_STAY && pmd85_video_mode_get()==PMD85_VIDEO_MATO_WHITE);
    assert(mato_menu.select(2)==MACHINE_MENU_RESUME);   // nothing to apply
    char tape_path[512];
    snprintf(tape_path,sizeof tape_path,"%s/tapes/demo.pmd",pmd85_reference);
    assert(!pmd85_tape_insert(tape_path));
    mato_frames(100);
    assert(pmd85_tape_progress_percent()==0);   // keyboard polling must not start it
    for (const char *t="MGLD 00"; *t; ++t) {
        uint8_t usage = *t==' ' ? 0x2c : *t>='0'&&*t<='9' ? (*t=='0'?0x27:(uint8_t)(*t-'1'+0x1e))
                      : (uint8_t)(*t-'A'+4);
        mato_hold(0,usage,3,3);
    }
    mato_hold(0,0x28,3,3);
    mato_frames(400);
    FILE *tape=fopen(tape_path,"rb");
    assert(tape);
    uint8_t demo[128];
    size_t demo_size=fread(demo,1,sizeof demo,tape);
    fclose(tape);
    assert(demo_size==79);
    assert(!memcmp(machine_ram+0x3000,demo+63,15));
    assert(pmd85_tape_progress_percent()==100);

    // The same file as a PTP container (header block with the PMD leader,
    // data block, zero-length end).
    char ptp_path[]="/tmp/picom8-mato-XXXXXX";
    int descriptor=mkstemp(ptp_path);
    assert(descriptor>=0);
    FILE *ptp=fdopen(descriptor,"wb");
    assert(ptp);
    const uint8_t header_length[2]={63,0}, data_length[2]={16,0}, end[2]={0,0};
    assert(fwrite(header_length,1,2,ptp)==2 && fwrite(demo,1,63,ptp)==63);
    assert(fwrite(data_length,1,2,ptp)==2 && fwrite(demo+63,1,16,ptp)==16);
    assert(fwrite(end,1,2,ptp)==2);
    fclose(ptp);
    mato_machine.reset(1);
    mato_frames(100);
    assert(!pmd85_tape_insert(ptp_path));
    for (const char *t="MGLD 00"; *t; ++t) {
        uint8_t usage = *t==' ' ? 0x2c : *t>='0'&&*t<='9' ? (*t=='0'?0x27:(uint8_t)(*t-'1'+0x1e))
                      : (uint8_t)(*t-'A'+4);
        mato_hold(0,usage,3,3);
    }
    mato_hold(0,0x28,3,3);
    mato_frames(400);
    assert(!memcmp(machine_ram+0x3000,demo+63,15));
    pmd85_tape_eject();
    assert(unlink(ptp_path)==0);
    puts("PASS: Mato monitor MGLD loads PMD 85 tapes (.pmd and .ptp) through PC7 in Mato's pulse code");
}

int main(int argc, char **argv) {
    assert(argc>=2);
    pmd85_host_root(argv[1]);
    usb_keyboard_input_init();
    assert(video_init(&pmd85_video_source));
    assert(!pmd85_variant_get((pmd85_variant_id_t)-1));
    assert(!pmd85_select_variant(PMD85_VARIANT_COUNT));
    for (int id=0;id<PMD85_MODEL_COUNT;++id) {
        mapping_test((pmd85_variant_id_t)id);
        web_mapping_test((pmd85_variant_id_t)id);
    }
    puts("PASS: all four memory maps, ROM-under-RAM writes, paging/input pull-ups, PIO aliases and reset");
    puts("PASS: 48 complete address-space snapshots match the web emulator's memory/8255 decoder");

    for (int id=0;id<PMD85_MODEL_COUNT;++id) {
        const pmd85_variant_t *variant = pmd85_variant_get((pmd85_variant_id_t)id);
        assert(pmd85_storage_load_model(variant->id));
        assert(!pmd85_storage_last_error()[0]);
        assert(!strcmp(sd_base_name(pmd85_storage_path(PMD85_MEDIA_MONITOR)),variant->monitor_file));
        assert(!strcmp(sd_base_name(pmd85_storage_path(PMD85_MEDIA_MODULE)),variant->module_file));
        pmd85_machine.boot();
        pmd85_keyboard_update();
        for (unsigned n=0;n<2000000;++n) pmd85_bus_advance((uint32_t)i8080_step());
        video_publish();
        video_consume(framebuffer,320);
        if (id==PMD85_VARIANT_1) type_text("BASIC G\n");
        unsigned pixels=0;
        for (unsigned i=0;i<sizeof framebuffer;++i) pixels += framebuffer[i]!=0;
        assert(pixels>100);
        i8080_state_t state;
        i8080_get_state(&state);
        printf("BOOT: %s monitor=%u bytes, PC=%04x, visible pixels=%u, BASIC RAM=%02x%02x%02x%02x\n",
               variant->name,variant->monitor_size,state.pc,pixels,
               machine_ram[0],machine_ram[1],machine_ram[2],machine_ram[3]);
        machine_ram[20000] = 0;
        type_text("POKE 20000,42\n");
        if (machine_ram[20000]!=42) {
            i8080_get_state(&state);
            fprintf(stderr,"BASIC failure: model=%d PC=%04x last-key=%02x value=%u\n",id,state.pc,machine_ram[0xc134],machine_ram[20000]);
            FILE *dump=fopen("/tmp/picom8-pmd-failed.ram","wb");
            if(dump) {fwrite(machine_ram,1,PMD85_RAM_SIZE,dump);fclose(dump);}
        }
        assert(machine_ram[20000]==42); // The real BASIC interpreter ran the command.
        type_text("PRINT 12345\n");
        frames(5);
        printf("PASS: %s BASIC command executed through the HID keyboard and ROM\n",variant->name);
        // Boot the monitor without a module, then load the real reference tape
        // through the monitor's own USART routine (including TxEMPTY polling).
        assert(pmd85_storage_load(PMD85_MEDIA_MODULE,""));
        pmd85_bus_reset(1);
        frames(100);
        // Keyboard LEDs: dark after boot; Shift+End (monitor 2/2A/3) toggles PC2.
        assert(pmd85_machine.led_count==2 && pmd85_machine.led_state()==0);
        if (id!=PMD85_VARIANT_1) {
            frames(300);                    // monitor 3 ignores keys until it settles
            press_key(0x02,0x4d); assert(pmd85_machine.led_state()==1);
            press_key(0x02,0x4d); assert(pmd85_machine.led_state()==0);
        }
        assert(!pmd85_tape_insert("/pmd85/tapes/demo.pmd"));
        machine_tape_status_t tape_status;
        assert(pmd85_machine.tape_status(&tape_status));
        assert(!strcmp(tape_status.name,"demo.pmd") && tape_status.percent==0);
        frames(200); // Insertion alone must not feed serial input or start DSR playback.
        assert(pmd85_tape_progress_percent()==0 && io_read(0x1f)==0x05);
        type_text("MGLD 00\n");
        frames(350); // Later ROMs decode the 1200-baud DSR waveform in software.
        char tape_path[512];
        snprintf(tape_path,sizeof tape_path,"%s/tapes/demo.pmd",argv[1]);
        FILE *tape=fopen(tape_path,"rb");
        assert(tape);
        uint8_t demo[128];
        size_t demo_size=fread(demo,1,sizeof demo,tape);
        fclose(tape);
        assert(demo_size==79);
        if(memcmp(machine_ram+0x3000,demo+63,15)) {
            i8080_get_state(&state);
            fprintf(stderr,"Tape failure: model=%d PC=%04x progress=%d status=%02x\n",id,state.pc,pmd85_tape_progress_percent(),io_read(0x1f));
        }
        assert(!memcmp(machine_ram+0x3000,demo+63,15));
        assert(pmd85_tape_progress_percent()==100);
        assert(pmd85_machine.tape_status(&tape_status) && tape_status.percent==100);
        assert(io_read(0x1f)==0x05);
        pmd85_bus_reset(0);
        assert(pmd85_tape_progress_percent()==0 && io_read(0x1f)==0x05);
        assert(pmd85_machine.tape_status(&tape_status) && tape_status.percent==0);
        io_write(0x1f,0xed);
        io_write(0x1f,0x25);
        assert(io_read(0x1f)==0x07);
        pmd85_tape_eject();
        printf("PASS: %s monitor boot without BASIC, keyboard LEDs and MGLD tape load/EOF/rewind\n",variant->name);
        // Exercise the same ROM loader with PTP header/data blocks and a
        // zero-length terminator, rather than only the raw byte stream.
        char ptp_path[]="/tmp/picom8-pmd85-XXXXXX";
        int descriptor=mkstemp(ptp_path);
        assert(descriptor>=0);
        FILE *ptp=fdopen(descriptor,"wb");
        assert(ptp);
        const uint8_t header_length[2]={63,0}, data_length[2]={16,0}, end[2]={0,0};
        assert(fwrite(header_length,1,2,ptp)==2 && fwrite(demo,1,63,ptp)==63);
        assert(fwrite(data_length,1,2,ptp)==2 && fwrite(demo+63,1,16,ptp)==16);
        assert(fwrite(end,1,2,ptp)==2);
        fclose(ptp);
        pmd85_bus_reset(1);
        frames(100);
        assert(!pmd85_tape_insert(ptp_path));
        frames(200); // Allow the 85-3 cold-start checks to reach the prompt.
        assert(pmd85_tape_progress_percent()==0 && io_read(0x1f)==0x05);
        type_text("MGLD 00\n");
        frames(350);
        if(memcmp(machine_ram+0x3000,demo+63,15)) {
            i8080_get_state(&state);
            fprintf(stderr,"PTP failure: model=%d PC=%04x progress=%d status=%02x target=%02x%02x%02x\n",id,state.pc,pmd85_tape_progress_percent(),io_read(0x1f),machine_ram[0x3000],machine_ram[0x3001],machine_ram[0x3002]);
            FILE *dump=fopen("/tmp/picom8-pmd-ptp-failed.ram","wb");
            if(dump) {fwrite(machine_ram,1,PMD85_RAM_SIZE,dump);fclose(dump);}
        }
        assert(!memcmp(machine_ram+0x3000,demo+63,15));
        // The status read consumes a PTP terminator lazily on the byte path.
        assert(io_read(0x1d)==0x05 && pmd85_tape_progress_percent()==100);
        pmd85_tape_eject();
        assert(unlink(ptp_path)==0);
        printf("PASS: %s PTP block loading and 8251 status alias\n",variant->name);
    }
    // A bad replacement must not damage the monitor/model already running.
    uint8_t saved_rom[PMD85_MONITOR_MAX_SIZE];
    memcpy(saved_rom,monitor_rom,sizeof saved_rom);
    assert(!pmd85_storage_load(PMD85_MEDIA_MONITOR,"/pmd85/roms/monit1.rom"));
    assert(!memcmp(saved_rom,monitor_rom,sizeof saved_rom));
    pmd85_host_hide("monit2A.rom");
    assert(!pmd85_storage_load_model(PMD85_VARIANT_2A));
    assert(pmd85_current_variant()->id==PMD85_VARIANT_3);
    assert(!memcmp(saved_rom,monitor_rom,sizeof saved_rom));
    pmd85_host_hide("");
    pmd85_host_read_budget(32);
    assert(!pmd85_storage_load_model(PMD85_VARIANT_2));
    assert(!memcmp(saved_rom,monitor_rom,sizeof saved_rom));
    pmd85_host_read_budget(-1);
    pmd85_host_card(0);
    assert(!pmd85_storage_load_model(PMD85_VARIANT_3));
    assert(pmd85_storage_load_model(PMD85_VARIANT_1));
    pmd85_host_card(1);
    next_model=PMD85_VARIANT_2A;
    assert(pmd85_menu_prepare());
    pmd85_machine.boot();
    pmd85_menu.open();
    next_model=PMD85_VARIANT_3;
    assert(pmd85_menu.select(item_named("Model"))==MACHINE_MENU_STAY);
    assert(pmd85_current_variant()->id==PMD85_VARIANT_2A);
    assert(pmd85_menu.select(item_named("Použít změny"))==MACHINE_MENU_RESET);
    pmd85_machine.reset(0);
    assert(active_variant->id==PMD85_VARIANT_3);
    assert(pmd85_video_mode_get()==PMD85_VIDEO_COLOR3);
    puts("PASS: model-specific SD defaults/sizes, failed-load preservation, built-in fallback and menu reset handoff");
    mato_test(argv[1],argc>=3 ? argv[2] : NULL);
    return 0;
}

#else
// Hostitelský běh picoM8: strojová vrstva bez Pica, VGA a USB.
//
// Kromě ladění slouží jako důkaz, že architektura drží pohromadě —
// prochází celou cestou stroj -> cpu.h -> video snapshot -> framebuffer.
// Hostitel nemá SD ani menu, proto jede přímo tabulka ondra_machine
// s vestavěnou EPROM (PICOM8_HOST_BUILD).
//
//   ./picoM8host [prikaz ...]              vestavena EPROM jako ve firmware
//   ./picoM8host <rom_a> <rom_b> [prikaz ...]   vlastni dvojice EPROM
//     wait:<n>          odsimuluje n snímků
//     shot:<soubor.pgm> uloží framebuffer
//     hid:<usage>[,<mods>],<n>  podrží HID klávesu n snímků a pak ji pustí
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/machine.h"
#include "../../src/core/video.h"
#include "../../src/cpu/z80/z80_adapter.h"
#include "../../src/machines/ondra/ondra.h"
#include "../../src/platform/usb_keyboard_input.h"

#define FB_W 320
#define FB_H 256

extern const machine_iface_t ondra_machine;

static uint8_t fb[FB_H][FB_W];
static const machine_iface_t *M;

// Core 1 v malém: po každém snímku si vyzvedne snapshot a vykreslí ho.
static void pump_video(void) { video_consume(&fb[0][0], FB_W); }

// Stejné pořadí jako loop() ve firmware: vstup, snímek, obraz.
static void run_frames(int n) {
    for (int i = 0; i < n; ++i) {
        if (M->read_input) M->read_input();
        M->run_frame();
        pump_video();
    }
}

// Pošle HID report toutéž cestou jako USB host na Core 1, takže se
// otestuje i překlad do matice v machines/ondra/ondra_keyboard.c.
static void hid_hold(uint8_t usage, uint8_t mods, int frames) {
    uint8_t keys[6] = { usage, 0, 0, 0, 0, 0 };

    // Skutečná klávesnice pošle přeřazovač dřív než znak a ROM matici
    // čte po řádcích; kdyby oboje přišlo naráz, u některých řádků by se
    // SHIFT minul a psalo by se malými písmeny.
    if (mods) {
        usb_keyboard_input_set_report(mods, NULL);
        run_frames(6);
    }
    usb_keyboard_input_set_report(mods, keys);
    run_frames(frames);
    usb_keyboard_input_clear_report();
    run_frames(frames);
}

static void dump_pgm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    fprintf(f, "P5\n%d %d\n255\n", FB_W, FB_H);
    for (int y = 0; y < FB_H; ++y)
        for (int x = 0; x < FB_W; ++x) {
            uint8_t v = fb[y][x] ? 255 : 0;
            fwrite(&v, 1, 1, f);
        }
    fclose(f);
}

static long load_file(const char *path, uint8_t *dst, long max) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    long n = (long)fread(dst, 1, (size_t)max, f);
    fclose(f);
    return n;
}

static uint8_t rom_a[0x2000], rom_b[0x2000];

int main(int argc, char **argv) {
    M = &ondra_machine;

    // Dvojice EPROM na začátku je volitelná. Bez ní se jede přes M->boot(),
    // tedy přesně tou cestou, kterou pouziva firmware.
    int first_cmd = 1;
    int use_files = argc >= 3 && argv[1][0] != '\0' &&
                    strchr(argv[1], ':') == NULL;
    if (use_files) first_cmd = 3;
    printf("machine: %s | cpu: %s | %d fps | %u Hz\n",
           M->name, M->cpu_name, M->fps, (unsigned)M->cpu_hz);
    printf("video:   %s | %ux%u | snapshot %zu B (x2 = %zu B RAM)\n",
           M->video->name, M->video->width, M->video->height,
           M->video->snapshot_size, 2 * M->video->snapshot_size);

    if (!video_init(M->video)) { fprintf(stderr, "video_init failed\n"); return 1; }

    if (use_files) {
        long la = load_file(argv[1], rom_a, sizeof rom_a);
        long lb = load_file(argv[2], rom_b, sizeof rom_b);
        ondra_bus_init(rom_a, (int)la, rom_b, (int)lb);
        printf("rom:     %s + %s\n", argv[1], argv[2]);
    } else {
        M->boot();
        printf("rom:     vestavena (M->boot)\n");
    }

    usb_keyboard_input_init();
    run_frames(60);

    for (int i = first_cmd; i < argc; ++i) {
        const char *cmd = argv[i];
        if (strncmp(cmd, "wait:", 5) == 0) run_frames(atoi(cmd + 5));
        else if (strncmp(cmd, "shot:", 5) == 0) dump_pgm(cmd + 5);
        else if (strncmp(cmd, "hid:", 4) == 0) {
            unsigned usage, mods = 0; int n = 8;
            if (sscanf(cmd + 4, "%x,%x,%d", &usage, &mods, &n) == 3 ||
                sscanf(cmd + 4, "%x,%d", &usage, &n) == 2)
                hid_hold((uint8_t)usage, (uint8_t)mods, n);
            else fprintf(stderr, "bad hid: %s\n", cmd);
        } else fprintf(stderr, "unknown command %s\n", cmd);
    }

    cpu_common_state_t s;
    cpu_get_common_state(&s);
    printf("final pc=%04X sp=%04X | rows=%u ven=%d | dropped frames=%u\n",
           s.pc, s.sp, ondra_video_rows(), ondra_video_enabled(),
           (unsigned)video_dropped_frames());
    return 0;
}
#endif
