#ifndef REWORKD_SRAM_H
#define REWORKD_SRAM_H

#include <stdint.h>
#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define REWORKD_SRAM_ADDR             0x20001BB4u
#define REWORKD_SRAM_SIZE             116u
#define REWORKD_SRAM_MAGIC            0x5257u /* 'RW' */

#define REWORKD_NOTE_NONE             0xFFu

/* voice_cursor bit layout */
#define REWORKD_VC_CURSOR_MASK        0x03u
#define REWORKD_VC_CHORD_SHIFT        2u
#define REWORKD_VC_CHORD_MASK         0x1Cu
#define REWORKD_VC_TRIG_MULTI_BIT     0x20u

/* arp_cfg bit layout */
#define REWORKD_ARP_CFG_ENABLE        0x01u
#define REWORKD_ARP_CFG_MODE_SHIFT    1u
#define REWORKD_ARP_CFG_MODE_MASK     0x0Eu
#define REWORKD_ARP_CFG_OCT_SHIFT     4u
#define REWORKD_ARP_CFG_OCT_MASK      0x30u
#define REWORKD_ARP_CFG_LATCH         0x40u
#define REWORKD_ARP_CFG_TX_ECHO       0x80u

/* arp_div bit layout */
#define REWORKD_ARP_DIV_MASK          0x07u
#define REWORKD_ARP_STATE_SHIFT       3u
#define REWORKD_ARP_STATE_MASK        0x38u
#define REWORKD_ARP_LATCHED_HOLD_BIT  0x40u
#define REWORKD_ARP_SWING_ODD_BIT     0x80u

/* arp_dir_oct bit layout */
#define REWORKD_ARP_DIR_DESC_BIT      0x01u
#define REWORKD_ARP_CUR_OCT_SHIFT     1u
#define REWORKD_ARP_CUR_OCT_MASK      0x06u
#define REWORKD_ARP_GATE_HIGH_BIT     0x08u
#define REWORKD_ARP_REC_STEPS_SHIFT   4u
#define REWORKD_ARP_REC_STEPS_MASK    0xF0u

/* lfo_cfg bit layout */
#define REWORKD_LFO_WAVE_MASK         0x07u
#define REWORKD_LFO_SYNC_SHIFT        3u
#define REWORKD_LFO_SYNC_MASK         0x38u
#define REWORKD_LFO_DUAL_ENV_BIT      0x40u
#define REWORKD_LFO_DRIFT_EN_BIT      0x80u

/* glob_pending bit layout */
#define REWORKD_PEND_FLASH_SAVE       0x01u
#define REWORKD_PEND_GLOB_SYNC        0x02u
#define REWORKD_PEND_ARP_REC_ACTIVE   0x04u
#define REWORKD_PEND_TOUCH_LOCKOUT    0x08u
#define REWORKD_PEND_TOUCH_OCT_SHIFT  4u
#define REWORKD_PEND_TOUCH_OCT_MASK   0x70u
#define REWORKD_PEND_TOUCH_ACTIVE     0x80u

/* ext_status bit layout (uint32_t) */
#define REWORKD_EXT_VEL_MASK          0x0000007Fu
#define REWORKD_EXT_DRIFT_SHIFT       7u
#define REWORKD_EXT_DRIFT_MASK        (0x7Fu << 7u)
#define REWORKD_EXT_PROG_SHIFT        14u
#define REWORKD_EXT_PROG_MASK         (0x0Fu << 14u)
#define REWORKD_EXT_LEVEL_SHIFT       18u
#define REWORKD_EXT_LEVEL_MASK        (0x7Fu << 18u)
#define REWORKD_EXT_HELD_SHIFT        25u
#define REWORKD_EXT_HELD_MASK         (0x1Fu << 25u)
#define REWORKD_EXT_VEL_EN_BIT        (1u << 30u)
#define REWORKD_EXT_CC_ECHO_BIT       (1u << 31u)

/* mk2_flags bit layout & timings */
#define REWORKD_MK2_MENU_OPEN         0x01u
#define REWORKD_MK2_FUNC_ARMED        0x02u
#define REWORKD_MK2_FUNC_COMBO        0x04u
#define REWORKD_MK2_SWALLOW_FUNC_REL  0x08u
#define REWORKD_MK2_PAD_PEEKED        0x10u
#define REWORKD_MK2_FUNC_HELD         0x20u
#define REWORKD_MK2_PAD_NONE          0xFFu
#define REWORKD_MK2_DBL_TAP_4MS       110u /* ~440 ms (PSoC 1 3-scan debounce tolerance) */
#define REWORKD_MK2_PEEK_HOLD_4MS     75u  /* ~300 ms */

/* mk2_flags2 bit layout & live-apply timing */
#define REWORKD_MK2_F2_LIVE_APPLY     0x01u
#define REWORKD_MK2_F2_LIVE_DIRTY     0x02u
#define REWORKD_MK2_F2_PEND_BAR_APPLY 0x04u
#define REWORKD_MK2_F2_PEND_BAR_SAVE  0x08u
#define REWORKD_MK2_F2_MEM_HELD       0x10u
#define REWORKD_MK2_F2_MEM_COMBO      0x20u
#define REWORKD_MK2_F2_FUNC_PASS      0x40u
#define REWORKD_MK2_F2_FUNC_MENU_HELD 0x80u
#define REWORKD_MK2_LIVE_DELAY_16MS   94u  /* ~1504 ms */

#if defined(__GNUC__) || defined(__clang__)
#define REWORKD_PACKED __attribute__((packed))
#else
#define REWORKD_PACKED
#endif

typedef struct REWORKD_PACKED reworkd_sram {
    uint16_t magic;               /* +0x00: 0x5257 ('RW') */
    uint8_t  voice_mode;          /* +0x02: 0..6 (Unison..Multi3Ch) */
    uint8_t  voice_cursor;        /* +0x03: b0..1 cursor, b2..4 chord_type, b5 trig */
    uint8_t  vco_notes[3];        /* +0x04..+0x06: VCO1..3 MIDI notes or 0xFF */
    uint8_t  vco_wave_mask;       /* +0x07: b0..2 saw/sq, b3 override active */
    uint8_t  vco_mute_mask;       /* +0x08: b0..2 VCO1..3 mute */
    int8_t   vco_oct_packed;      /* +0x09: 2b per VCO oct (-1..+1 encoded 0..2) */
    uint16_t lfsr16;              /* +0x0A..+0x0B: Galois LFSR (0xB400 tap) */
    uint8_t  arp_cfg;             /* +0x0C: enable, mode, octaves, latch, tx_echo */
    uint8_t  arp_div;             /* +0x0D: div(0..5), state(0..4), hold, swing_odd */
    uint8_t  arp_gate;            /* +0x0E: gate length 5..100% */
    uint8_t  arp_count;           /* +0x0F: 0..16 notes in arp buffer */
    uint8_t  arp_step_idx;        /* +0x10: current arp step index */
    uint8_t  arp_dir_oct;         /* +0x11: dir, cur_oct, gate_high */
    uint8_t  arp_active_note;     /* +0x12: currently sounding arp note or 0xFF */
    uint8_t  arp_tick_rem;        /* +0x13: remaining 24 PPQN ticks in step */
    uint8_t  arp_notes[16];       /* +0x14..+0x23: arrival-order notes */
    uint8_t  arp_sorted[16];      /* +0x24..+0x33: ascending sorted notes */
    uint8_t  vcf_adsr[4];         /* +0x34..+0x37: A, D, S, R (0..127) */
    uint8_t  vca_adsr[4];         /* +0x38..+0x3B: A, D, S, R (0..127) */
    uint8_t  vel_cfg;             /* +0x3C: b0..3 accent_q4, b4..5 v2cut, b6..7 v2amp */
    uint8_t  lfo_cfg;             /* +0x3D: wave(0..4), sync(0..5), dual_env, drift_en */
    uint8_t  lfo_cutoff_depth;    /* +0x3E: 0..127 */
    uint8_t  lfo_amp_depth;       /* +0x3F: 0..127 */
    uint8_t  lfo_phase_hi;        /* +0x40: 0..255 LFO phase accumulator */
    uint8_t  mod_wheel;           /* +0x41: CC 1 0..127 */
    uint8_t  cutoff_cc74;         /* +0x42: CC 74 0..127 (0x80 = pot follow bypass) */
    uint8_t  reso_cc71;           /* +0x43: CC 71 0..127 */
    uint8_t  seq_swing;           /* +0x44: 0..127 -> 50..75% */
    uint8_t  seq_vel_default;     /* +0x45: 1..127 */
    uint8_t  step_edit_idx;       /* +0x46: 0..15 */
    uint8_t  glob_pending;        /* +0x47: deferred main-loop commit flags */
    uint32_t ext_status;          /* +0x48..+0x4B: vel, drift, prog, level, held, flags */
    uint8_t  mk2_flags;           /* +0x4C: b0 MENU_OPEN, b1 FUNC_ARMED, b2 FUNC_COMBO, b3 SWALLOW_FUNC_REL, b4 PAD_PEEKED, b5 FUNC_HELD */
    uint8_t  mk2_func_t4ms;       /* +0x4D: 4ms tick of FUNC tap 1 (from TMRB9 0x20000214 >> 3) */
    uint8_t  mk2_held_pad;        /* +0x4E: 0..15 held pad inside Mk2 menu, or 0xFF none */
    uint8_t  mk2_hold_t4ms;       /* +0x4F: 4ms tick of pad press inside Mk2 menu */
    uint8_t  mk2_undo_snap[16];   /* +0x50..+0x5F: 16-byte pre-menu RAM snapshot for FUNC literal Undo */
    uint8_t  mk2_flags2;          /* +0x60: b0 LIVE_APPLY, b1 LIVE_DIRTY, b2 PEND_BAR_APPLY, b3 PEND_BAR_SAVE, b4 MEM_HELD, b5 MEM_COMBO, b6 FUNC_PASS, b7 FUNC_MENU_HELD */
    uint8_t  mk2_live_t16ms;      /* +0x61: 16ms tick of last draft edit (from 0x20000214 >> 5) */
    uint8_t  mk2_prev_step;       /* +0x62: last synth[0x0C] seq step (0..15), init 0xFF */
    uint8_t  mk2_pending_slot;    /* +0x63: memory slot (0..7) for pending bar-end save, init 0xFF */
    uint8_t  mk2_draft[16];       /* +0x64..+0x73: staged Mk2 draft buffer ('M','2'..XOR) */
} reworkd_sram_t;

_Static_assert(sizeof(reworkd_sram_t) == 116u, "REWORKD SRAM exact 116 bytes");
_Static_assert(sizeof(reworkd_sram_t) == sizeof(vb_reworkd_sram_t), "HAL SRAM size parity");

extern reworkd_sram_t g_reworkd_sram;

static inline reworkd_sram_t *reworkd_sram_ptr(void) {
    reworkd_sram_t *p = &g_reworkd_sram;
#ifdef REWORKD_TARGET_TMPM330
    __asm__("" : "+r"(p));
#endif
    return p;
}

static inline uint16_t reworkd_lfsr16_next(uint16_t state) {
    uint16_t lsb = (uint16_t)(state & 1u);
    if (state == 0u) {
        state = 0xACE1u;
    }
    state >>= 1u;
    if (lsb != 0u) {
        state ^= 0xB400u;
    }
    return state;
}

static inline uint8_t reworkd_ext_get_last_vel(const reworkd_sram_t *s) {
    return (uint8_t)(s->ext_status & REWORKD_EXT_VEL_MASK);
}

static inline void reworkd_ext_set_last_vel(reworkd_sram_t *s, uint8_t vel) {
    s->ext_status = (s->ext_status & ~REWORKD_EXT_VEL_MASK) | (uint32_t)(vel & 0x7Fu);
}

static inline uint8_t reworkd_ext_get_drift(const reworkd_sram_t *s) {
    return (uint8_t)((s->ext_status & REWORKD_EXT_DRIFT_MASK) >> REWORKD_EXT_DRIFT_SHIFT);
}

static inline void reworkd_ext_set_drift(reworkd_sram_t *s, uint8_t depth) {
    s->ext_status = (s->ext_status & ~REWORKD_EXT_DRIFT_MASK) |
                    (((uint32_t)(depth & 0x7Fu)) << REWORKD_EXT_DRIFT_SHIFT);
}

static inline uint8_t reworkd_ext_get_program(const reworkd_sram_t *s) {
    return (uint8_t)((s->ext_status & REWORKD_EXT_PROG_MASK) >> REWORKD_EXT_PROG_SHIFT);
}

static inline void reworkd_ext_set_program(reworkd_sram_t *s, uint8_t prog) {
    s->ext_status = (s->ext_status & ~REWORKD_EXT_PROG_MASK) |
                    (((uint32_t)(prog & 0x0Fu)) << REWORKD_EXT_PROG_SHIFT);
}

static inline uint8_t reworkd_ext_get_level(const reworkd_sram_t *s) {
    return (uint8_t)((s->ext_status & REWORKD_EXT_LEVEL_MASK) >> REWORKD_EXT_LEVEL_SHIFT);
}

static inline void reworkd_ext_set_level(reworkd_sram_t *s, uint8_t level) {
    s->ext_status = (s->ext_status & ~REWORKD_EXT_LEVEL_MASK) |
                    (((uint32_t)(level & 0x7Fu)) << REWORKD_EXT_LEVEL_SHIFT);
}

static inline uint8_t reworkd_ext_get_held(const reworkd_sram_t *s) {
    return (uint8_t)((s->ext_status & REWORKD_EXT_HELD_MASK) >> REWORKD_EXT_HELD_SHIFT);
}

static inline void reworkd_ext_set_held(reworkd_sram_t *s, uint8_t count) {
    uint32_t c = (count > 16u) ? 16u : (uint32_t)count;
    s->ext_status = (s->ext_status & ~REWORKD_EXT_HELD_MASK) |
                    (c << REWORKD_EXT_HELD_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* REWORKD_SRAM_H */
