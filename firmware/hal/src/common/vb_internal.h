#ifndef VB_INTERNAL_H
#define VB_INTERNAL_H

#include "volca_bass_hal/vb_hal.h"

static inline void vb_memzero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0u; i < n; ++i) {
        p[i] = 0u;
    }
}

static inline void vb_memset_u8(void *dst, uint8_t val, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0u; i < n; ++i) {
        p[i] = val;
    }
}

static inline void vb_memcpy_u8(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t i;
    for (i = 0u; i < n; ++i) {
        d[i] = s[i];
    }
}

static inline int vb_memcmp_u8(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    size_t i;
    for (i = 0u; i < n; ++i) {
        if (pa[i] != pb[i]) {
            return (pa[i] < pb[i]) ? -1 : 1;
        }
    }
    return 0;
}

static inline uint16_t vb_read_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8u));
}

static inline uint16_t vb_read_u16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8u) | (uint16_t)p[1]);
}

static inline uint32_t vb_read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

static inline void vb_write_u32_le(uint8_t *p, uint32_t val) {
    p[0] = (uint8_t)(val & 0xFFu);
    p[1] = (uint8_t)((val >> 8u) & 0xFFu);
    p[2] = (uint8_t)((val >> 16u) & 0xFFu);
    p[3] = (uint8_t)((val >> 24u) & 0xFFu);
}

static inline void vb_write_u16_le(uint8_t *p, uint16_t val) {
    p[0] = (uint8_t)(val & 0xFFu);
    p[1] = (uint8_t)((val >> 8u) & 0xFFu);
}

static inline uint16_t vb_lfsr16_next(uint16_t lfsr) {
    uint16_t state = (lfsr == 0u) ? 0xACE1u : lfsr;
    if ((state & 1u) != 0u) {
        state = (uint16_t)((state >> 1u) ^ 0xB400u);
    } else {
        state = (uint16_t)(state >> 1u);
    }
    return state;
}

#endif /* VB_INTERNAL_H */
