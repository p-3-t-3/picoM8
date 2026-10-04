// SD.h for Circle — the slice of the Arduino SD API that picoM8 uses,
// on top of FatFs (circle/addon/fatfs) and the Pi's own SD slot.
//
// Paths stay Arduino-style ("/ondra/roms/x.bin"); the "SD:" volume prefix
// is added here. File is a shared handle like in Arduino: copies refer to
// the same open file and close() closes it for all of them.
//
// Only reading is implemented, because picoM8 only reads from the card.
#ifndef RASPIM8_COMPAT_SD_H
#define RASPIM8_COMPAT_SD_H

#include <stddef.h>
#include <stdint.h>

#define FILE_READ 0

struct RaspiM8FileImpl;

class File {
public:
    File() : impl_(nullptr) {}
    File(const File &other);
    File &operator=(const File &other);
    ~File();

    explicit operator bool() const;

    int read();                             // -1 at end of file
    int read(void *buf, size_t len);        // bytes read, -1 on error
    int available();
    int peek();
    bool seek(uint32_t pos);
    uint32_t position();
    uint32_t size();
    const char *name();                     // base name, as in Arduino
    bool isDirectory();
    File openNextFile(int mode = FILE_READ);
    void rewindDirectory();
    void close();

private:
    friend class SDClass;
    explicit File(RaspiM8FileImpl *impl) : impl_(impl) {}
    void release();

    RaspiM8FileImpl *impl_;
};

class SPIClassStub;

class SDClass {
public:
    bool begin(int cs_pin = 0, int speed = 0);
    bool begin(int cs_pin, int speed, SPIClassStub &spi);
    void end(bool end_spi = true);
    File open(const char *path, int mode = FILE_READ);
    bool exists(const char *path);
};

extern SDClass SD;

#endif
