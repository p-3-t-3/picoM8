// Arduino SD API (compat/SD.h) over FatFs on the Pi's SD slot.
//
// The EMMC device itself is brought up by CKernel; SD.begin() only mounts
// the volume. The boot card is the data card, so /ondra, /pmd85, /sordm5
// and /msx1 sit next to kernel8-32.img.
#include "compat/SD.h"
#include "compat/SPI.h"

#include <fatfs/ff.h>
#include <string.h>

#define SD_VOLUME "SD:"
#define SD_PATH_MAX 160

SDClass SD;
SPIClassStub SPI1;

static FATFS sd_fs;
static bool sd_mounted;

struct RaspiM8FileImpl {
    int refs;
    bool is_dir;
    bool open;
    FIL fil;
    DIR dir;
    char path[SD_PATH_MAX];                 // with volume prefix
};

static void volume_path(char *dst, size_t len, const char *path) {
    if (!path) path = "/";
    if (*path != '/') {
        // Relative names don't occur in picoM8; treat them as rooted.
        strncpy(dst, SD_VOLUME "/", len);
        strncat(dst, path, len - strlen(dst) - 1);
    } else {
        strncpy(dst, SD_VOLUME, len);
        strncat(dst, path, len - strlen(dst) - 1);
    }
    dst[len - 1] = '\0';

    // FatFs refuses a trailing slash on directories except the root.
    size_t n = strlen(dst);
    if (n > sizeof SD_VOLUME && dst[n - 1] == '/') dst[n - 1] = '\0';
}

static RaspiM8FileImpl *open_impl(const char *full_path, bool writable = false) {
    FILINFO info;
    bool is_dir;

    // The root has no directory entry, f_stat() fails on it.
    if (strcmp(full_path, SD_VOLUME "/") == 0 || strcmp(full_path, SD_VOLUME) == 0) {
        is_dir = true;
    } else {
        FRESULT stat = f_stat(full_path, &info);
        if (stat != FR_OK && !(writable && stat == FR_NO_FILE)) return nullptr;
        is_dir = stat == FR_OK && (info.fattrib & AM_DIR) != 0;
    }

    RaspiM8FileImpl *impl = new RaspiM8FileImpl;
    if (!impl) return nullptr;
    memset(impl, 0, sizeof *impl);
    impl->refs = 1;
    impl->is_dir = is_dir;
    strncpy(impl->path, full_path, sizeof impl->path - 1);

    FRESULT res = is_dir ? f_opendir(&impl->dir, full_path)
                         : f_open(&impl->fil, full_path,
                                  writable ? FA_READ | FA_WRITE | FA_CREATE_ALWAYS : FA_READ);
    if (res != FR_OK) {
        delete impl;
        return nullptr;
    }
    impl->open = true;
    return impl;
}

static void close_impl(RaspiM8FileImpl *impl) {
    if (!impl->open) return;
    if (impl->is_dir) f_closedir(&impl->dir);
    else f_close(&impl->fil);
    impl->open = false;
}

// ---------------------------------------------------------------------
// File
// ---------------------------------------------------------------------
File::File(const File &other) : impl_(other.impl_) {
    if (impl_) ++impl_->refs;
}

File &File::operator=(const File &other) {
    if (this != &other) {
        if (other.impl_) ++other.impl_->refs;
        release();
        impl_ = other.impl_;
    }
    return *this;
}

File::~File() { release(); }

void File::release() {
    if (!impl_) return;
    if (--impl_->refs == 0) {
        close_impl(impl_);
        delete impl_;
    }
    impl_ = nullptr;
}

File::operator bool() const { return impl_ && impl_->open; }

int File::read() {
    uint8_t b;
    return read(&b, 1) == 1 ? b : -1;
}

int File::read(void *buf, size_t len) {
    if (!*this || impl_->is_dir) return -1;
    UINT got = 0;
    if (f_read(&impl_->fil, buf, (UINT)len, &got) != FR_OK) return -1;
    return (int)got;
}

int File::available() {
    if (!*this || impl_->is_dir) return 0;
    return (int)(f_size(&impl_->fil) - f_tell(&impl_->fil));
}

size_t File::write(const uint8_t *buf, size_t len) {
    if (!*this || impl_->is_dir) return 0;
    UINT done = 0;
    if (f_write(&impl_->fil, buf, (UINT)len, &done) != FR_OK) return 0;
    return done;
}

void File::flush() {
    if (*this && !impl_->is_dir) (void)f_sync(&impl_->fil);
}

int File::peek() {
    if (!*this || impl_->is_dir) return -1;
    FSIZE_t pos = f_tell(&impl_->fil);
    int b = read();
    f_lseek(&impl_->fil, pos);
    return b;
}

bool File::seek(uint32_t pos) {
    if (!*this || impl_->is_dir) return false;
    if (pos > f_size(&impl_->fil)) return false;
    return f_lseek(&impl_->fil, pos) == FR_OK;
}

uint32_t File::position() {
    if (!*this || impl_->is_dir) return 0;
    return (uint32_t)f_tell(&impl_->fil);
}

uint32_t File::size() {
    if (!*this || impl_->is_dir) return 0;
    return (uint32_t)f_size(&impl_->fil);
}

const char *File::name() {
    if (!impl_) return "";
    const char *slash = strrchr(impl_->path, '/');
    return slash ? slash + 1 : impl_->path;
}

bool File::isDirectory() { return impl_ && impl_->is_dir; }

File File::openNextFile(int mode) {
    (void)mode;
    if (!*this || !impl_->is_dir) return File();

    FILINFO info;
    for (;;) {
        if (f_readdir(&impl_->dir, &info) != FR_OK || info.fname[0] == '\0')
            return File();
        if (strcmp(info.fname, ".") && strcmp(info.fname, "..")) break;
    }

    char path[SD_PATH_MAX];
    strncpy(path, impl_->path, sizeof path - 1);
    path[sizeof path - 1] = '\0';
    size_t n = strlen(path);
    if (n && path[n - 1] != '/') strncat(path, "/", sizeof path - n - 1);
    strncat(path, info.fname, sizeof path - strlen(path) - 1);
    return File(open_impl(path));
}

void File::rewindDirectory() {
    if (*this && impl_->is_dir) f_readdir(&impl_->dir, nullptr);
}

void File::close() {
    if (impl_) close_impl(impl_);
    release();
}

// ---------------------------------------------------------------------
// SDClass
// ---------------------------------------------------------------------
bool SDClass::begin(int cs_pin, int speed) {
    (void)cs_pin;
    (void)speed;
    if (!sd_mounted) sd_mounted = f_mount(&sd_fs, SD_VOLUME, 1) == FR_OK;
    return sd_mounted;
}

bool SDClass::begin(int cs_pin, int speed, SPIClassStub &spi) {
    (void)spi;
    return begin(cs_pin, speed);
}

void SDClass::end(bool end_spi) {
    (void)end_spi;
    if (sd_mounted) f_mount(nullptr, SD_VOLUME, 0);
    sd_mounted = false;
}

File SDClass::open(const char *path, int mode) {
    if (!sd_mounted) return File();
    char full[SD_PATH_MAX];
    volume_path(full, sizeof full, path);
    return File(open_impl(full, mode == FILE_WRITE));
}

bool SDClass::exists(const char *path) {
    if (!sd_mounted) return false;
    char full[SD_PATH_MAX];
    volume_path(full, sizeof full, path);
    FILINFO info;
    return f_stat(full, &info) == FR_OK;
}

bool SDClass::mkdir(const char *path) {
    if (!sd_mounted) return false;
    char full[SD_PATH_MAX]; volume_path(full, sizeof full, path);
    return f_mkdir(full) == FR_OK;
}
bool SDClass::remove(const char *path) {
    if (!sd_mounted) return false;
    char full[SD_PATH_MAX]; volume_path(full, sizeof full, path);
    return f_unlink(full) == FR_OK;
}
bool SDClass::rename(const char *from, const char *to) {
    if (!sd_mounted) return false;
    char source[SD_PATH_MAX], target[SD_PATH_MAX];
    volume_path(source, sizeof source, from);
    volume_path(target, sizeof target, to);
    return f_rename(source, target) == FR_OK;
}
