#ifndef VOLCA_BASS_HAL_ABI_CHECK_H
#define VOLCA_BASS_HAL_ABI_CHECK_H

#include <stddef.h>
#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
#define VB_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
extern "C" {
#else
#define VB_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#endif

/* ADR-002 Section 3.4 Mandatory Silicon & ABI Compile-Time Assertions */
VB_STATIC_ASSERT(sizeof(vb_pattern_slot_t) == 256u,
                 "User/Factory pattern slot must be 256 B");
VB_STATIC_ASSERT(offsetof(vb_pattern_slot_t, step_velocity) == 0xD0u,
                 "Pattern step_velocity table must reside at +0xD0");
VB_STATIC_ASSERT(offsetof(vb_pattern_slot_t, trailer) == 0xFCu,
                 "Pattern trailer must reside at +0xFC");

VB_STATIC_ASSERT(sizeof(vb_glob_record_t) == 256u,
                 "User Flash GLOB record must be 256 B");
VB_STATIC_ASSERT(offsetof(vb_glob_record_t, flags) == 0x08u,
                 "GLOB flags must reside at +0x08");
VB_STATIC_ASSERT(offsetof(vb_glob_record_t, midi_channel) == 0x0Au,
                 "GLOB midi_channel must reside at +0x0A");
VB_STATIC_ASSERT(offsetof(vb_glob_record_t, trailer) == 0xFCu,
                 "GLOB trailer must reside at +0xFC");

VB_STATIC_ASSERT(sizeof(vb_reworkd_sram_t) == 116u,
                 "REWORKD SRAM block must fit 0x20001BB4..0x20001C27 (116 B)");
VB_STATIC_ASSERT(sizeof(vb_reworkd_sram_t) <= VB_REWORKD_SRAM_MAX_BYTES &&
                     sizeof(vb_reworkd_sram_t) <= (VB_REWORKD_SRAM_EXT_END - VB_REWORKD_SRAM_BASE),
                 "REWORKD SRAM block exceeds 116 B / extended 204 B budget");

VB_STATIC_ASSERT(sizeof(vb_midi_msg_t) == 4u,
                 "Packed MIDI short message must be 4 B");

VB_STATIC_ASSERT(VB_MAIN_FLASH_SIZE == 65536u,
                 "TMPM330 Main Flash must be 64 KB");
VB_STATIC_ASSERT(VB_REWORKD_CAVE_START == 0x0000B800u && VB_REWORKD_CAVE_END == 0x0000DFFFu,
                 "Code cave bounds mismatch");
VB_STATIC_ASSERT((VB_REWORKD_CAVE_END - VB_REWORKD_CAVE_START + 1u) == 10240u,
                 "Code cave max size must be 10240 B");
VB_STATIC_ASSERT(VB_PSOC_IMAGE_START == 0x0000E000u && VB_PSOC_IMAGE_SIZE == 8192u,
                 "PSoC 1 image bounds mismatch");
VB_STATIC_ASSERT(VB_SRAM_OVERLAY_END == 0x20000200u && VB_REWORKD_SRAM_BASE == 0x20001BB4u,
                 "SRAM bounds mismatch");
VB_STATIC_ASSERT((VB_GLOB_STOCK_MASK & VB_GLOB_REWORKD_MASK) == 0u,
                 "GLOB bits 0..7 and 8..15 must be disjoint");

#if defined(__arm__)
VB_STATIC_ASSERT(sizeof(long) == 4u, "ARM Cortex-M3 EABI requires 32-bit long");
VB_STATIC_ASSERT(sizeof(void *) == 4u, "ARM Cortex-M3 requires 32-bit pointers");
#endif

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_ABI_CHECK_H */
