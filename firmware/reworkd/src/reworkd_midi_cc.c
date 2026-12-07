#include <stddef.h>
#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"
#include "volca_bass_hal/vb_hal_midi.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_MIDI_SEC
#define REWORKD_RO_SEC
#else
#define REWORKD_MIDI_SEC
#define REWORKD_RO_SEC
#endif

typedef struct reworkd_cc_byte_map {
    uint8_t cc;
    uint8_t off;
} reworkd_cc_byte_map_t;

enum {
    CC_BF_BOOL = 0,
    CC_BF_Q5,
    CC_BF_Q6,
    CC_BF_Q6_DIV,
    CC_BF_OCT,
    CC_BF_Q4_VEL
};

typedef struct reworkd_cc_bf_map {
    uint8_t cc;
    uint8_t off;
    uint8_t mask;
    uint8_t shift;
    uint8_t kind;
} reworkd_cc_bf_map_t;

REWORKD_RO_SEC static const reworkd_cc_byte_map_t reworkd_cc_direct_bytes[14] = {
    { REWORKD_CC_MOD_WHEEL,          (uint8_t)offsetof(reworkd_sram_t, mod_wheel) },
    { REWORKD_CC_SEQ_SWING,          (uint8_t)offsetof(reworkd_sram_t, seq_swing) },
    { REWORKD_CC_ARP_SWING,          (uint8_t)offsetof(reworkd_sram_t, seq_swing) },
    { REWORKD_CC_LFO2_CUTOFF_DEPTH,  (uint8_t)offsetof(reworkd_sram_t, lfo_cutoff_depth) },
    { REWORKD_CC_LFO2_AMP_DEPTH,     (uint8_t)offsetof(reworkd_sram_t, lfo_amp_depth) },
    { REWORKD_CC_FILTER_RESO_ACCENT, (uint8_t)offsetof(reworkd_sram_t, reso_cc71) },
    { REWORKD_CC_VCA_RELEASE,        (uint8_t)(offsetof(reworkd_sram_t, vca_adsr) + 3u) },
    { REWORKD_CC_VCA_ATTACK,         (uint8_t)(offsetof(reworkd_sram_t, vca_adsr) + 0u) },
    { REWORKD_CC_FILTER_CUTOFF,      (uint8_t)offsetof(reworkd_sram_t, cutoff_cc74) },
    { REWORKD_CC_VCA_DECAY,          (uint8_t)(offsetof(reworkd_sram_t, vca_adsr) + 1u) },
    { REWORKD_CC_VCF_DECAY,          (uint8_t)(offsetof(reworkd_sram_t, vcf_adsr) + 1u) },
    { REWORKD_CC_VCF_SUSTAIN,        (uint8_t)(offsetof(reworkd_sram_t, vcf_adsr) + 2u) },
    { REWORKD_CC_VCF_RELEASE,        (uint8_t)(offsetof(reworkd_sram_t, vcf_adsr) + 3u) },
    { REWORKD_CC_VCA_SUSTAIN,        (uint8_t)(offsetof(reworkd_sram_t, vca_adsr) + 2u) }
};

REWORKD_RO_SEC static const reworkd_cc_bf_map_t reworkd_cc_bitfields[9] = {
    { REWORKD_CC_LFO2_WAVE,     (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_WAVE_MASK,      0u, CC_BF_Q5 },
    { REWORKD_CC_ARP_MODE,      (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_MODE_MASK,  REWORKD_ARP_CFG_MODE_SHIFT, CC_BF_Q5 },
    { REWORKD_CC_LFO2_SYNC_DIV, (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_SYNC_MASK,      REWORKD_LFO_SYNC_SHIFT,     CC_BF_Q6 },
    { REWORKD_CC_ARP_DIV,       (uint8_t)offsetof(reworkd_sram_t, arp_div), REWORKD_ARP_DIV_MASK,       0u, CC_BF_Q6_DIV },
    { REWORKD_CC_ARP_OCTAVES,   (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_OCT_MASK,   REWORKD_ARP_CFG_OCT_SHIFT,  CC_BF_OCT },
    { REWORKD_CC_ENV_TOPOLOGY,  (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_DUAL_ENV_BIT,   6u, CC_BF_BOOL },
    { REWORKD_CC_ARP_TX_ECHO,   (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_TX_ECHO,    7u, CC_BF_BOOL },
    { REWORKD_CC_VEL_TO_CUTOFF, (uint8_t)offsetof(reworkd_sram_t, vel_cfg), 0x30u,                      4u, CC_BF_Q4_VEL },
    { REWORKD_CC_VEL_TO_AMP,    (uint8_t)offsetof(reworkd_sram_t, vel_cfg), 0xC0u,                      6u, CC_BF_Q4_VEL }
};

REWORKD_MIDI_SEC uint8_t reworkd_midi_clamp7(int32_t val) {
    return vb_midi_clamp7(val);
}

REWORKD_MIDI_SEC uint8_t reworkd_midi_is_stock_cc(uint8_t cc) {
    if (cc == REWORKD_CC_STOCK_SLIDE_TIME || cc == REWORKD_CC_STOCK_EXPRESSION) {
        return 1u;
    }
    if (cc >= REWORKD_CC_STOCK_OCTAVE && cc <= REWORKD_CC_STOCK_GATE_TIME) {
        return 1u;
    }
    if (cc >= REWORKD_CC_ALL_NOTES_OFF && cc <= REWORKD_CC_POLY_ON) {
        return 1u;
    }
    return 0u;
}

static REWORKD_MIDI_SEC __attribute__((noinline)) uint8_t reworkd_quantize_thresh(uint8_t val, const uint8_t *t, uint8_t n) {
    uint8_t i;
    for (i = 0u; i < n; ++i) {
        if (val <= t[i]) {
            return i;
        }
    }
    return n;
}

static REWORKD_MIDI_SEC uint8_t reworkd_quantize_5way(uint8_t val) {
    REWORKD_RO_SEC static const uint8_t t[4] = { 25u, 51u, 76u, 101u };
    return reworkd_quantize_thresh(val, t, 4u);
}

static REWORKD_MIDI_SEC uint8_t reworkd_quantize_6way(uint8_t val) {
    REWORKD_RO_SEC static const uint8_t t[5] = { 20u, 42u, 63u, 84u, 106u };
    return reworkd_quantize_thresh(val, t, 5u);
}

static REWORKD_MIDI_SEC void reworkd_set_vco_wave_bit(reworkd_sram_t *s, uint8_t vco_idx, uint8_t val) {
    uint8_t bit = (uint8_t)(1u << (vco_idx & 0x03u));
    if (val >= 64u) {
        s->vco_wave_mask |= bit;
    } else {
        s->vco_wave_mask &= (uint8_t)(~bit);
    }
    s->vco_wave_mask |= 0x08u;
    reworkd_plat_set_vco_waves((uint8_t)(s->vco_wave_mask & 0x07u));
}

static REWORKD_MIDI_SEC void reworkd_set_vco_mute_bit(reworkd_sram_t *s, uint8_t vco_idx, uint8_t val) {
    uint8_t bit = (uint8_t)(1u << (vco_idx & 0x03u));
    if (val >= 64u) {
        s->vco_mute_mask |= bit;
        s->vco_notes[vco_idx] = REWORKD_NOTE_NONE;
        reworkd_plat_eg_note_off(bit);
    } else {
        s->vco_mute_mask &= (uint8_t)(~bit);
    }
}

REWORKD_MIDI_SEC void reworkd_midi_cc_dispatch(uint8_t rx_ch, uint8_t cc, uint8_t val) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t base_ch = reworkd_plat_get_base_channel();
    uint8_t v = reworkd_midi_clamp7((int32_t)val);

    reworkd_init_lazy();

    /* Channel Mode panic/all-notes-off honored on base_ch and Multi-3Ch slave channels */
    if (cc >= REWORKD_CC_ALL_NOTES_OFF && cc <= REWORKD_CC_POLY_ON) {
        uint8_t ch_off = (uint8_t)((rx_ch + 16u - base_ch) % 16u);
        if (rx_ch == base_ch || (s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH && ch_off < 3u)) {
panic_off:
            reworkd_arp_flush();
            reworkd_plat_all_notes_off();
            s->vco_notes[0] = REWORKD_NOTE_NONE;
            s->vco_notes[1] = REWORKD_NOTE_NONE;
            s->vco_notes[2] = REWORKD_NOTE_NONE;
        }
        return;
    }

    if (rx_ch != base_ch) {
        return;
    }

    if (cc >= REWORKD_CC_VCO1_WAVE && cc <= REWORKD_CC_VCO3_WAVE) {
        reworkd_set_vco_wave_bit(s, (uint8_t)(cc - REWORKD_CC_VCO1_WAVE), v);
        return;
    }
    if (cc >= REWORKD_CC_VCO1_MUTE && cc <= REWORKD_CC_VCO3_MUTE) {
        reworkd_set_vco_mute_bit(s, (uint8_t)(cc - REWORKD_CC_VCO1_MUTE), v);
        return;
    }
    if (cc >= REWORKD_CC_VCO1_OCT && cc <= REWORKD_CC_VCO3_OCT) {
        reworkd_voice_set_vco_oct((uint8_t)(cc - REWORKD_CC_VCO1_OCT), v);
        return;
    }

    {
        uint8_t i;
        for (i = 0u; i < 14u; ++i) {
            if (reworkd_cc_direct_bytes[i].cc == cc) {
                ((uint8_t *)s)[reworkd_cc_direct_bytes[i].off] = v;
                return;
            }
        }
        for (i = 0u; i < 9u; ++i) {
            if (reworkd_cc_bitfields[i].cc == cc) {
                const reworkd_cc_bf_map_t *b = &reworkd_cc_bitfields[i];
                uint8_t q = 0u;
                uint8_t *dst = &((uint8_t *)s)[b->off];
                if (b->kind == CC_BF_Q5) {
                    q = reworkd_quantize_5way(v);
                } else if (b->kind == CC_BF_Q6) {
                    q = reworkd_quantize_6way(v);
                } else if (b->kind == CC_BF_Q6_DIV) {
                    q = (v <= 21u) ? 0u : reworkd_quantize_6way(v);
                } else if (b->kind == CC_BF_OCT) {
                    q = (uint8_t)((v >> 5u) & 0x03u);
                } else if (b->kind == CC_BF_BOOL) {
                    q = (v >= 64u) ? 1u : 0u;
                } else {
                    q = (v == 0u) ? 0u : (uint8_t)((v + 42u) / 43u);
                    if (q > 3u) {
                        q = 3u;
                    }
                }
                *dst = (uint8_t)((*dst & (uint8_t)(~b->mask)) | ((uint8_t)(q << b->shift) & b->mask));
                return;
            }
        }
    }

    if (cc >= REWORKD_CC_ACTIVE_STEP_LOW && cc <= REWORKD_CC_ACTIVE_STEP_HIGH) {
        uint8_t sh = (uint8_t)((cc - REWORKD_CC_ACTIVE_STEP_LOW) * 7u);
        uint16_t clr = (cc == REWORKD_CC_ACTIVE_STEP_HIGH) ? 0xC000u : (uint16_t)(0x007Fu << sh);
        uint16_t val_m = (uint16_t)(((uint16_t)(v & ((cc == REWORKD_CC_ACTIVE_STEP_HIGH) ? 0x03u : 0x7Fu))) << sh);
        reworkd_plat_set_active_step_mask(clr, val_m);
        return;
    }

    if (cc == REWORKD_CC_MASTER_LEVEL) {
        reworkd_ext_set_level(s, v);
    } else if (cc == REWORKD_CC_VOICE_MODE) {
        reworkd_voice_set_mode(v);
    } else if (cc == REWORKD_CC_CHORD_TYPE) {
        reworkd_voice_set_chord_type(v);
    } else if (cc == REWORKD_CC_ANALOG_DRIFT) {
        reworkd_ext_set_drift(s, v);
        s->lfo_cfg = (v > 0u)
                     ? (uint8_t)(s->lfo_cfg | REWORKD_LFO_DRIFT_EN_BIT)
                     : (uint8_t)(s->lfo_cfg & (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT));
    } else if (cc == REWORKD_CC_VEL_ACCENT_THRESH) {
        uint8_t q = (v >= 127u) ? 15u : ((v >= 120u) ? 14u : (uint8_t)(v >> 3u));
        s->vel_cfg = (uint8_t)((s->vel_cfg & 0xF0u) | q);
    } else if (cc == REWORKD_CC_SEQ_VEL_DEFAULT) {
        s->seq_vel_default = (v == 0u) ? 1u : v;
    } else if (cc == REWORKD_CC_ARP_ENABLE) {
        if (v >= 64u) {
            s->arp_cfg |= REWORKD_ARP_CFG_ENABLE;
            if (reworkd_arp_get_state() == (uint8_t)VB_ARP_STATE_DISABLED) {
                reworkd_arp_set_state((s->arp_count > 0u)
                                      ? (uint8_t)VB_ARP_STATE_GATE_ON
                                      : (uint8_t)VB_ARP_STATE_IDLE);
            }
        } else {
            s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_ENABLE);
            reworkd_arp_flush();
        }
    } else if (cc == REWORKD_CC_ARP_LATCH) {
        if (v >= 64u) {
            s->arp_cfg |= REWORKD_ARP_CFG_LATCH;
        } else {
            s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_LATCH);
            if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                reworkd_arp_flush();
            }
        }
    } else if (cc == REWORKD_CC_ARP_GATE) {
        s->arp_gate = (uint8_t)(5u + (((uint32_t)v * 95u) / 127u));
    } else if (cc == REWORKD_CC_STEP_VEL_IDX) {
        s->step_edit_idx = (v > 15u) ? 15u : v;
    } else if (cc == REWORKD_CC_STEP_VEL_VAL) {
        reworkd_plat_write_step_vel((uint8_t)(s->step_edit_idx & 0x0Fu),
                                    (v == 0u) ? 1u : v);
    } else if (cc == REWORKD_CC_FLASH_SAVE_REQ && v == 127u) {
        reworkd_request_flash_save();
    } else if (cc == REWORKD_CC_ARP_FLUSH_PANIC && v == 127u) {
        goto panic_off;
    }
}

REWORKD_MIDI_SEC void reworkd_program_change(uint8_t pc) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t clamped = reworkd_midi_clamp7((int32_t)pc);

    reworkd_init_lazy();

    if (clamped <= REWORKD_PC_FACTORY_MAX) {
        reworkd_ext_set_program(s, clamped);
        reworkd_plat_load_pattern(clamped);
        if (clamped <= REWORKD_PC_RAM_MAX) {
            (void)reworkd_mem_unpack_slot(reworkd_plat_get_active_pat_ptr());
        } else {
            reworkd_mem_apply_glob_defaults();
        }
    }
    /* 16..127: deterministic no-op */
}

REWORKD_MIDI_SEC uint32_t reworkd_midi_rx_ext(uint32_t rx_ch, uint32_t status_hi,
                                              uint32_t d1, uint32_t d2) {
    uint8_t base_ch = reworkd_plat_get_base_channel();
    reworkd_sram_t *s = reworkd_sram_ptr();
    (void)d2;

    reworkd_init_lazy();

    if (status_hi == 0xC0u) {
        if ((uint8_t)rx_ch == base_ch) {
            reworkd_plat_reset_apo();
            reworkd_program_change((uint8_t)d1);
        }
        return 0u;
    }

    if (status_hi == 0xD0u) {
        if ((uint8_t)rx_ch == base_ch) {
            reworkd_plat_reset_apo();
            s->mod_wheel = reworkd_midi_clamp7((int32_t)d1);
        }
        return 0u;
    }

    if (status_hi == 0xE0u) {
        return 1u;
    }

    return 0u;
}
