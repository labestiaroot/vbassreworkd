#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"
#include "volca_bass_hal/vb_hal_midi.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_MIDI_SEC __attribute__((section(".reworkd.midi_voice_arp")))
#else
#define REWORKD_MIDI_SEC
#endif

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

static REWORKD_MIDI_SEC uint8_t reworkd_quantize_5way(uint8_t val) {
    if (val <= 25u) {
        return 0u;
    }
    if (val <= 51u) {
        return 1u;
    }
    if (val <= 76u) {
        return 2u;
    }
    if (val <= 101u) {
        return 3u;
    }
    return 4u;
}

static REWORKD_MIDI_SEC uint8_t reworkd_quantize_6way(uint8_t val) {
    if (val <= 20u) {
        return 0u;
    }
    if (val <= 42u) {
        return 1u;
    }
    if (val <= 63u) {
        return 2u;
    }
    if (val <= 84u) {
        return 3u;
    }
    if (val <= 106u) {
        return 4u;
    }
    return 5u;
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

    switch (cc) {
        case REWORKD_CC_MOD_WHEEL:
            s->mod_wheel = v;
            break;

        case REWORKD_CC_MASTER_LEVEL:
            reworkd_ext_set_level(s, v);
            break;

        case REWORKD_CC_VOICE_MODE:
            reworkd_voice_set_mode(v);
            break;

        case REWORKD_CC_CHORD_TYPE:
            reworkd_voice_set_chord_type(v);
            break;

        case REWORKD_CC_ANALOG_DRIFT:
            reworkd_ext_set_drift(s, v);
            if (v > 0u) {
                s->lfo_cfg |= REWORKD_LFO_DRIFT_EN_BIT;
            } else {
                s->lfo_cfg &= (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT);
            }
            break;

        case REWORKD_CC_VCO1_WAVE:
        case REWORKD_CC_VCO2_WAVE:
        case REWORKD_CC_VCO3_WAVE:
            reworkd_set_vco_wave_bit(s, (uint8_t)(cc - REWORKD_CC_VCO1_WAVE), v);
            break;

        case REWORKD_CC_VCO1_MUTE:
        case REWORKD_CC_VCO2_MUTE:
        case REWORKD_CC_VCO3_MUTE:
            reworkd_set_vco_mute_bit(s, (uint8_t)(cc - REWORKD_CC_VCO1_MUTE), v);
            break;

        case REWORKD_CC_SEQ_SWING:
        case REWORKD_CC_ARP_SWING:
            s->seq_swing = v;
            break;

        case REWORKD_CC_VEL_ACCENT_THRESH: {
            uint8_t q = (v >= 127u) ? 15u : (uint8_t)(v / 8u);
            if (q > 14u && v < 127u) {
                q = 14u;
            }
            s->vel_cfg = (uint8_t)((s->vel_cfg & 0xF0u) | (q & 0x0Fu));
            break;
        }

        case REWORKD_CC_VEL_TO_CUTOFF: {
            uint8_t q = (v == 0u) ? 0u : (uint8_t)((v + 42u) / 43u);
            if (q > 3u) {
                q = 3u;
            }
            s->vel_cfg = (uint8_t)((s->vel_cfg & 0xCFu) | ((q & 0x03u) << 4u));
            break;
        }

        case REWORKD_CC_VEL_TO_AMP: {
            uint8_t q = (v == 0u) ? 0u : (uint8_t)((v + 42u) / 43u);
            if (q > 3u) {
                q = 3u;
            }
            s->vel_cfg = (uint8_t)((s->vel_cfg & 0x3Fu) | ((q & 0x03u) << 6u));
            break;
        }

        case REWORKD_CC_LFO2_WAVE: {
            uint8_t w = reworkd_quantize_5way(v);
            s->lfo_cfg = (uint8_t)((s->lfo_cfg & (uint8_t)(~REWORKD_LFO_WAVE_MASK)) | w);
            break;
        }

        case REWORKD_CC_LFO2_SYNC_DIV: {
            uint8_t d = reworkd_quantize_6way(v);
            s->lfo_cfg = (uint8_t)((s->lfo_cfg & (uint8_t)(~REWORKD_LFO_SYNC_MASK)) |
                                   ((d << REWORKD_LFO_SYNC_SHIFT) & REWORKD_LFO_SYNC_MASK));
            break;
        }

        case REWORKD_CC_LFO2_CUTOFF_DEPTH:
            s->lfo_cutoff_depth = v;
            break;

        case REWORKD_CC_LFO2_AMP_DEPTH:
            s->lfo_amp_depth = v;
            break;

        case REWORKD_CC_SEQ_VEL_DEFAULT:
            s->seq_vel_default = (v == 0u) ? 1u : v;
            break;

        case REWORKD_CC_ENV_TOPOLOGY:
            if (v >= 64u) {
                s->lfo_cfg |= REWORKD_LFO_DUAL_ENV_BIT;
            } else {
                s->lfo_cfg &= (uint8_t)(~REWORKD_LFO_DUAL_ENV_BIT);
            }
            break;

        case REWORKD_CC_FILTER_RESO_ACCENT:
            s->reso_cc71 = v;
            break;

        case REWORKD_CC_VCA_RELEASE:
            s->vca_adsr[3] = v;
            break;

        case REWORKD_CC_VCA_ATTACK:
            s->vca_adsr[0] = v;
            break;

        case REWORKD_CC_FILTER_CUTOFF:
            s->cutoff_cc74 = v;
            break;

        case REWORKD_CC_VCA_DECAY:
            s->vca_adsr[1] = v;
            break;

        case REWORKD_CC_VCF_DECAY:
            s->vcf_adsr[1] = v;
            break;

        case REWORKD_CC_VCF_SUSTAIN:
            s->vcf_adsr[2] = v;
            break;

        case REWORKD_CC_VCF_RELEASE:
            s->vcf_adsr[3] = v;
            break;

        case REWORKD_CC_VCA_SUSTAIN:
            s->vca_adsr[2] = v;
            break;

        case REWORKD_CC_ARP_ENABLE:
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
                reworkd_arp_set_state((uint8_t)VB_ARP_STATE_DISABLED);
            }
            break;

        case REWORKD_CC_ARP_MODE: {
            uint8_t m = reworkd_quantize_5way(v);
            s->arp_cfg = (uint8_t)((s->arp_cfg & (uint8_t)(~REWORKD_ARP_CFG_MODE_MASK)) |
                                   ((m << REWORKD_ARP_CFG_MODE_SHIFT) & REWORKD_ARP_CFG_MODE_MASK));
            break;
        }

        case REWORKD_CC_ARP_OCTAVES: {
            uint8_t oct_m1 = (uint8_t)((v >> 5u) & 0x03u);
            s->arp_cfg = (uint8_t)((s->arp_cfg & (uint8_t)(~REWORKD_ARP_CFG_OCT_MASK)) |
                                   ((oct_m1 << REWORKD_ARP_CFG_OCT_SHIFT) & REWORKD_ARP_CFG_OCT_MASK));
            break;
        }

        case REWORKD_CC_ARP_DIV: {
            uint8_t d = (v <= 21u) ? 0u : reworkd_quantize_6way(v);
            s->arp_div = (uint8_t)((s->arp_div & (uint8_t)(~REWORKD_ARP_DIV_MASK)) |
                                   (d & REWORKD_ARP_DIV_MASK));
            break;
        }

        case REWORKD_CC_ARP_LATCH:
            if (v >= 64u) {
                s->arp_cfg |= REWORKD_ARP_CFG_LATCH;
            } else {
                s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_LATCH);
                if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                    reworkd_arp_flush();
                }
            }
            break;

        case REWORKD_CC_ARP_GATE: {
            uint16_t pct = (uint16_t)(5u + (((uint32_t)v * 95u) / 127u));
            if (pct < 5u) {
                pct = 5u;
            } else if (pct > 100u) {
                pct = 100u;
            }
            s->arp_gate = (uint8_t)pct;
            break;
        }

        case REWORKD_CC_ARP_TX_ECHO:
            if (v >= 64u) {
                s->arp_cfg |= REWORKD_ARP_CFG_TX_ECHO;
            } else {
                s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_TX_ECHO);
            }
            break;

        case REWORKD_CC_VCO1_OCT:
        case REWORKD_CC_VCO2_OCT:
        case REWORKD_CC_VCO3_OCT:
            reworkd_voice_set_vco_oct((uint8_t)(cc - REWORKD_CC_VCO1_OCT), v);
            break;

        case REWORKD_CC_STEP_VEL_IDX:
            s->step_edit_idx = (v > 15u) ? 15u : v;
            break;

        case REWORKD_CC_STEP_VEL_VAL:
            reworkd_plat_write_step_vel((uint8_t)(s->step_edit_idx & 0x0Fu),
                                        (v == 0u) ? 1u : v);
            break;

        case REWORKD_CC_ACTIVE_STEP_LOW:
            reworkd_plat_set_active_step_mask(0x007Fu, (uint16_t)(v & 0x7Fu));
            break;

        case REWORKD_CC_ACTIVE_STEP_MID:
            reworkd_plat_set_active_step_mask(0x3F80u, (uint16_t)(((uint16_t)(v & 0x7Fu)) << 7u));
            break;

        case REWORKD_CC_ACTIVE_STEP_HIGH:
            reworkd_plat_set_active_step_mask(0xC000u, (uint16_t)(((uint16_t)(v & 0x03u)) << 14u));
            break;

        case REWORKD_CC_FLASH_SAVE_REQ:
            if (v == 127u) {
                reworkd_request_flash_save();
            }
            break;

        case REWORKD_CC_ARP_FLUSH_PANIC:
            if (v == 127u) {
                reworkd_arp_flush();
                reworkd_plat_all_notes_off();
            }
            break;

        default:
            break;
    }
}

REWORKD_MIDI_SEC void reworkd_program_change(uint8_t pc) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t clamped = reworkd_midi_clamp7((int32_t)pc);

    reworkd_init_lazy();

    if (clamped <= REWORKD_PC_FACTORY_MAX) {
        reworkd_ext_set_program(s, clamped);
        reworkd_plat_load_pattern(clamped);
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
