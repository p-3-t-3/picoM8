#ifndef PICOM8_ONDRA_TEST_SUPPORT_H
#define PICOM8_ONDRA_TEST_SUPPORT_H
// Shared host SD/audio/video fixtures; each test executable includes this once.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "SD.h"
#include "SPI.h"
#include "pico/time.h"
#include <pico/critical_section.h>
#include "machines/ondra/ondra_snapshot.h"
#include "machines/ondra/tape_files.h"
#include "platform/vga.h"
extern "C" {
extern const machine_iface_t ondra_machine;
}
static std::string root = ".ondra-esnap-test";
static int read_budget = -1, write_budget = -1;
static unsigned stopped, suspended;
static ondra_tape_state_t tape_state = ONDRA_TAPE_STOPPED;
static uint8_t framebuffer[VGA_FB_H][VGA_FB_W];
static repeating_timer_t *audio_timer;
struct RaspiM8FileImpl { unsigned refs; FILE *file; DIR *dir; std::string path, name; };
File::File(const File &f) : impl_(f.impl_) { if (impl_) ++impl_->refs; }
File &File::operator=(const File &f) {
    if (this != &f) { if (f.impl_) ++f.impl_->refs; release(); impl_ = f.impl_; }
    return *this;
}
File::~File() { release(); }
void File::release() {
    if (impl_ && --impl_->refs == 0) {
        if (impl_->file) fclose(impl_->file);
        if (impl_->dir) closedir(impl_->dir);
        delete impl_;
    }
    impl_ = NULL;
}
File::operator bool() const { return impl_ && (impl_->file || impl_->dir); }
void File::close() {
    if (impl_ && impl_->file) { fclose(impl_->file); impl_->file = NULL; }
    if (impl_ && impl_->dir) { closedir(impl_->dir); impl_->dir = NULL; }
}
bool File::isDirectory() { return impl_ && impl_->dir; }
const char *File::name() { return impl_->name.c_str(); }
int File::read(void *data, size_t len) {
    if (!*this || !impl_->file || read_budget == 0) return -1;
    len = std::min(len, (size_t)37);
    if (read_budget > 0) len = std::min(len, (size_t)read_budget);
    int got = (int)fread(data, 1, len, impl_->file);
    if (read_budget > 0) read_budget -= got;
    return got;
}
size_t File::write(const uint8_t *data, size_t len) {
    if (!*this || !impl_->file || write_budget == 0) return 0;
    len = std::min(len, (size_t)29);
    if (write_budget > 0) len = std::min(len, (size_t)write_budget);
    size_t got = fwrite(data, 1, len, impl_->file);
    if (write_budget > 0) write_budget -= (int)got;
    return got;
}
void File::flush() { if (*this && impl_->file) fflush(impl_->file); }
bool File::seek(uint32_t p) { return *this && impl_->file && fseek(impl_->file, p, SEEK_SET) == 0; }
uint32_t File::size() {
    if (!*this || !impl_->file) return 0;
    long p = ftell(impl_->file); fseek(impl_->file,0,SEEK_END);
    long size = ftell(impl_->file); fseek(impl_->file,p,SEEK_SET); return (uint32_t)size;
}
uint32_t File::position() { return (uint32_t)ftell(impl_->file); }
File File::openNextFile(int mode) {
    if (!isDirectory()) return File();
    for (dirent *entry; (entry = readdir(impl_->dir)); ) {
        if (entry->d_name[0] == '.') continue;
        return SD.open((impl_->path + "/" + entry->d_name).c_str(), mode);
    }
    return File();
}
void File::rewindDirectory() { if (isDirectory()) rewinddir(impl_->dir); }
SDClass SD;
SPIClassStub SPI1;
bool SDClass::begin(int,int,SPIClassStub &) { return true; }
void SDClass::end(bool) {}
File SDClass::open(const char *path, int mode) {
    std::string full = root + path;
    struct stat st;
    DIR *dir = stat(full.c_str(),&st) == 0 && S_ISDIR(st.st_mode) ? opendir(full.c_str()) : NULL;
    FILE *file = dir ? NULL : fopen(full.c_str(), mode == FILE_WRITE ? "wb+" : "rb");
    if (!dir && !file) return File();
    const char *base = strrchr(path,'/');
    return File(new RaspiM8FileImpl{1,file,dir,path,base?base+1:path});
}
bool SDClass::exists(const char *p) { struct stat s; return stat((root+p).c_str(),&s)==0; }
bool SDClass::mkdir(const char *p) { return ::mkdir((root+p).c_str(),0700)==0; }
bool SDClass::remove(const char *p) { return ::remove((root+p).c_str())==0; }
bool SDClass::rename(const char *a,const char *b) { return ::rename((root+a).c_str(),(root+b).c_str())==0; }
extern "C" {
void critical_section_init(critical_section_t *s) { s->lock = NULL; }
void critical_section_enter_blocking(critical_section_t *) {}
void critical_section_exit(critical_section_t *) {}
void usb_keyboard_host_task(void) {}
void usb_keyboard_input_clear_report(void) {}
void usb_keyboard_input_get_machine_report(uint8_t *mod, uint8_t keys[6]) {
    *mod = 0; memset(keys, 0, 6);
}
void ondra_tape_file_stop(void) { ++stopped; tape_state = ONDRA_TAPE_STOPPED; }
ondra_tape_state_t ondra_tape_file_state(void) { return tape_state; }
void ondra_tape_motor_set(uint8_t) {}
void ondra_tape_advance(uint32_t) {}
void vga_suspend(void) { assert(!suspended); ++suspended; }
void vga_resume(void) { assert(suspended); --suspended; }
void vga_clear(uint8_t v) { memset(framebuffer,v,sizeof framebuffer); }
uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return framebuffer; }
uint64_t time_us_64(void) { return 0; }
void raspim8_audio_set_level(uint16_t) {}
bool add_repeating_timer_us(int64_t delay,repeating_timer_callback_t cb,void *ctx,repeating_timer_t *timer) {
    timer->delay_us=delay; timer->callback=cb; timer->user_data=ctx; audio_timer=timer; return true;
}
}
static std::vector<uint8_t> read_file(const std::string &path) {
    std::ifstream f(path,std::ios::binary); assert(f.good());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}
static void write_file(const std::string &path,const std::vector<uint8_t> &data) {
    std::ofstream f(path,std::ios::binary); f.write((const char*)data.data(),data.size()); assert(f.good());
}

#endif
