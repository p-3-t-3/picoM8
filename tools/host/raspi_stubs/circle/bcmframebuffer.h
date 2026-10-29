// Host-only replacement for Circle's display driver. The production scaler
// is compiled unchanged against this in-memory, padded-pitch framebuffer.
#ifndef PICOM8_TEST_BCMFRAMEBUFFER_H
#define PICOM8_TEST_BCMFRAMEBUFFER_H

#include <array>
#include <cstdint>

using u8 = uint8_t;
using u32 = uint32_t;

class CBcmFrameBuffer {
public:
    static constexpr unsigned width = 1024, height = 768;
    static constexpr unsigned pitch = width + 16;
    alignas(16) std::array<uint8_t, pitch * height * 2> pixels;
    std::array<uint32_t, 256> palette{};
    unsigned offset_y = 0;
    void (*on_vsync)(CBcmFrameBuffer *) = nullptr;

    CBcmFrameBuffer() { pixels.fill(0xA5); }
    void SetPalette32(u8 index, u32 rgba) { palette[index] = rgba; }
    bool Initialize() { return true; }
    bool UpdatePalette() { return true; }
    unsigned GetWidth() const { return width; }
    unsigned GetHeight() const { return height; }
    unsigned GetVirtHeight() const { return height * 2; }
    unsigned GetDepth() const { return 8; }
    unsigned GetPitch() const { return pitch; }
    uintptr_t GetBuffer() { return reinterpret_cast<uintptr_t>(pixels.data()); }
    void SetVirtualOffset(unsigned x, unsigned y) { (void)x; offset_y = y; }
    void WaitForVerticalSync() { if (on_vsync) on_vsync(this); }
};

#endif
