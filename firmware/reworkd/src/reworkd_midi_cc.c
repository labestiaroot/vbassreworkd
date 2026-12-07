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

typedef struct reworkd_cc_bf_map {
    uint8_t cc;
    uint8_t off;
    uint8_t mask;
    uint8_t shift;
    uint8_t q_off;
} reworkd_cc_bf_map_t;

#define Q_OFF_Q5     0u
#define Q_OFF_Q6     5u
#define Q_OFF_Q6_DIV 11u
#define Q_OFF_Q4_VEL 17u
#define Q_OFF_OCT    21u
#define Q_OFF_BOOL   25u
#define Q_OFF_VMODE  27u
#define Q_OFF_CHORD  34u

REWORKD_RO_SEC static const uint8_t reworkd_cc_q_thresh[42] = {
    25u, 51u, 76u, 101u, 127u,       /* 0:  Q5 */
    20u, 42u, 63u, 84u, 106u, 127u,  /* 5:  Q6 */
    21u, 42u, 63u, 84u, 106u, 127u,  /* 11: Q6_DIV */
    0u, 43u, 86u, 127u,              /* 17: Q4_VEL */
    31u, 63u, 95u, 127u,             /* 21: OCT */
    63u, 127u,                       /* 25: BOOL */
    21u, 42u, 63u, 85u, 106u, 117u, 127u,          /* 27: VMODE */
    15u, 31u, 47u, 63u, 79u, 95u, 111u, 127u       /* 34: CHORD */
};

REWORKD_RO_SEC static const reworkd_cc_byte_map_t reworkd_cc_direct_bytes[16] = {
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
    { REWORKD_CC_VCA_SUSTAIN,        (uint8_t)(offsetof(reworkd_sram_t, vca_adsr) + 2u) },
    { REWORKD_CC_SEQ_VEL_DEFAULT,    (uint8_t)offsetof(reworkd_sram_t, seq_vel_default) },
    { REWORKD_CC_STEP_VEL_IDX,       (uint8_t)offsetof(reworkd_sram_t, step_edit_idx) }
};

REWORKD_RO_SEC static const reworkd_cc_bf_map_t reworkd_cc_bitfields[11] = {
    { REWORKD_CC_LFO2_WAVE,     (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_WAVE_MASK,      0u, Q_OFF_Q5 },
    { REWORKD_CC_ARP_MODE,      (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_MODE_MASK,  REWORKD_ARP_CFG_MODE_SHIFT, Q_OFF_Q5 },
    { REWORKD_CC_LFO2_SYNC_DIV, (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_SYNC_MASK,      REWORKD_LFO_SYNC_SHIFT,     Q_OFF_Q6 },
    { REWORKD_CC_ARP_DIV,       (uint8_t)offsetof(reworkd_sram_t, arp_div), REWORKD_ARP_DIV_MASK,       0u, Q_OFF_Q6_DIV },
    { REWORKD_CC_ARP_OCTAVES,   (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_OCT_MASK,   REWORKD_ARP_CFG_OCT_SHIFT,  Q_OFF_OCT },
    { REWORKD_CC_ENV_TOPOLOGY,  (uint8_t)offsetof(reworkd_sram_t, lfo_cfg), REWORKD_LFO_DUAL_ENV_BIT,   6u, Q_OFF_BOOL },
    { REWORKD_CC_ARP_TX_ECHO,   (uint8_t)offsetof(reworkd_sram_t, arp_cfg), REWORKD_ARP_CFG_TX_ECHO,    7u, Q_OFF_BOOL },
    { REWORKD_CC_VEL_TO_CUTOFF, (uint8_t)offsetof(reworkd_sram_t, vel_cfg), 0x30u,                      4u, Q_OFF_Q4_VEL },
    { REWORKD_CC_VEL_TO_AMP,    (uint8_t)offsetof(reworkd_sram_t, vel_cfg), 0xC0u,                      6u, Q_OFF_Q4_VEL },
    { REWORKD_CC_VOICE_MODE,    (uint8_t)offsetof(reworkd_sram_t, voice_mode),   0xFFu,                 0u, Q_OFF_VMODE },
    { REWORKD_CC_CHORD_TYPE,    (uint8_t)offsetof(reworkd_sram_t, voice_cursor), REWORKD_VC_CHORD_MASK, REWORKD_VC_CHORD_SHIFT, Q_OFF_CHORD }
};

REWORKD_MIDI_SEC uint8_t reworkd_midi_clamp7(int32_t val) {
    return vb_midi_clamp7(val);
}

REWORKD_MIDI_SEC uint8_t reworkd_midi_is_stock_cc(uint8_t cc) {
    return (cc == REWORKD_CC_STOCK_SLIDE_TIME ||
            cc == REWORKD_CC_STOCK_EXPRESSION ||
            (cc >= REWORKD_CC_STOCK_OCTAVE && cc <= REWORKD_CC_STOCK_GATE_TIME) ||
            (cc >= REWORKD_CC_ALL_NOTES_OFF && cc <= REWORKD_CC_POLY_ON)) ? 1u : 0u;
}

REWORKD_RO_SEC static const uint8_t reworkd_cc_special[9] = {
    REWORKD_CC_MASTER_LEVEL,
    REWORKD_CC_ANALOG_DRIFT,
    REWORKD_CC_VEL_ACCENT_THRESH,
    REWORKD_CC_ARP_ENABLE,
    REWORKD_CC_ARP_LATCH,
    REWORKD_CC_ARP_GATE,
    REWORKD_CC_STEP_VEL_VAL,
    REWORKD_CC_FLASH_SAVE_REQ,
    REWORKD_CC_ARP_FLUSH_PANIC
};

static REWORKD_MIDI_SEC REWORKD_NOINLINE void reworkd_cc_apply_base(reworkd_sram_t *s,
                                                                      uint8_t cc, uint8_t v) {
    uint8_t i;

    if (cc >= REWORKD_CC_VCO1_WAVE && cc <= REWORKD_CC_VCO3_WAVE) {
        uint8_t bit = (uint8_t)(1u << (cc - REWORKD_CC_VCO1_WAVE));
        s->vco_wave_mask = (uint8_t)((v >= 64u ? (s->vco_wave_mask | bit) : (s->vco_wave_mask & ~bit)) | 0x08u);
        reworkd_plat_set_vco_waves((uint8_t)(s->vco_wave_mask & 0x07u));
        return;
    }
    if (cc >= REWORKD_CC_VCO1_MUTE && cc <= REWORKD_CC_VCO3_MUTE) {
        uint8_t idx = (uint8_t)(cc - REWORKD_CC_VCO1_MUTE);
        uint8_t bit = (uint8_t)(1u << idx);
        if (v >= 64u) {
            s->vco_mute_mask |= bit;
            s->vco_notes[idx] = REWORKD_NOTE_NONE;
            reworkd_plat_eg_note_off(bit);
        } else {
            s->vco_mute_mask &= (uint8_t)(~bit);
        }
        return;
    }
    if (cc >= REWORKD_CC_VCO1_OCT && cc <= REWORKD_CC_VCO3_OCT) {
        reworkd_voice_set_vco_oct((uint8_t)(cc - REWORKD_CC_VCO1_OCT), v);
        return;
    }

    for (i = 0u; i < 16u; ++i) {
        if (reworkd_cc_direct_bytes[i].cc == cc) {
            uint8_t off = reworkd_cc_direct_bytes[i].off;
            if (cc == REWORKD_CC_SEQ_VEL_DEFAULT && v == 0u) {
                v = 1u;
            } else if (cc == REWORKD_CC_STEP_VEL_IDX && v > 15u) {
                v = 15u;
            }
            ((uint8_t *)s)[off] = v;
            return;
        }
    }
    for (i = 0u; i < 11u; ++i) {
        if (reworkd_cc_bitfields[i].cc == cc) {
            const reworkd_cc_bf_map_t *b = &reworkd_cc_bitfields[i];
            const uint8_t *t = &reworkd_cc_q_thresh[b->q_off];
            uint8_t q = 0u;
            uint8_t *dst = &((uint8_t *)s)[b->off];
            while (v > t[q]) {
                ++q;
            }
            *dst = (uint8_t)((*dst & (uint8_t)(~b->mask)) | ((uint8_t)(q << b->shift) & b->mask));
            return;
        }
    }

    if (cc >= REWORKD_CC_ACTIVE_STEP_LOW && cc <= REWORKD_CC_ACTIVE_STEP_HIGH) {
        uint8_t sh = (uint8_t)((cc - REWORKD_CC_ACTIVE_STEP_LOW) * 7u);
        reworkd_plat_set_active_step_mask((uint16_t)(0x007Fu << sh), (uint16_t)((uint16_t)v << sh));
        return;
    }

    for (i = 0u; i < 9u; ++i) {
        if (reworkd_cc_special[i] == cc) {
            switch (i) {
                case 0u:
                    reworkd_ext_set_level(s, v);
                    break;
                case 1u:
                    reworkd_ext_set_drift(s, v);
                    s->lfo_cfg = (v > 0u)
                                 ? (uint8_t)(s->lfo_cfg | REWORKD_LFO_DRIFT_EN_BIT)
                                 : (uint8_t)(s->lfo_cfg & (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT));
                    break;
                case 2u: {
                    uint8_t q = (uint8_t)(((uint8_t)(v - 120u) < 7u) ? 14u : (v >> 3u));
                    s->vel_cfg = (uint8_t)((s->vel_cfg & 0xF0u) | q);
                    break;
                }
                case 3u:
                    reworkd_arp_set_enable((v >= 64u) ? 1u : 0u);
                    break;
                case 4u:
                    if (v >= 64u) {
                        s->arp_cfg |= REWORKD_ARP_CFG_LATCH;
                    } else {
                        s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_LATCH);
                        if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                            reworkd_arp_flush();
                        }
                    }
                    break;
                case 5u:
                    s->arp_gate = (uint8_t)(5u + (((uint32_t)v * 95u) / 127u));
                    break;
                case 6u:
                    reworkd_plat_write_step_vel((uint8_t)(s->step_edit_idx & 0x0Fu),
                                                (v == 0u) ? 1u : v);
                    break;
                case 7u:
                    if (v == 127u) {
                        reworkd_request_flash_save();
                    }
                    break;
                case 8u:
                    if (v == 127u) {
                        reworkd_voice_flush_all();
                    }
                    break;
                default:
                    break;
            }
            return;
        }
    }
}

REWORKD_MIDI_SEC REWORKD_USED void reworkd_midi_cc_dispatch(uint8_t rx_ch, uint8_t cc, uint8_t val) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t base_ch = reworkd_plat_get_base_channel();
    uint8_t v = (val > 127u) ? 127u : val;

    reworkd_init_lazy();

    /* Channel Mode panic/all-notes-off honored on base_ch and Multi-3Ch slave channels */
    if (cc >= REWORKD_CC_ALL_NOTES_OFF && cc <= REWORKD_CC_POLY_ON) {
        uint8_t ch_off = (uint8_t)((rx_ch - base_ch) & 0x0Fu);
        if (rx_ch == base_ch || (s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH && ch_off < 3u)) {
            reworkd_voice_flush_all();
        }
        return;
    }

    if (rx_ch == base_ch) {
        reworkd_cc_apply_base(s, cc, v);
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

REWORKD_MIDI_SEC REWORKD_USED uint32_t reworkd_midi_rx_ext(uint32_t rx_ch, uint32_t status_hi,
                                                           uint32_t d1, uint32_t d2) {
    uint8_t base_ch = reworkd_plat_get_base_channel();
    reworkd_sram_t *s = reworkd_sram_ptr();
    (void)d2;

    reworkd_init_lazy();

    if (status_hi == 0xE0u) {
        return 1u;
    }
    if ((uint8_t)rx_ch == base_ch && (status_hi == 0xC0u || status_hi == 0xD0u)) {
        reworkd_plat_reset_apo();
        if (status_hi == 0xC0u) {
            reworkd_program_change((uint8_t)d1);
        } else {
            s->mod_wheel = reworkd_midi_clamp7((int32_t)d1);
        }
    }
    return 0u;
}
