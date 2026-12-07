#include <stddef.h>
#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_MK2_SEC
#define REWORKD_RO_SEC
#else
#define REWORKD_MK2_SEC
#define REWORKD_RO_SEC
#endif

enum {
    MK2_KIND_BIT_TOGGLE = 0,
    MK2_KIND_FIELD,
    MK2_KIND_VOICE_MODE,
    MK2_KIND_PRESET,
    MK2_KIND_DRIFT,
    MK2_KIND_RESERVED
};

typedef struct mk2_pad_desc {
    uint8_t kind_shift; /* hi 4b = kind, lo 4b = shift */
    uint8_t off;
    uint8_t mask;
    uint8_t count;
    uint8_t def_val;
    uint8_t str_base;
} mk2_pad_desc_t;

#define MK2_KS(kind, shift) ((uint8_t)(((uint8_t)(kind) << 4u) | ((uint8_t)(shift) & 0x0Fu)))

REWORKD_RO_SEC static const char reworkd_mk2_strs[68][5] = {
    /* 0..1: Pad 1 Arp En */
    "ArPo", "ArP1",
    /* 2..6: Pad 2 Arp Mode */
    "UP  ", "dn  ", "Ud  ", "ordr", "rnd ",
    /* 7..10: Pad 3 Arp Oct */
    "oc 1", "oc 2", "oc 3", "oc 4",
    /* 11..16: Pad 4 Arp Div */
    "d  4", "d  8", "d 8t", "d 16", "d16t", "d 32",
    /* 17..18: Pad 5 Arp Latch */
    "Ltc0", "Ltc1",
    /* 19..22: Pad 6 Arp Gate */
    "Gt25", "Gt50", "Gt75", "Gt95",
    /* 23..27: Pad 7 Swing */
    "S 50", "S 55", "S 60", "S 66", "S 72",
    /* 28..34: Pad 8 Voice Mode */
    "UnIS", "PLy3", "oct ", "5th ", "Chrd", "CycL", "3Ch ",
    /* 35..42: Pad 9 Chord Type */
    "MAJ ", "MIn ", "SuS2", "SuS4", "MAJ7", "MIn7", "doM7", "dIM ",
    /* 43..44: Pad 10 EG Trigger */
    "SngL", "MLtI",
    /* 45..49: Pad 11 LFO Wave */
    "trI ", "SAdn", "SAUP", "Sqr ", "S-H ",
    /* 50..55: Pad 12 LFO Sync */
    { 'F', 'r', 'E', 'E', '\0' }, "1- 4", "1- 8", "1-8t", "1-16", "1-32",
    /* 56..60: Pad 13 LFO Depth */
    "Ld 0", "Ld32", "Ld64", "Ld96", "Ld12",
    /* 61..62: Pad 14 Dual ADSR */
    "dEn0", "dEn1",
    /* 63..66: Pad 15 Drift */
    "drF0", "drF1", "drF2", "drF3",
    /* 67: Pad 16 Reserved */
    "----"
};

REWORKD_RO_SEC static const uint8_t reworkd_mk2_presets[18] = {
    25u, 50u, 75u, 95u,        /* off 0..3:   Gate */
    0u, 25u, 51u, 82u, 112u,   /* off 4..8:   Swing */
    0u, 32u, 64u, 96u, 127u,   /* off 9..13:  LFO Depth */
    0u, 24u, 64u, 112u         /* off 14..17: Drift */
};

REWORKD_RO_SEC static const uint8_t reworkd_mk2_voice_cc[7] = {
    0u, 32u, 52u, 74u, 96u, 112u, 127u
};

REWORKD_RO_SEC static const mk2_pad_desc_t reworkd_mk2_pads[16] = {
    { MK2_KS(MK2_KIND_BIT_TOGGLE, 0u), (uint8_t)offsetof(reworkd_sram_t, arp_cfg),          0x01u, 2u, 0u,  0u },
    { MK2_KS(MK2_KIND_FIELD,      1u), (uint8_t)offsetof(reworkd_sram_t, arp_cfg),          0x0Eu, 5u, 0u,  2u },
    { MK2_KS(MK2_KIND_FIELD,      4u), (uint8_t)offsetof(reworkd_sram_t, arp_cfg),          0x30u, 4u, 0u,  7u },
    { MK2_KS(MK2_KIND_FIELD,      0u), (uint8_t)offsetof(reworkd_sram_t, arp_div),          0x07u, 6u, 3u, 11u },
    { MK2_KS(MK2_KIND_BIT_TOGGLE, 6u), (uint8_t)offsetof(reworkd_sram_t, arp_cfg),          0x40u, 2u, 0u, 17u },
    { MK2_KS(MK2_KIND_PRESET,     0u), (uint8_t)offsetof(reworkd_sram_t, arp_gate),         0x00u, 4u, 50u,19u },
    { MK2_KS(MK2_KIND_PRESET,     0u), (uint8_t)offsetof(reworkd_sram_t, seq_swing),        0x04u, 5u, 0u, 23u },
    { MK2_KS(MK2_KIND_VOICE_MODE, 0u), (uint8_t)offsetof(reworkd_sram_t, voice_mode),       0xFFu, 7u, 0u, 28u },
    { MK2_KS(MK2_KIND_FIELD,      2u), (uint8_t)offsetof(reworkd_sram_t, voice_cursor),     0x1Cu, 8u, 0u, 35u },
    { MK2_KS(MK2_KIND_BIT_TOGGLE, 5u), (uint8_t)offsetof(reworkd_sram_t, voice_cursor),     0x20u, 2u, 0u, 43u },
    { MK2_KS(MK2_KIND_FIELD,      0u), (uint8_t)offsetof(reworkd_sram_t, lfo_cfg),          0x07u, 5u, 0u, 45u },
    { MK2_KS(MK2_KIND_FIELD,      3u), (uint8_t)offsetof(reworkd_sram_t, lfo_cfg),          0x38u, 6u, 0u, 50u },
    { MK2_KS(MK2_KIND_PRESET,     0u), (uint8_t)offsetof(reworkd_sram_t, lfo_cutoff_depth), 0x09u, 5u, 0u, 56u },
    { MK2_KS(MK2_KIND_BIT_TOGGLE, 6u), (uint8_t)offsetof(reworkd_sram_t, lfo_cfg),          0x40u, 2u, 0u, 61u },
    { MK2_KS(MK2_KIND_DRIFT,      0u), 0u,                                                  0x0Eu, 4u, 0u, 63u },
    { MK2_KS(MK2_KIND_RESERVED,   0u), 0u,                                                  0u,    1u, 0u, 67u }
};

static REWORKD_MK2_SEC void reworkd_mk2_flush_voices(reworkd_sram_t *s) {
    reworkd_arp_flush();
    reworkd_plat_all_notes_off();
    s->vco_notes[0] = REWORKD_NOTE_NONE;
    s->vco_notes[1] = REWORKD_NOTE_NONE;
    s->vco_notes[2] = REWORKD_NOTE_NONE;
}

static REWORKD_MK2_SEC void reworkd_ui_release_active_touch(reworkd_sram_t *s, uint16_t mask) {
    if ((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u) {
        (void)reworkd_touch_arp_ingest(0u, mask, 0x00u);
        s->glob_pending = (uint8_t)((s->glob_pending & (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE)) |
                                    REWORKD_PEND_TOUCH_LOCKOUT);
    }
}

/* ------------------------------------------------------------------------- */
/* Per-Memory Persistence (0xE0..0xEF, 16 B) & Snapshot Undo                 */
/* ------------------------------------------------------------------------- */

REWORKD_MK2_SEC void reworkd_mem_pack_bytes(uint8_t out16[16]) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t xr = 0u;
    uint8_t i;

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

    for (i = 0u; i < 15u; ++i) {
        xr ^= out16[i];
    }
    out16[15] = xr;
}

static REWORKD_MK2_SEC uint8_t reworkd_clamp7_u8(uint8_t v) {
    return (v > 127u) ? 127u : v;
}

REWORKD_MK2_SEC uint8_t reworkd_mem_unpack_bytes(const uint8_t in16[16]) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t xr = 0u;
    uint8_t i;
    uint8_t div;
    uint8_t gate;
    uint8_t lfo_wave;
    uint8_t lfo_sync;
    uint8_t lfo_cfg;

    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u) {
        return 0u;
    }
    for (i = 0u; i < 15u; ++i) {
        xr ^= in16[i];
    }
    if (xr != in16[15]) {
        return 0u;
    }

    s->voice_mode = (in16[2] <= (uint8_t)VB_VOICE_MULTI_3CH) ? in16[2] : (uint8_t)VB_VOICE_UNISON;
    s->voice_cursor = (uint8_t)((s->voice_cursor & REWORKD_VC_CURSOR_MASK) |
                                (in16[3] & (REWORKD_VC_CHORD_MASK | REWORKD_VC_TRIG_MULTI_BIT)));
    s->arp_cfg = in16[4];
    div = (uint8_t)(in16[5] & REWORKD_ARP_DIV_MASK);
    s->arp_div = (uint8_t)((s->arp_div & (uint8_t)(~REWORKD_ARP_DIV_MASK)) |
                           ((div < 6u) ? div : (uint8_t)VB_ARP_DIV_1_16));
    gate = in16[6];
    s->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);
    s->seq_swing = reworkd_clamp7_u8(in16[7]);

    lfo_cfg = in16[8];
    lfo_wave = (uint8_t)(lfo_cfg & REWORKD_LFO_WAVE_MASK);
    lfo_sync = (uint8_t)((lfo_cfg & REWORKD_LFO_SYNC_MASK) >> REWORKD_LFO_SYNC_SHIFT);
    s->lfo_cfg = (uint8_t)((lfo_cfg & (REWORKD_LFO_DUAL_ENV_BIT | REWORKD_LFO_DRIFT_EN_BIT)) |
                           ((lfo_wave < 5u) ? lfo_wave : 0u) |
                           ((((lfo_sync < 6u) ? lfo_sync : 0u) << REWORKD_LFO_SYNC_SHIFT) &
                            REWORKD_LFO_SYNC_MASK));

    s->lfo_cutoff_depth = reworkd_clamp7_u8(in16[9]);
    s->lfo_amp_depth = reworkd_clamp7_u8(in16[10]);
    reworkd_ext_set_drift(s, reworkd_clamp7_u8(in16[11]));
    s->vel_cfg = in16[12];
    s->vco_wave_mask = (uint8_t)(in16[13] & 0x0Fu);
    s->vco_mute_mask = (uint8_t)((in16[13] >> 4u) & 0x07u);
    s->ext_status = ((in16[13] & 0x80u) != 0u)
                    ? (s->ext_status | REWORKD_EXT_VEL_EN_BIT)
                    : (s->ext_status & ~REWORKD_EXT_VEL_EN_BIT);
    s->vco_oct_packed = (int8_t)in16[14];

    reworkd_mk2_flush_voices(s);
    reworkd_arp_set_state(((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u)
                          ? (uint8_t)VB_ARP_STATE_IDLE
                          : (uint8_t)VB_ARP_STATE_DISABLED);

    if ((s->vco_wave_mask & 0x08u) != 0u) {
        reworkd_plat_set_vco_waves((uint8_t)(s->vco_wave_mask & 0x07u));
    }

    return 1u;
}

REWORKD_MK2_SEC void reworkd_mem_apply_glob_defaults(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();

    s->voice_mode = (uint8_t)VB_VOICE_UNISON;
    s->voice_cursor &= REWORKD_VC_CURSOR_MASK;
    s->arp_cfg = 0u;
    s->arp_div = (uint8_t)(((uint8_t)VB_ARP_STATE_DISABLED << REWORKD_ARP_STATE_SHIFT) |
                           (uint8_t)VB_ARP_DIV_1_16);
    s->arp_gate = 50u;
    s->seq_swing = 0u;
    s->lfo_cfg = 0u;
    s->lfo_cutoff_depth = 0u;
    s->lfo_amp_depth = 0u;
    s->vco_wave_mask = 0u;
    s->vco_mute_mask = 0u;
    s->vco_oct_packed = (int8_t)0x15;
    s->vel_cfg = (uint8_t)(12u | 0x10u | 0x40u);
    s->ext_status &= ~REWORKD_EXT_VEL_EN_BIT;
    reworkd_ext_set_drift(s, 0u);

    reworkd_glob_apply_bits(reworkd_plat_glob_read_flags());
    reworkd_mk2_flush_voices(s);
    reworkd_plat_set_vco_waves(0u);
}

REWORKD_MK2_SEC uint8_t reworkd_mem_unpack_slot(const uint8_t *slot_256b) {
    if (slot_256b != NULL && reworkd_mem_unpack_bytes(slot_256b + 0xE0u) != 0u) {
        return 1u;
    }
    reworkd_mem_apply_glob_defaults();
    return 0u;
}

REWORKD_MK2_SEC void reworkd_c_mem_save_hook(void *dst, const void *src, uint32_t len) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (len == REWORKD_PATTERN_SIZE_BYTES && s->magic == REWORKD_SRAM_MAGIC && src != NULL) {
        uint8_t *src_mut = (uint8_t *)(uintptr_t)src;
        reworkd_mem_pack_bytes(src_mut + 0xE0u);
    }
    reworkd_plat_copy_raw(dst, src, len);
}

REWORKD_MK2_SEC void reworkd_c_mem_load_hook(void *dst, const void *src, uint32_t len) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_plat_copy_raw(dst, src, len);
    if (len == REWORKD_PATTERN_SIZE_BYTES && s->magic == REWORKD_SRAM_MAGIC) {
        (void)reworkd_mem_unpack_slot((const uint8_t *)dst);
    }
}

/* ------------------------------------------------------------------------- */
/* 16-Pad LED Bitmask, Formatting & Tap-to-Cycle Logic                       */
/* ------------------------------------------------------------------------- */

static REWORKD_MK2_SEC uint8_t reworkd_mk2_pad_eval(uint8_t pad_0_15, uint8_t *out_led) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    const uint8_t *raw = (const uint8_t *)s;
    const mk2_pad_desc_t *d = &reworkd_mk2_pads[pad_0_15];
    uint8_t kind = (uint8_t)(d->kind_shift >> 4u);
    uint8_t shift = (uint8_t)(d->kind_shift & 0x0Fu);
    uint8_t val = raw[d->off];
    uint8_t idx = 0u;
    uint8_t led = 0u;

    switch (kind) {
        case MK2_KIND_BIT_TOGGLE:
            idx = ((val & d->mask) != 0u) ? 1u : 0u;
            led = idx;
            break;

        case MK2_KIND_FIELD:
        case MK2_KIND_VOICE_MODE:
            idx = (uint8_t)((val & d->mask) >> shift);
            if (idx >= d->count) {
                idx = 0u;
            }
            led = (idx != d->def_val) ? 1u : 0u;
            break;

        case MK2_KIND_PRESET: {
            const uint8_t *p = &reworkd_mk2_presets[d->mask];
            uint8_t i;
            idx = (uint8_t)(d->count - 1u);
            for (i = 0u; i + 1u < d->count; ++i) {
                uint8_t mid = (uint8_t)(((uint16_t)p[i] + (uint16_t)p[i + 1u]) >> 1u);
                if (val <= mid) {
                    idx = i;
                    break;
                }
            }
            led = (val != d->def_val) ? 1u : 0u;
            break;
        }

        case MK2_KIND_DRIFT: {
            uint8_t dr = reworkd_ext_get_drift(s);
            if ((s->lfo_cfg & REWORKD_LFO_DRIFT_EN_BIT) == 0u || dr == 0u) {
                idx = 0u;
            } else {
                led = 1u;
                idx = (dr <= 44u) ? 1u : ((dr <= 88u) ? 2u : 3u);
            }
            break;
        }

        case MK2_KIND_RESERVED:
        default:
            idx = 0u;
            led = 0u;
            break;
    }

    if (out_led != NULL) {
        *out_led = led;
    }
    return idx;
}

REWORKD_MK2_SEC __attribute__((noinline)) uint16_t reworkd_mk2_led_mask(void) {
    uint16_t mask = 0u;
    uint8_t k;
    for (k = 0u; k < 16u; ++k) {
        uint8_t led = 0u;
        (void)reworkd_mk2_pad_eval(k, &led);
        if (led != 0u) {
            mask |= (uint16_t)(1u << k);
        }
    }
    return mask;
}

REWORKD_MK2_SEC __attribute__((noinline)) const char *reworkd_mk2_format_pad_val(uint8_t pad_0_15) {
    uint8_t idx;
    if (pad_0_15 >= 16u) {
        pad_0_15 = 15u;
    }
    idx = reworkd_mk2_pad_eval(pad_0_15, NULL);
    return reworkd_mk2_strs[reworkd_mk2_pads[pad_0_15].str_base + idx];
}

static REWORKD_MK2_SEC void reworkd_mk2_cycle_pad(uint8_t pad_0_15) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t *raw = (uint8_t *)s;
    const mk2_pad_desc_t *d;

    uint8_t kind;
    uint8_t shift;

    if (pad_0_15 >= 16u) {
        return;
    }
    d = &reworkd_mk2_pads[pad_0_15];
    kind = (uint8_t)(d->kind_shift >> 4u);
    shift = (uint8_t)(d->kind_shift & 0x0Fu);

    switch (kind) {
        case MK2_KIND_BIT_TOGGLE:
            raw[d->off] ^= d->mask;
            if (pad_0_15 == 0u) {
                if ((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u) {
                    reworkd_arp_flush();
                } else {
                    reworkd_arp_set_state((s->arp_count > 0u)
                                          ? (uint8_t)VB_ARP_STATE_GATE_ON
                                          : (uint8_t)VB_ARP_STATE_IDLE);
                }
            } else if (pad_0_15 == 4u &&
                       (s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u &&
                       (reworkd_ext_get_held(s) == 0u ||
                        (s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u)) {
                reworkd_arp_flush();
            }
            break;

        case MK2_KIND_FIELD: {
            uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);
            if (idx >= d->count) {
                idx = 0u;
            }
            raw[d->off] = (uint8_t)((raw[d->off] & (uint8_t)(~d->mask)) |
                                    ((uint8_t)(idx << shift) & d->mask));
            break;
        }

        case MK2_KIND_VOICE_MODE: {
            uint8_t next_mode = (uint8_t)((s->voice_mode + 1u) % 7u);
            reworkd_plat_all_notes_off();
            s->vco_notes[0] = REWORKD_NOTE_NONE;
            s->vco_notes[1] = REWORKD_NOTE_NONE;
            s->vco_notes[2] = REWORKD_NOTE_NONE;
            reworkd_voice_set_mode(reworkd_mk2_voice_cc[next_mode]);
            break;
        }

        case MK2_KIND_PRESET:
        case MK2_KIND_DRIFT: {
            const uint8_t *p = &reworkd_mk2_presets[d->mask];
            uint8_t cur = (kind == MK2_KIND_DRIFT)
                          ? (((s->lfo_cfg & REWORKD_LFO_DRIFT_EN_BIT) != 0u)
                             ? reworkd_ext_get_drift(s) : 0u)
                          : raw[d->off];
            uint8_t next = p[0];
            uint8_t i;
            for (i = 0u; i < d->count; ++i) {
                if (cur < p[i]) {
                    next = p[i];
                    break;
                }
            }
            if (kind == MK2_KIND_DRIFT) {
                s->lfo_cfg = (next > 0u)
                             ? (uint8_t)(s->lfo_cfg | REWORKD_LFO_DRIFT_EN_BIT)
                             : (uint8_t)(s->lfo_cfg & (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT));
                reworkd_ext_set_drift(s, next);
            } else {
                raw[d->off] = next;
            }
            break;
        }

        case MK2_KIND_RESERVED:
        default:
            break;
    }
}

/* ------------------------------------------------------------------------- */
/* Live Mk2 Menu State Machine (Double-Tap FUNC, Hold-to-Peek, 4-Button UI)  */
/* ------------------------------------------------------------------------- */

static REWORKD_MK2_SEC void reworkd_mk2_show(const char *msg4) {
    reworkd_plat_set_step_leds(reworkd_mk2_led_mask());
    reworkd_plat_display_7seg4(msg4);
}

static REWORKD_MK2_SEC void reworkd_mk2_exit(uint16_t touch_mask) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    s->mk2_flags &= (uint8_t)(~(REWORKD_MK2_MENU_OPEN |
                                REWORKD_MK2_PAD_PEEKED |
                                REWORKD_MK2_FUNC_ARMED |
                                REWORKD_MK2_FUNC_COMBO |
                                REWORKD_MK2_FUNC_HELD));
    s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
    reworkd_plat_set_func_led_blink(0u);
    reworkd_plat_restore_panel_leds();
    if (touch_mask != 0u) {
        s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
    }
}

static REWORKD_MK2_SEC void reworkd_mk2_exit_msg(uint16_t touch_mask, const char *msg4) {
    reworkd_plat_display_7seg4(msg4);
    reworkd_mk2_exit(touch_mask);
}

REWORKD_MK2_SEC uint8_t reworkd_mk2_is_open(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    return (s->magic == REWORKD_SRAM_MAGIC &&
            (s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) ? 1u : 0u;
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
    } else if (s->mk2_held_pad < 16u &&
               (s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u &&
               (uint8_t)(now - s->mk2_hold_t4ms) >= REWORKD_MK2_PEEK_HOLD_4MS) {
        s->mk2_flags |= REWORKD_MK2_PAD_PEEKED;
        reworkd_plat_display_7seg4(reworkd_mk2_format_pad_val(s->mk2_held_pad));
    }
}

REWORKD_MK2_SEC uint8_t reworkd_mk2_handle_touch(uint16_t touch_mask, uint16_t prev_mask) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t now = reworkd_plat_now_4ms();

    if (s->mk2_held_pad == REWORKD_MK2_PAD_NONE) {
        if (prev_mask == 0u &&
            touch_mask != 0u &&
            (touch_mask & (uint16_t)(touch_mask - 1u)) == 0u) {
            uint8_t k = 0u;
            uint16_t m = touch_mask;
            while ((m & 1u) == 0u) {
                m >>= 1u;
                ++k;
            }
            s->mk2_held_pad = k;
            s->mk2_flags &= (uint8_t)(~REWORKD_MK2_PAD_PEEKED);
            s->mk2_hold_t4ms = now;
        }
    } else if (s->mk2_held_pad < 16u &&
               (touch_mask & (uint16_t)(1u << s->mk2_held_pad)) == 0u) {
        if ((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u) {
            reworkd_mk2_cycle_pad(s->mk2_held_pad);
            reworkd_mk2_show(reworkd_mk2_format_pad_val(s->mk2_held_pad));
        }
        s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
        s->mk2_flags &= (uint8_t)(~REWORKD_MK2_PAD_PEEKED);
    }

    return 1u;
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
            return 1u;
        }

        switch (btn_idx) {
            case 3u: {
                uint8_t slot = reworkd_plat_get_active_mem_slot();
                uint8_t *active_pat = reworkd_plat_get_active_pat_ptr();
                char msg[5];

                reworkd_mem_pack_bytes(active_pat + 0xE0u);
                reworkd_plat_copy_256b(reworkd_plat_get_ram_bank_slot_ptr(slot), active_pat);
                reworkd_request_flash_save();
                reworkd_service_deferred_flash();

                msg[0] = 'S';
                msg[1] = ' ';
                msg[2] = 'M';
                msg[3] = (char)('1' + (slot & 0x07u));
                msg[4] = '\0';
                reworkd_mk2_exit_msg(touch_mask, msg);
                break;
            }

            case 0u: {
                uint8_t slot = reworkd_plat_get_active_mem_slot();
                (void)reworkd_mem_unpack_slot(reworkd_plat_get_ram_bank_slot_ptr(slot));
                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
                s->mk2_flags &= (uint8_t)(~REWORKD_MK2_PAD_PEEKED);
                reworkd_mk2_show("rLd ");
                break;
            }

            case 2u:
                reworkd_mk2_exit_msg(touch_mask, "LIVE");
                break;

            case 7u:
                (void)reworkd_mem_unpack_bytes(s->mk2_undo_snap);
                reworkd_mk2_exit_msg(touch_mask, "Undo");
                s->mk2_flags |= REWORKD_MK2_SWALLOW_FUNC_REL;
                break;

            default:
                break;
        }
        return 1u;
    }

    if (ui_mode != 0x00u || btn_idx != 7u) {
        if (ui_mode != 0x00u) {
            s->mk2_flags &= (uint8_t)(~(REWORKD_MK2_FUNC_ARMED |
                                        REWORKD_MK2_FUNC_COMBO |
                                        REWORKD_MK2_FUNC_HELD));
        } else if (pressed != 0u) {
            if ((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u) {
                s->mk2_flags |= REWORKD_MK2_FUNC_COMBO;
            }
            s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);
        }
        return 0u;
    }

    if (pressed != 0u) {
        if ((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u &&
            (uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) {
            s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);
            s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
            s->mk2_hold_t4ms = now;
            reworkd_mem_pack_bytes(s->mk2_undo_snap);

            reworkd_ui_release_active_touch(s, touch_mask);
            if (touch_mask != 0u) {
                s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
            }

            reworkd_plat_set_func_led_blink(1u);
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

    s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_HELD);
    if ((s->mk2_flags & REWORKD_MK2_FUNC_COMBO) == 0u &&
        (uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) {
        s->mk2_flags |= REWORKD_MK2_FUNC_ARMED;
        s->mk2_func_t4ms = now;
    } else {
        s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);
    }
    return 0u;
}

/* ------------------------------------------------------------------------- */
/* C11 Shared UI Entry Points                                                */
/* ------------------------------------------------------------------------- */

REWORKD_MK2_SEC void reworkd_ui_on_main_tick(void) {
    reworkd_mk2_menu_tick();
    reworkd_service_deferred_flash();
}

REWORKD_MK2_SEC uint8_t reworkd_ui_on_touch_event(uint16_t touch_mask, uint8_t extra) {
    reworkd_sram_t *s = reworkd_sram_ptr();

    if (s->magic == REWORKD_SRAM_MAGIC) {
        uint16_t prev_mask = reworkd_plat_get_touch_shadow();
        uint8_t ui_mode;

        if ((s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u) {
            reworkd_plat_set_touch_shadow(touch_mask);
            (void)reworkd_mk2_handle_touch(touch_mask, prev_mask);
            return 1u;
        }

        if (touch_mask != 0u) {
            if ((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u) {
                s->mk2_flags |= REWORKD_MK2_FUNC_COMBO;
            }
            s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);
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
            (s->voice_mode != (uint8_t)VB_VOICE_UNISON &&
             s->voice_mode != (uint8_t)VB_VOICE_MULTI_3CH)) {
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

REWORKD_MK2_SEC uint8_t reworkd_ui_on_button_event(uint32_t btn_idx, uint32_t pressed) {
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
        if ((btn_idx == 2u && reworkd_plat_is_playing() == 0u) ||
            (btn_idx == 3u && reworkd_plat_is_rec_armed() == 0u)) {
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
            if (btn_idx == 2u && (s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                reworkd_arp_flush();
            }
        }
    }

    return 0u;
}
