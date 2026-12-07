#include <stddef.h>
#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"
#include "volca_bass_hal/vb_hal_flash.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_MK2_SEC
#define REWORKD_RO_SEC
#else
#define REWORKD_MK2_SEC
#define REWORKD_RO_SEC
#endif

enum {
    MK2_KIND_FIELD = 0,
    MK2_KIND_PRESET,
    MK2_KIND_DRIFT,
    MK2_KIND_RESERVED
};

typedef struct mk2_pad_desc {
    uint8_t kind_shift; /* hi 4b = kind, lo 4b = shift */
    uint8_t off;
    uint8_t mask;       /* bitmask for FIELD, preset base for PRESET/DRIFT */
    uint8_t count_def;  /* hi 4b = count, lo 4b = def_idx */
} mk2_pad_desc_t;

#define MK2_KS(kind, shift) ((uint8_t)(((uint8_t)(kind) << 4u) | ((uint8_t)(shift) & 0x0Fu)))
#define MK2_CD(cnt, def)    ((uint8_t)(((uint8_t)(cnt) << 4u) | ((uint8_t)(def) & 0x0Fu)))

REWORKD_RO_SEC static const uint8_t reworkd_mk2_str_base[15] = {
    0u, 16u, 21u, 25u, 2u, 31u, 35u, 40u, 47u, 55u, 57u, 62u, 68u, 8u, 73u
};

REWORKD_RO_SEC static const uint8_t reworkd_mk2_presets[18] = {
    25u, 50u, 75u, 95u,        /* off 0..3:   Gate */
    0u, 25u, 51u, 82u, 112u,   /* off 4..8:   Swing */
    0u, 32u, 64u, 96u, 127u,   /* off 9..13:  LFO Depth */
    0u, 24u, 64u, 112u         /* off 14..17: Drift */
};

REWORKD_RO_SEC static const mk2_pad_desc_t reworkd_mk2_pads[16] = {
    { MK2_KS(MK2_KIND_FIELD,    0u), 4u,  0x01u, MK2_CD(2u, 0u) }, /* Pad 1:  arp_cfg.en */
    { MK2_KS(MK2_KIND_FIELD,    1u), 4u,  0x0Eu, MK2_CD(5u, 0u) }, /* Pad 2:  arp_cfg.mode */
    { MK2_KS(MK2_KIND_FIELD,    4u), 4u,  0x30u, MK2_CD(4u, 0u) }, /* Pad 3:  arp_cfg.oct */
    { MK2_KS(MK2_KIND_FIELD,    0u), 5u,  0x07u, MK2_CD(6u, 3u) }, /* Pad 4:  arp_div */
    { MK2_KS(MK2_KIND_FIELD,    6u), 4u,  0x40u, MK2_CD(2u, 0u) }, /* Pad 5:  arp_cfg.latch */
    { MK2_KS(MK2_KIND_PRESET,   0u), 6u,  0x00u, MK2_CD(4u, 1u) }, /* Pad 6:  arp_gate */
    { MK2_KS(MK2_KIND_PRESET,   0u), 7u,  0x04u, MK2_CD(5u, 0u) }, /* Pad 7:  seq_swing */
    { MK2_KS(MK2_KIND_FIELD,    0u), 2u,  0xFFu, MK2_CD(7u, 0u) }, /* Pad 8:  voice_mode */
    { MK2_KS(MK2_KIND_FIELD,    2u), 3u,  0x1Cu, MK2_CD(8u, 0u) }, /* Pad 9:  chord_type */
    { MK2_KS(MK2_KIND_FIELD,    5u), 3u,  0x20u, MK2_CD(2u, 0u) }, /* Pad 10: eg_trig */
    { MK2_KS(MK2_KIND_FIELD,    0u), 8u,  0x07u, MK2_CD(5u, 0u) }, /* Pad 11: lfo_wave */
    { MK2_KS(MK2_KIND_FIELD,    3u), 8u,  0x38u, MK2_CD(6u, 0u) }, /* Pad 12: lfo_sync */
    { MK2_KS(MK2_KIND_PRESET,   0u), 9u,  0x09u, MK2_CD(5u, 0u) }, /* Pad 13: lfo_cutoff_depth */
    { MK2_KS(MK2_KIND_FIELD,    6u), 8u,  0x40u, MK2_CD(2u, 0u) }, /* Pad 14: dual_env */
    { MK2_KS(MK2_KIND_DRIFT,    0u), 11u, 0x0Eu, MK2_CD(4u, 0u) }, /* Pad 15: drift */
    { MK2_KS(MK2_KIND_RESERVED, 0u), 0u,  0u,    MK2_CD(1u, 0u) }  /* Pad 16: reserved */
};

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_ui_release_active_touch(reworkd_sram_t *s, uint16_t mask) {
    if ((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u) {
        (void)reworkd_touch_arp_ingest(0u, mask, 0x00u);
        s->glob_pending = (uint8_t)((s->glob_pending & (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE)) |
                                    REWORKD_PEND_TOUCH_LOCKOUT);
    }
}

static REWORKD_MK2_SEC uint8_t reworkd_mem_xor15(const uint8_t b[16]) {
    uint8_t xr = 0u;
    uint8_t i;
    for (i = 0u; i < 15u; ++i) {
        xr ^= b[i];
    }
    return xr;
}

/* ------------------------------------------------------------------------- */
/* Per-Memory Persistence (0xE0..0xEF, 16 B) & Snapshot Undo                 */
/* ------------------------------------------------------------------------- */

REWORKD_MK2_SEC void reworkd_mem_pack_bytes(uint8_t out16[16]) {
    const reworkd_sram_t *s = reworkd_sram_ptr();

    if (out16 == NULL) {
        return;
    }

    out16[0]  = 0x4Du; /* 'M' */
    out16[1]  = 0x32u; /* '2' */
    out16[2]  = s->voice_mode;
    out16[3]  = (uint8_t)(s->voice_cursor & (REWORKD_VC_CHORD_MASK | REWORKD_VC_TRIG_MULTI_BIT));
    out16[4]  = s->arp_cfg;
    out16[5]  = (uint8_t)(s->arp_div & REWORKD_ARP_DIV_MASK);
    out16[6]  = s->arp_gate;
    out16[7]  = s->seq_swing;
    out16[8]  = s->lfo_cfg;
    out16[9]  = s->lfo_cutoff_depth;
    out16[10] = s->lfo_amp_depth;
    out16[11] = reworkd_ext_get_drift(s);
    out16[12] = s->vel_cfg;
    out16[13] = (uint8_t)((s->vco_wave_mask & 0x0Fu) |
                          ((s->vco_mute_mask & 0x07u) << 4u) |
                          (((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u) ? 0x80u : 0u));
    out16[14] = (uint8_t)s->vco_oct_packed;
    out16[15] = reworkd_mem_xor15(out16);
}

static REWORKD_MK2_SEC uint8_t reworkd_clamp7_u8(uint8_t v) {
    return (v > 127u) ? 127u : v;
}

REWORKD_MK2_SEC uint8_t reworkd_mem_unpack_bytes(const uint8_t in16[16]) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t chg;
    uint8_t nv;
    uint8_t div;
    uint8_t gate;
    uint8_t lfo_cfg;

    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u ||
        reworkd_mem_xor15(in16) != in16[15]) {
        return 0u;
    }

    nv = (in16[2] <= (uint8_t)VB_VOICE_MULTI_3CH) ? in16[2] : (uint8_t)VB_VOICE_UNISON;
    chg = (uint8_t)(s->voice_mode ^ nv);
    s->voice_mode = nv;
    nv = (uint8_t)((s->voice_cursor & REWORKD_VC_CURSOR_MASK) |
                   (in16[3] & (REWORKD_VC_CHORD_MASK | REWORKD_VC_TRIG_MULTI_BIT)));
    chg |= (uint8_t)(s->voice_cursor ^ nv);
    s->voice_cursor = nv;
    chg |= (uint8_t)((s->arp_cfg ^ in16[4]) & REWORKD_ARP_CFG_ENABLE);
    s->arp_cfg = in16[4];
    div = (uint8_t)(in16[5] & REWORKD_ARP_DIV_MASK);
    s->arp_div = (uint8_t)((s->arp_div & (uint8_t)(~REWORKD_ARP_DIV_MASK)) |
                           ((div < 6u) ? div : (uint8_t)VB_ARP_DIV_1_16));
    gate = in16[6];
    s->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);
    s->seq_swing = reworkd_clamp7_u8(in16[7]);

    lfo_cfg = in16[8];
    if ((lfo_cfg & REWORKD_LFO_WAVE_MASK) >= 5u) {
        lfo_cfg &= (uint8_t)(~REWORKD_LFO_WAVE_MASK);
    }
    if ((lfo_cfg & REWORKD_LFO_SYNC_MASK) >= (uint8_t)(6u << REWORKD_LFO_SYNC_SHIFT)) {
        lfo_cfg &= (uint8_t)(~REWORKD_LFO_SYNC_MASK);
    }
    s->lfo_cfg = lfo_cfg;

    s->lfo_cutoff_depth = reworkd_clamp7_u8(in16[9]);
    s->lfo_amp_depth = reworkd_clamp7_u8(in16[10]);
    reworkd_ext_set_drift(s, reworkd_clamp7_u8(in16[11]));
    s->vel_cfg = in16[12];
    chg |= (uint8_t)(s->vco_wave_mask ^ (in16[13] & 0x0Fu));
    s->vco_wave_mask = (uint8_t)(in16[13] & 0x0Fu);
    chg |= (uint8_t)(s->vco_mute_mask ^ ((in16[13] >> 4u) & 0x07u));
    s->vco_mute_mask = (uint8_t)((in16[13] >> 4u) & 0x07u);
    s->ext_status = ((in16[13] & 0x80u) != 0u)
                    ? (s->ext_status | REWORKD_EXT_VEL_EN_BIT)
                    : (s->ext_status & ~REWORKD_EXT_VEL_EN_BIT);
    chg |= (uint8_t)((uint8_t)s->vco_oct_packed ^ in16[14]);
    s->vco_oct_packed = (int8_t)in16[14];

    if (chg != 0u) {
        reworkd_voice_flush_all();
    }

    if ((s->vco_wave_mask & 0x08u) != 0u) {
        reworkd_plat_set_vco_waves((uint8_t)(s->vco_wave_mask & 0x07u));
    }

    return 1u;
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_pack_glob_defaults(uint8_t out16[16]) {
    uint8_t rw = vb_flash_glob_get_reworkd_flags(reworkd_plat_glob_read_flags());
    uint8_t i;

    for (i = 0u; i < 16u; ++i) {
        out16[i] = 0u;
    }
    out16[0]  = 0x4Du; /* 'M' */
    out16[1]  = 0x32u; /* '2' */
    out16[2]  = (uint8_t)((rw >> 3u) & 1u);
    out16[4]  = (uint8_t)((rw & 1u) | ((rw & 2u) << 5u) | ((rw & 4u) << 5u));
    out16[5]  = (uint8_t)VB_ARP_DIV_1_16;
    out16[6]  = 50u;
    out16[8]  = (uint8_t)(((rw & 0x10u) << 2u) | ((rw & 0x40u) << 1u));
    out16[11] = (uint8_t)((rw >> 1u) & 32u);
    out16[12] = 0x5Cu;
    out16[13] = (uint8_t)((rw & 0x20u) << 2u);
    out16[14] = 0x15u;
    out16[15] = reworkd_mem_xor15(out16);
}

REWORKD_MK2_SEC void reworkd_mem_apply_glob_defaults(void) {
    uint8_t tmp[16];
    reworkd_mk2_pack_glob_defaults(tmp);
    (void)reworkd_mem_unpack_bytes(tmp);
    reworkd_glob_apply_bits(reworkd_plat_glob_read_flags());
    reworkd_plat_set_vco_waves(0u);
}

REWORKD_MK2_SEC uint8_t reworkd_mem_unpack_slot(const uint8_t *slot_256b) {
    if (slot_256b != NULL && reworkd_mem_unpack_bytes(slot_256b + 0xE0u) != 0u) {
        return 1u;
    }
    reworkd_mem_apply_glob_defaults();
    return 0u;
}

REWORKD_MK2_SEC REWORKD_USED void reworkd_c_mem_save_hook(void *dst, const void *src, uint32_t len) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (len == REWORKD_PATTERN_SIZE_BYTES && s->magic == REWORKD_SRAM_MAGIC && src != NULL) {
        uint8_t *src_mut = (uint8_t *)(uintptr_t)src;
        reworkd_mem_pack_bytes(src_mut + 0xE0u);
    }
    reworkd_plat_copy_raw(dst, src, len);
}

REWORKD_MK2_SEC REWORKD_USED void reworkd_c_mem_load_hook(void *dst, const void *src, uint32_t len) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_plat_copy_raw(dst, src, len);
    if (len == REWORKD_PATTERN_SIZE_BYTES && s->magic == REWORKD_SRAM_MAGIC) {
        (void)reworkd_mem_unpack_slot((const uint8_t *)dst);
    }
}

/* ------------------------------------------------------------------------- */
/* 16-Pad LED Bitmask, Formatting & Tap-to-Cycle Logic                       */
/* ------------------------------------------------------------------------- */

static REWORKD_MK2_SEC const uint8_t *reworkd_mk2_eval_buf(uint8_t tmp16[16]) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    if ((s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) {
        return s->mk2_draft;
    }
    reworkd_mem_pack_bytes(tmp16);
    return tmp16;
}

static REWORKD_MK2_SEC uint8_t reworkd_mk2_pad_eval(const uint8_t *raw, uint8_t pad_0_15, uint8_t *out_led) {
    const mk2_pad_desc_t *d = &reworkd_mk2_pads[pad_0_15];
    uint8_t kind = (uint8_t)(d->kind_shift >> 4u);
    uint8_t shift = (uint8_t)(d->kind_shift & 0x0Fu);
    uint8_t count = (uint8_t)(d->count_def >> 4u);
    uint8_t def_idx = (uint8_t)(d->count_def & 0x0Fu);
    uint8_t val = raw[d->off];
    uint8_t idx = 0u;
    uint8_t led = 0u;

    if (kind == MK2_KIND_FIELD) {
        idx = (uint8_t)((val & d->mask) >> shift);
        if (idx >= count) {
            idx = 0u;
        }
        led = (idx != def_idx) ? 1u : 0u;
    } else if (kind == MK2_KIND_PRESET) {
        const uint8_t *p = &reworkd_mk2_presets[d->mask];
        uint8_t i;
        idx = (uint8_t)(count - 1u);
        for (i = 0u; i + 1u < count; ++i) {
            if (val <= (uint8_t)(((uint16_t)p[i] + (uint16_t)p[i + 1u]) >> 1u)) {
                idx = i;
                break;
            }
        }
        led = (val != ((def_idx != 0u) ? p[def_idx] : 0u)) ? 1u : 0u;
    } else if (kind == MK2_KIND_DRIFT) {
        uint8_t dr = raw[11];
        if ((raw[8] & REWORKD_LFO_DRIFT_EN_BIT) != 0u && dr != 0u) {
            led = 1u;
            idx = (dr <= 44u) ? 1u : ((dr <= 88u) ? 2u : 3u);
        }
    }

    if (out_led != NULL) {
        *out_led = led;
    }
    return idx;
}

REWORKD_MK2_SEC REWORKD_NOINLINE uint16_t reworkd_mk2_led_mask(void) {
    uint8_t tmp16[16];
    const uint8_t *raw = reworkd_mk2_eval_buf(tmp16);
    uint16_t mask = 0u;
    uint8_t k;
    for (k = 0u; k < 16u; ++k) {
        uint8_t led = 0u;
        (void)reworkd_mk2_pad_eval(raw, k, &led);
        if (led != 0u) {
            mask |= (uint16_t)(1u << k);
        }
    }
    return mask;
}

static REWORKD_MK2_SEC void reworkd_mk2_format_pad_buf(uint8_t pad_0_15, char out5[5]) {
    uint8_t tmp16[16];
    uint8_t i;
    if (pad_0_15 >= 15u) {
        for (i = 0u; i < 4u; ++i) {
            out5[i] = '-';
        }
    } else {
        const uint8_t *raw = reworkd_mk2_eval_buf(tmp16);
        uint8_t idx = reworkd_mk2_pad_eval(raw, pad_0_15, NULL);
        const char *src = &reworkd_ui_strs4[(uint32_t)(reworkd_mk2_str_base[pad_0_15] + idx) * 4u];
        for (i = 0u; i < 4u; ++i) {
            out5[i] = src[i];
        }
    }
    out5[4] = '\0';
}

#ifndef REWORKD_TARGET_TMPM330
REWORKD_MK2_SEC const char *reworkd_mk2_format_pad_val(uint8_t pad_0_15) {
    static char s_mk2_pad_str[5];
    reworkd_mk2_format_pad_buf(pad_0_15, s_mk2_pad_str);
    return s_mk2_pad_str;
}
#endif

static REWORKD_MK2_SEC void reworkd_mk2_cycle_pad(uint8_t pad_0_15) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t *raw = s->mk2_draft;
    const mk2_pad_desc_t *d;
    uint8_t kind;
    uint8_t shift;
    uint8_t count;

    if (pad_0_15 >= 15u) {
        return;
    }
    d = &reworkd_mk2_pads[pad_0_15];
    kind = (uint8_t)(d->kind_shift >> 4u);
    shift = (uint8_t)(d->kind_shift & 0x0Fu);
    count = (uint8_t)(d->count_def >> 4u);

    if (kind == MK2_KIND_FIELD) {
        uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);
        if (idx >= count) {
            idx = 0u;
        }
        raw[d->off] = (uint8_t)((raw[d->off] & (uint8_t)(~d->mask)) |
                                ((uint8_t)(idx << shift) & d->mask));
    } else if (kind == MK2_KIND_PRESET || kind == MK2_KIND_DRIFT) {
        const uint8_t *p = &reworkd_mk2_presets[d->mask];
        uint8_t cur = (kind == MK2_KIND_DRIFT)
                      ? (((raw[8] & REWORKD_LFO_DRIFT_EN_BIT) != 0u) ? raw[11] : 0u)
                      : raw[d->off];
        uint8_t next = p[0];
        uint8_t i;
        for (i = 0u; i < count; ++i) {
            if (cur < p[i]) {
                next = p[i];
                break;
            }
        }
        if (kind == MK2_KIND_DRIFT) {
            raw[8] = (next > 0u)
                     ? (uint8_t)(raw[8] | REWORKD_LFO_DRIFT_EN_BIT)
                     : (uint8_t)(raw[8] & (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT));
            raw[11] = next;
        } else {
            raw[d->off] = next;
        }
    }
    raw[15] = reworkd_mem_xor15(raw);
}

/* ------------------------------------------------------------------------- */
/* Live Mk2 Menu State Machine (Staged Draft, Bar-End, Live Apply, 4-Btn UI) */
/* ------------------------------------------------------------------------- */

static REWORKD_MK2_SEC uint8_t reworkd_mk2_ctz16(uint16_t mask) {
#ifdef REWORKD_TARGET_TMPM330
    return (uint8_t)__builtin_ctz((unsigned)mask);
#else
    uint8_t k = 0u;
    while ((mask & 1u) == 0u) {
        mask >>= 1u;
        ++k;
    }
    return k;
#endif
}

static REWORKD_MK2_SEC void reworkd_mk2_load_draft_from_slot(reworkd_sram_t *s, uint8_t slot_0_7) {
    const uint8_t *slot_ptr = reworkd_plat_get_ram_bank_slot_ptr((uint8_t)(slot_0_7 & 0x07u));
    if (slot_ptr != NULL &&
        slot_ptr[0xE0u] == 0x4Du &&
        slot_ptr[0xE1u] == 0x32u &&
        reworkd_mem_xor15(slot_ptr + 0xE0u) == slot_ptr[0xEFu]) {
        reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 16u);
    } else {
        reworkd_mk2_pack_glob_defaults(s->mk2_draft);
    }
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_commit_draft(reworkd_sram_t *s) {
    uint8_t do_save = (uint8_t)(s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_SAVE);
    (void)reworkd_mem_unpack_bytes(s->mk2_draft);
    if (do_save != 0u) {
        uint8_t slot = (s->mk2_pending_slot < 8u)
                       ? s->mk2_pending_slot
                       : reworkd_plat_get_active_mem_slot();
        uint8_t *active_pat = reworkd_plat_get_active_pat_ptr();
        uint8_t *slot_ptr = reworkd_plat_get_ram_bank_slot_ptr(slot);
        if (active_pat != NULL) {
            reworkd_mem_pack_bytes(active_pat + 0xE0u);
            if (slot_ptr != NULL) {
                reworkd_plat_copy_raw(slot_ptr + 0xE0u, active_pat + 0xE0u, 16u);
            }
        }
        reworkd_request_flash_save();
        s->mk2_pending_slot = 0xFFu;
    }
    s->mk2_flags2 &= (uint8_t)(~(REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE));
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_mark_live_dirty(reworkd_sram_t *s) {
    if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u) {
        s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |
                                  REWORKD_MK2_F2_LIVE_DIRTY);
        s->mk2_live_t16ms = reworkd_plat_now_16ms();
    }
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_show(const char *msg4) {
    reworkd_plat_set_step_leds(reworkd_mk2_led_mask());
    reworkd_plat_display_7seg4(msg4);
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_show_pad(uint8_t pad_0_15, uint8_t with_leds) {
    char buf[5];
    reworkd_mk2_format_pad_buf(pad_0_15, buf);
    if (with_leds != 0u) {
        reworkd_plat_set_step_leds(reworkd_mk2_led_mask());
    }
    reworkd_plat_display_7seg4(buf);
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_fmt_slot(char c0, uint8_t slot, char out5[5]) {
    char d = (char)('1' + slot);
    out5[0] = c0;
    out5[1] = ' ';
    out5[2] = 'M';
    out5[3] = d;
    out5[4] = '\0';
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_reset_held(reworkd_sram_t *s) {
    s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
    s->mk2_flags &= (uint8_t)(~REWORKD_MK2_PAD_PEEKED);
}

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_arm_panel_leds(const reworkd_sram_t *s) {
    reworkd_plat_set_func_led_blink(1u);
    reworkd_plat_set_step_mode_led((uint8_t)(s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY));
}

_Static_assert((REWORKD_MK2_F2_FUNC_PASS << 1) == REWORKD_MK2_F2_FUNC_MENU_HELD &&
               (REWORKD_MK2_F2_FUNC_MENU_HELD >> 4) == REWORKD_MK2_SWALLOW_FUNC_REL,
               "exit_msg swallow derivation relies on flag bit layout");

static REWORKD_MK2_SEC REWORKD_NOINLINE void reworkd_mk2_exit_msg(uint16_t touch_mask, const char *msg4, uint8_t keep_flags2_mask) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_plat_display_7seg4(msg4);
    /* Stock never saw the FUNC press (MENU_HELD && !PASS): swallow its release. */
    s->mk2_flags = (uint8_t)((s->mk2_flags |
                              ((s->mk2_flags2 & (uint8_t)~(s->mk2_flags2 << 1)) >> 4)) &
                             REWORKD_MK2_SWALLOW_FUNC_REL);
    s->mk2_flags2 &= keep_flags2_mask;
    s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
    reworkd_plat_set_func_led_blink(0u);
    reworkd_plat_restore_panel_leds();
    if (touch_mask != 0u) {
        s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
    }
}

REWORKD_MK2_SEC uint8_t reworkd_mk2_is_open(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    return (s->magic == REWORKD_SRAM_MAGIC &&
            (s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) ? 1u : 0u;
}

REWORKD_MK2_SEC void reworkd_mk2_on_clock_tick(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t cur_step;

    if (s->magic != REWORKD_SRAM_MAGIC) {
        return;
    }

    cur_step = (uint8_t)(reworkd_plat_get_seq_step() & 0x0Fu);
    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {
        if (reworkd_plat_is_playing() == 0u ||
            (s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step)) {
            reworkd_mk2_commit_draft(s);
        }
    }
    s->mk2_prev_step = cur_step;
}

REWORKD_MK2_SEC void reworkd_mk2_menu_tick(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t now;

    if (s->magic != REWORKD_SRAM_MAGIC) {
        return;
    }

    now = reworkd_plat_now_4ms();

    /* Expire double-tap arming window before 8-bit 1.024s wraparound */
    if ((s->mk2_flags & REWORKD_MK2_MENU_OPEN) == 0u) {
        if ((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u &&
            (uint8_t)(now - s->mk2_func_t4ms) > REWORKD_MK2_DBL_TAP_4MS) {
            s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);
        }
    } else {
        if (s->mk2_held_pad < 16u &&
            (s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u &&
            (uint8_t)(now - s->mk2_hold_t4ms) >= REWORKD_MK2_PEEK_HOLD_4MS) {
            s->mk2_flags |= REWORKD_MK2_PAD_PEEKED;
            reworkd_mk2_show_pad(s->mk2_held_pad, 0u);
        }

        if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u &&
            (uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= REWORKD_MK2_LIVE_DELAY_16MS) {
            s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_LIVE_DIRTY);
            if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u) {
                s->mk2_flags2 |= REWORKD_MK2_F2_PEND_BAR_APPLY;
                s->mk2_prev_step = reworkd_plat_get_seq_step();
            }
        }
    }

    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u &&
        reworkd_plat_is_playing() == 0u) {
        reworkd_mk2_commit_draft(s);
    }
}

static REWORKD_MK2_SEC uint8_t reworkd_mk2_handle_touch_ex(uint16_t touch_mask, uint16_t prev_mask, uint8_t extra) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t now = reworkd_plat_now_4ms();
    uint8_t single_new;

    if ((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_MENU_HELD) != 0u) {
        reworkd_mk2_reset_held(s);
        if (touch_mask != 0u && (s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) == 0u) {
            s->mk2_flags2 |= REWORKD_MK2_F2_FUNC_PASS;
            reworkd_plat_stock_button(7u, 1u);
        }
        if ((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) != 0u) {
            reworkd_plat_stock_touch(touch_mask, extra);
        }
        return 1u;
    }

    single_new = (prev_mask == 0u &&
                  touch_mask != 0u &&
                  (touch_mask & (uint16_t)(touch_mask - 1u)) == 0u) ? 1u : 0u;

    if ((s->mk2_flags2 & REWORKD_MK2_F2_MEM_HELD) != 0u ||
        s->mk2_held_pad == REWORKD_MK2_PAD_NONE) {
        uint8_t mem = (uint8_t)(s->mk2_flags2 & REWORKD_MK2_F2_MEM_HELD);
        if (mem != 0u) {
            reworkd_mk2_reset_held(s);
        }
        if (single_new != 0u) {
            uint8_t k = reworkd_mk2_ctz16(touch_mask);
            if (mem != 0u) {
                s->mk2_flags2 |= REWORKD_MK2_F2_MEM_COMBO;
                if (k < 8u) {
                    reworkd_mk2_show_pad(15u, 0u);
                } else {
                    char msg[5];
                    uint8_t imp_slot = (uint8_t)(k - 8u);
                    reworkd_mk2_load_draft_from_slot(s, imp_slot);
                    reworkd_mk2_mark_live_dirty(s);
                    reworkd_mk2_fmt_slot('I', imp_slot, msg);
                    reworkd_mk2_show(msg);
                }
            } else {
                reworkd_mk2_reset_held(s);
                s->mk2_held_pad = k;
                s->mk2_hold_t4ms = now;
            }
        }
    } else if (s->mk2_held_pad < 16u &&
               (touch_mask & (uint16_t)(1u << s->mk2_held_pad)) == 0u) {
        if ((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u) {
            reworkd_mk2_cycle_pad(s->mk2_held_pad);
            if (s->mk2_held_pad < 15u) {
                reworkd_mk2_mark_live_dirty(s);
            }
            reworkd_mk2_show_pad(s->mk2_held_pad, 1u);
        }
        reworkd_mk2_reset_held(s);
    }

    return 1u;
}

REWORKD_MK2_SEC uint8_t reworkd_mk2_handle_touch(uint16_t touch_mask, uint16_t prev_mask) {
    return reworkd_mk2_handle_touch_ex(touch_mask, prev_mask, 0u);
}

static REWORKD_MK2_SEC void reworkd_mk2_note_combo(reworkd_sram_t *s) {
    if ((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u) {
        s->mk2_flags |= REWORKD_MK2_FUNC_COMBO;
    }
    s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);
}

REWORKD_MK2_SEC uint8_t reworkd_mk2_handle_button(uint32_t btn_idx, uint32_t pressed,
                                                  uint8_t ui_mode, uint16_t touch_mask) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t now = reworkd_plat_now_4ms();

    if (btn_idx == 7u && pressed == 0u &&
        (s->mk2_flags & REWORKD_MK2_SWALLOW_FUNC_REL) != 0u) {
        s->mk2_flags &= (uint8_t)(~REWORKD_MK2_SWALLOW_FUNC_REL);
        return 1u;
    }

    if ((s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) {
        if (pressed == 0u) {
            if (btn_idx == 7u && (s->mk2_flags2 & REWORKD_MK2_F2_FUNC_MENU_HELD) != 0u) {
                uint8_t was_pass = (uint8_t)(s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS);
                s->mk2_flags2 &= (uint8_t)(~(REWORKD_MK2_F2_FUNC_MENU_HELD | REWORKD_MK2_F2_FUNC_PASS));
                if (was_pass != 0u) {
                    reworkd_plat_stock_button(7u, 0u);
                    reworkd_mk2_arm_panel_leds(s);
                    reworkd_plat_set_step_leds(reworkd_mk2_led_mask());
                } else {
                    (void)reworkd_mem_unpack_bytes(s->mk2_undo_snap);
                    s->mk2_pending_slot = 0xFFu;
                    reworkd_mk2_exit_msg(touch_mask, "Undo", REWORKD_MK2_F2_LIVE_APPLY);
                }
            } else if (btn_idx == 0u && (s->mk2_flags2 & REWORKD_MK2_F2_MEM_HELD) != 0u) {
                s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_MEM_HELD);
                if ((s->mk2_flags2 & REWORKD_MK2_F2_MEM_COMBO) != 0u) {
                    s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_MEM_COMBO);
                } else {
                    reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);
                    reworkd_mk2_show("rLd ");
                }
            }
            return 1u;
        }

        if (btn_idx == 0u || btn_idx == 7u) {
            uint8_t held = (btn_idx == 0u) ? REWORKD_MK2_F2_MEM_HELD : REWORKD_MK2_F2_FUNC_MENU_HELD;
            uint8_t clr  = (btn_idx == 0u) ? REWORKD_MK2_F2_MEM_COMBO : REWORKD_MK2_F2_FUNC_PASS;
            s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~clr)) | held);
            reworkd_mk2_reset_held(s);
        } else if (btn_idx == 1u) {
            uint8_t on;
            s->mk2_flags2 ^= REWORKD_MK2_F2_LIVE_APPLY;
            on = (uint8_t)(s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY);
            if (on == 0u) {
                s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_LIVE_DIRTY);
            }
            reworkd_plat_set_step_mode_led(on);
            reworkd_mk2_show((on != 0u) ? "LIon" : "LIoF");
        } else if (btn_idx == 2u || btn_idx == 3u) {
            uint8_t is_rec = (btn_idx == 3u) ? 1u : 0u;
            uint8_t f = (uint8_t)(REWORKD_MK2_F2_PEND_BAR_APPLY |
                                  ((is_rec != 0u) ? REWORKD_MK2_F2_PEND_BAR_SAVE : 0u));
            char msg[5];
            const char *exit_str = "LIVE";
            if (is_rec != 0u) {
                uint8_t slot = reworkd_plat_get_active_mem_slot();
                reworkd_mk2_fmt_slot('S', slot, msg);
                s->mk2_pending_slot = slot;
                exit_str = msg;
            }
            s->mk2_flags2 = (uint8_t)((s->mk2_flags2 &
                                       (uint8_t)(~(REWORKD_MK2_F2_LIVE_DIRTY | REWORKD_MK2_F2_PEND_BAR_SAVE))) | f);
            if (reworkd_plat_is_playing() == 0u) {
                reworkd_mk2_commit_draft(s);
            } else {
                s->mk2_prev_step = reworkd_plat_get_seq_step();
            }
            reworkd_mk2_exit_msg(touch_mask, exit_str, (uint8_t)(REWORKD_MK2_F2_LIVE_APPLY | f));
        }
        return 1u;
    }

    if (ui_mode != 0x00u || btn_idx != 7u) {
        if (ui_mode != 0x00u) {
            s->mk2_flags &= (uint8_t)(~(REWORKD_MK2_FUNC_ARMED |
                                        REWORKD_MK2_FUNC_COMBO |
                                        REWORKD_MK2_FUNC_HELD));
        } else if (pressed != 0u) {
            reworkd_mk2_note_combo(s);
        }
        return 0u;
    }

    {
        uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) ? 1u : 0u;
        if (pressed != 0u) {
            if ((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u && in_win != 0u) {
                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {
                    reworkd_mk2_commit_draft(s);
                }
                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);
                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;
                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
                s->mk2_hold_t4ms = now;
                s->mk2_pending_slot = 0xFFu;
                s->mk2_prev_step = reworkd_plat_get_seq_step();
                reworkd_mem_pack_bytes(s->mk2_undo_snap);
                reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);

                reworkd_ui_release_active_touch(s, touch_mask);
                if (touch_mask != 0u) {
                    s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
                }

                reworkd_mk2_arm_panel_leds(s);
                reworkd_mk2_show("Mh2 ");
                return 1u;
            }

            s->mk2_flags = (uint8_t)((s->mk2_flags & (uint8_t)(~(REWORKD_MK2_FUNC_ARMED |
                                                                  REWORKD_MK2_FUNC_COMBO |
                                                                  REWORKD_MK2_SWALLOW_FUNC_REL))) |
                                     REWORKD_MK2_FUNC_HELD);
            s->mk2_func_t4ms = now;
            return 0u;
        }

        {
            uint8_t fl = (uint8_t)(s->mk2_flags & (uint8_t)(~(REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)));
            if ((fl & REWORKD_MK2_FUNC_COMBO) == 0u && in_win != 0u) {
                fl |= REWORKD_MK2_FUNC_ARMED;
                s->mk2_func_t4ms = now;
            }
            s->mk2_flags = fl;
        }
        return 0u;
    }
}

/* ------------------------------------------------------------------------- */
/* C11 Shared UI Entry Points                                                */
/* ------------------------------------------------------------------------- */

REWORKD_MK2_SEC void reworkd_ui_on_main_tick(void) {
    reworkd_mk2_menu_tick();
    reworkd_service_deferred_flash();
}

REWORKD_MK2_SEC REWORKD_USED uint8_t reworkd_ui_on_touch_event(uint16_t touch_mask, uint8_t extra) {
    reworkd_sram_t *s = reworkd_sram_ptr();

    if (s->magic == REWORKD_SRAM_MAGIC) {
        uint16_t prev_mask = reworkd_plat_get_touch_shadow();
        uint8_t ui_mode;

        if ((s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) {
            if ((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_MENU_HELD) == 0u) {
                reworkd_plat_set_touch_shadow(touch_mask);
            }
            (void)reworkd_mk2_handle_touch_ex(touch_mask, prev_mask, extra);
            return 1u;
        }

        if (touch_mask != 0u) {
            reworkd_mk2_note_combo(s);
        }

        ui_mode = reworkd_plat_get_ui_mode();
        if (ui_mode == 0x00u && (s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u) {
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE);
            reworkd_plat_set_touch_shadow(touch_mask);
            if (touch_mask == 0u) {
                s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_LOCKOUT);
            }
            return 1u;
        }

        if ((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u ||
            (uint8_t)(s->voice_mode - 1u) < 5u) {
            if (ui_mode == 0x00u) {
                if (touch_mask == prev_mask) {
                    return 1u;
                }
                if (reworkd_touch_arp_ingest(touch_mask, prev_mask, ui_mode) != 0u) {
                    reworkd_plat_set_touch_shadow(touch_mask);
                    reworkd_plat_stock_touch_led(touch_mask);
                    return 1u;
                }
            } else {
                reworkd_ui_release_active_touch(s, prev_mask);
                if (touch_mask != 0u) {
                    s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
                } else {
                    s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_LOCKOUT);
                }
            }
        }
    }

    reworkd_plat_stock_touch(touch_mask, extra);
    return 0u;
}

REWORKD_MK2_SEC REWORKD_USED uint8_t reworkd_ui_on_button_event(uint32_t btn_idx, uint32_t pressed) {
    reworkd_sram_t *s = reworkd_sram_ptr();

    if (s->magic == REWORKD_SRAM_MAGIC) {
        uint8_t ui_mode = reworkd_plat_get_ui_mode();
        uint16_t touch_mask = reworkd_plat_get_touch_shadow();

        if (reworkd_mk2_handle_button(btn_idx, pressed, ui_mode, touch_mask) != 0u) {
            return 1u;
        }

        if (pressed != 0u && (btn_idx == 7u || btn_idx == 0u || btn_idx == 1u)) {
            reworkd_ui_release_active_touch(s, touch_mask);
        }
    }

    reworkd_plat_stock_button(btn_idx, pressed);

    if (s->magic == REWORKD_SRAM_MAGIC) {
        uint8_t clr_rec = 0u;
        if (btn_idx == 2u && reworkd_plat_is_playing() == 0u) {
            clr_rec = 1u;
            if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                reworkd_arp_flush();
            }
        } else if (btn_idx == 3u && reworkd_plat_is_rec_armed() == 0u) {
            clr_rec = 1u;
        }
        if (clr_rec != 0u) {
            reworkd_arp_clear_rec_state();
        }
    }

    return 0u;
}
