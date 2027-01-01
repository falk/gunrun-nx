// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>

static inline void neo_blend_eight(uint16_t *dst, uint16x8_t colours, uint16_t base) {
    const uint16x8_t opaque = vorrq_u16(vdupq_n_u16(base), colours);
    vst1q_u16(dst, vbslq_u16(vceqzq_u16(colours), vld1q_u16(dst), opaque));
}
#endif

// A zero pen leaves the sprite underneath visible. The caller guarantees
// 16 contiguous destinations, including any transparent padding after zoom.
static inline void neo_blend_sprite_row(uint16_t *dst, const uint8_t *pens, uint16_t base, const uint8_t *columns, int zoom) {
#if defined(__aarch64__) && defined(__ARM_NEON)
    uint8x16_t row = vld1q_u8(pens);
    if (zoom != 15) {
        row = vqtbl1q_u8(row, vld1q_u8(columns)); // out-of-range indices become transparent
    }
    neo_blend_eight(dst, vmovl_u8(vget_low_u8(row)), base);
    neo_blend_eight(dst + 8, vmovl_high_u8(row), base);
#else
    for (int i = 0; i <= zoom; ++i) {
        const uint8_t pen = pens[zoom == 15 ? i : columns[i]];
        dst[i] = pen ? (uint16_t)(base | pen) : dst[i];
    }
#endif
}
