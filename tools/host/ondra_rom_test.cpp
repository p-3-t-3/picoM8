// Run the real Ondra scanner/loader, shared SD helpers and Circle ROM cache.
// Only SD handles, the allocator budget, USB service and video are simulated.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "SD.h"
#include "SPI.h"
#include "machines/ondra/builtin_roms.h"
#include "cart_flash.h"

struct TestFile { std::string name; std::vector<uint8_t> data; };
static std::vector<TestFile> files;
static size_t list_budget = 4096, largest_request;
static bool directory_present = true, full_names, fail_read;
static unsigned suspended, serviced;

extern "C" void *ondra_test_calloc(size_t n, size_t size) {
    largest_request = std::max(largest_request, n * size);
    return n * size <= list_budget ? calloc(n, size) : NULL;
}
extern "C" void *ondra_test_realloc(void *ptr, size_t size) {
    largest_request = std::max(largest_request, size);
    return size <= list_budget ? realloc(ptr, size) : NULL;
}
struct RaspiM8FileImpl {
    unsigned refs;
    bool open, directory;
    size_t index, position;
    std::string name;
};
File::File(const File &other) : impl_(other.impl_) { if (impl_) ++impl_->refs; }
File &File::operator=(const File &other) {
    if (this != &other) {
        if (other.impl_) ++other.impl_->refs;
        release(); impl_ = other.impl_;
    }
    return *this;
}
File::~File() { release(); }
void File::release() { if (impl_ && --impl_->refs == 0) delete impl_; impl_ = NULL; }
File::operator bool() const { return impl_ && impl_->open; }
void File::close() { if (impl_) impl_->open = false; }
bool File::isDirectory() { return *this && impl_->directory; }
uint32_t File::size() { return isDirectory() ? 0 : (uint32_t)files[impl_->index].data.size(); }
const char *File::name() { return impl_->name.c_str(); }
int File::read(void *dst, size_t len) {
    if (!*this || impl_->directory || fail_read) return -1;
    const auto &data = files[impl_->index].data;
    len = std::min(len, data.size() - impl_->position);
    len = std::min(len, (size_t)37); // Exercise short SD reads and socket boundaries.
    memcpy(dst, data.data() + impl_->position, len);
    impl_->position += len;
    return (int)len;
}
void File::rewindDirectory() { impl_->position = 0; }
File File::openNextFile(int) {
    if (!isDirectory() || impl_->position >= files.size()) return File();
    size_t i = impl_->position++;
    std::string name = (full_names ? "/ondra/roms/" : "") + files[i].name;
    return File(new RaspiM8FileImpl{1, true, false, i, 0, name});
}
SDClass SD;
SPIClassStub SPI1;
bool SDClass::begin(int, int, SPIClassStub &) { return true; }
void SDClass::end(bool) {}
File SDClass::open(const char *path, int) {
    if (!strcmp(path, "/ondra/roms")) {
        if (!directory_present) return File();
        return File(new RaspiM8FileImpl{1, true, true, 0, 0, path});
    }
    for (size_t i = 0; i < files.size(); ++i)
        if ("/ondra/roms/" + files[i].name == path)
            return File(new RaspiM8FileImpl{1, true, false, i, 0, path});
    return File();
}
extern "C" void usb_keyboard_host_task(void) { ++serviced; }
extern "C" void vga_suspend(void) { assert(!suspended); ++suspended; }
extern "C" void vga_resume(void) { assert(suspended); --suspended; }

static void add_file(const std::string &name, size_t size, uint8_t byte) {
    files.push_back({name, std::vector<uint8_t>(size, byte)});
}
static void verify_socket(const uint8_t *data, int size, const char *name) {
    for (const auto &file : files) if (file.name == name) {
        assert(size == (int)file.data.size());
        assert(!memcmp(data, file.data.data(), file.data.size()));
        return;
    }
    assert(false);
}

int main(int argc, char **argv) {
    add_file("Demo_A.ROM", 2048, 0x12);
    add_file("Demo_b.rom", 8192, 0x34);
    add_file("Solo.bin", 4096, 0x56);
    add_file(".hidden_a.rom", 2048, 0);
    add_file("invalid_a.rom", 123, 0);
    ondra_rom_profiles_init();
    assert(ondra_rom_profile_count() == 2);
    assert(largest_request < list_budget); // The old fixed table fails here.
    assert(ondra_rom_profile_prepare(0));
    const auto *profile = ondra_rom_profile_get(0);
    assert(profile->from_sd && !strcmp(profile->name, "Demo"));
    verify_socket(profile->socket_a, profile->socket_a_len, "Demo_A.ROM");
    verify_socket(profile->socket_b, profile->socket_b_len, "Demo_b.rom");
    assert(ondra_rom_profile_prepare(0)); // Cache hit.
    assert(ondra_rom_profile_prepare(1));
    verify_socket(ondra_rom_profile_get(1)->socket_a,
                  ondra_rom_profile_get(1)->socket_a_len, "Solo.bin");
    assert(ondra_rom_profile_get(1)->socket_b != NULL); // Built-in missing half.

    full_names = true;
    ondra_rom_profiles_init();
    assert(ondra_rom_profile_count() == 2 && ondra_rom_profile_prepare(0));
    fail_read = true;
    assert(!ondra_rom_profile_prepare(0));
    assert(strstr(ondra_rom_profile_last_error(), "EPROM A"));
    fail_read = false;

    files.clear();
    add_file("Only_b.bin", 2048, 0x78);
    ondra_rom_profiles_init();
    assert(ondra_rom_profile_prepare(0));
    profile = ondra_rom_profile_get(0);
    assert(profile->socket_a != NULL);
    verify_socket(profile->socket_b, profile->socket_b_len, "Only_b.bin");

    // Do not stop scanning when all profile slots have their A half: their
    // B halves may appear later in the directory, including after extra files.
    list_budget = 65536;
    files.clear();
    for (unsigned side = 0; side < 2; ++side)
        for (unsigned i = 0; i < 65; ++i) {
            char name[32]; snprintf(name, sizeof(name), "pair%02u_%c.rom", i, 'a' + side);
            add_file(name, 2048, (uint8_t)(i + 65 * side));
        }
    ondra_rom_profiles_init();
    assert(ondra_rom_profile_count() == 64);
    assert(ondra_rom_profile_prepare(63));
    profile = ondra_rom_profile_get(63);
    verify_socket(profile->socket_b, profile->socket_b_len, "pair63_b.rom");

    list_budget = 0;
    ondra_rom_profiles_init();
    assert(!ondra_rom_profile_get(0)->from_sd);
    assert(strstr(ondra_rom_profile_last_error(), "RAM"));
    directory_present = false;
    ondra_rom_profiles_init();
    assert(!ondra_rom_profile_get(0)->from_sd && ondra_rom_profile_prepare(0));
    directory_present = true;

    // The web emulator's actual ROM pairs can be supplied as a reference.
    if (argc > 1) {
        files.clear(); list_budget = 4096;
        const char *names[] = {"Ondra_TESLA_V5", "Ondra_PLUS", "Ondra_ViLi_v25",
                               "Ondra_ViLi_v27", "Ondra_BASICEXP_V5"};
        for (const char *name : names) for (char side : {'a', 'b'}) {
            std::string base = std::string(name) + "_" + side + ".rom";
            std::ifstream input(std::string(argv[1]) + "/" + base, std::ios::binary);
            assert(input.good());
            files.push_back({base, std::vector<uint8_t>(std::istreambuf_iterator<char>(input), {})});
        }
        ondra_rom_profiles_init();
        assert(ondra_rom_profile_count() == 5);
        for (int i = 0; i < 5; ++i) {
            assert(ondra_rom_profile_prepare(i));
            profile = ondra_rom_profile_get(i);
            verify_socket(profile->socket_a, profile->socket_a_len,
                          (std::string(profile->name) + "_a.rom").c_str());
            verify_socket(profile->socket_b, profile->socket_b_len,
                          (std::string(profile->name) + "_b.rom").c_str());
        }
        puts("PASS: all five web-emulator Ondra ROM pairs discovered and loaded with a 4 KB list budget");
    }
    assert(!suspended && serviced > 0);
    puts("PASS: Ondra SD discovery, mixed sizes/case, short reads, cache, pairing limit, fallback and low memory");
}
