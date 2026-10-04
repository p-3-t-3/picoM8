// SPI.h for Circle: see Arduino.h.
#ifndef RASPIM8_COMPAT_SPI_H
#define RASPIM8_COMPAT_SPI_H

#define SPI_HALF_SPEED 0

class SPIClassStub {
public:
    void setRX(int) {}
    void setTX(int) {}
    void setSCK(int) {}
    void setCS(int) {}
};

extern SPIClassStub SPI1;

#endif
