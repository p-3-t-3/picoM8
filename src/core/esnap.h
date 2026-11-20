#ifndef PICOM8_ESNAP_H
#define PICOM8_ESNAP_H

#include <stddef.h>
#include <stdint.h>

#define ESNAP_HEADER_SIZE 32u
#define ESNAP_CHUNK_HEADER_SIZE 24u
#define ESNAP_MAX_CHUNKS 1024u
#define ESNAP_REQUIRED 1u
#define ESNAP_MEDIA 2u
#define ESNAP_RAW 0u
#define ESNAP_JSON 1u

/* Explicit little-endian encoding: never serialize native C structs. */
static inline uint16_t esnap_u16(const uint8_t *p) {
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}
static inline uint32_t esnap_u32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline uint64_t esnap_u64(const uint8_t *p) {
    return esnap_u32(p) | (uint64_t)esnap_u32(p + 4) << 32;
}
static inline void esnap_put16(uint8_t *p, uint16_t n) {
    p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8);
}
static inline void esnap_put32(uint8_t *p, uint32_t n) {
    for (unsigned k = 0; k < 4; ++k) p[k] = (uint8_t)(n >> (k * 8));
}
static inline void esnap_put64(uint8_t *p, uint64_t n) {
    esnap_put32(p, (uint32_t)n); esnap_put32(p + 4, (uint32_t)(n >> 32));
}
#ifdef __cplusplus
extern "C" {
#endif
/* Incremental IEEE CRC32: begin with UINT32_MAX, finish with XOR UINT32_MAX. */
uint32_t esnap_crc32(uint32_t crc, const void *data, size_t len);
#ifdef __cplusplus
}
#endif
#endif
