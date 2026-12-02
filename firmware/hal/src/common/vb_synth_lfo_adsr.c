#include "vb_internal.h"

static uint16_t vb_adsr_rate_step_q12(uint8_t time_param) {
    /* Map 0..127 time parameter: 0 = instant (4095/step), 127 = slowest (16/step) */
    uint32_t clamped = (time_param > 127u) ? 127u : (uint32_t)time_param;
    uint32_t inv = 127u - clamped;
    return (uint16_t)(16u + ((inv * inv * 4079u) / (127u * 127u)));
}

static uint16_t vb_adsr_step_channel(vb_adsr_channel_t *ch) {
    uint16_t rate;
    uint16_t sustain_q12 = (uint16_t)(((uint32_t)ch->sustain * 4095u) / 127u);

    switch (ch->stage) {
        case VB_ADSR_ATTACK:
            rate = vb_adsr_rate_step_q12(ch->attack);
            if ((uint32_t)ch->level_q12 + (uint32_t)rate >= (uint32_t)ch->peak_q12) {
                ch->level_q12 = ch->peak_q12;
                ch->stage = VB_ADSR_DECAY;
            } else {
                ch->level_q12 = (uint16_t)(ch->level_q12 + rate);
            }
            break;

        case VB_ADSR_DECAY:
            rate = vb_adsr_rate_step_q12(ch->decay);
            if (ch->level_q12 <= sustain_q12 ||
                (uint32_t)(ch->level_q12 - sustain_q12) <= (uint32_t)rate) {
                ch->level_q12 = sustain_q12;
                ch->stage = VB_ADSR_SUSTAIN;
            } else {
                ch->level_q12 = (uint16_t)(ch->level_q12 - rate);
            }
            break;

        case VB_ADSR_SUSTAIN:
            ch->level_q12 = sustain_q12;
            break;

        case VB_ADSR_RELEASE:
            rate = vb_adsr_rate_step_q12(ch->release);
            if (ch->level_q12 <= rate) {
                ch->level_q12 = 0u;
                ch->stage = VB_ADSR_IDLE;
            } else {
                ch->level_q12 = (uint16_t)(ch->level_q12 - rate);
            }
            break;

        case VB_ADSR_IDLE:
        default:
            ch->level_q12 = 0u;
            break;
    }

    return ch->level_q12;
}

vb_status_t vb_dual_adsr_init(vb_dual_adsr_t *adsr) {
    if (adsr == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(adsr, sizeof(*adsr));
    adsr->vcf.attack = 0u;
    adsr->vcf.decay = 48u;
    adsr->vcf.sustain = 64u;
    adsr->vcf.release = 32u;
    adsr->vcf.peak_q12 = 4095u;

    adsr->vca.attack = 0u;
    adsr->vca.decay = 48u;
    adsr->vca.sustain = 127u;
    adsr->vca.release = 32u;
    adsr->vca.peak_q12 = 4095u;

    adsr->accent_thresh = 100u;
    adsr->vel_to_cutoff = 64u;
    adsr->vel_to_amp = 64u;
    adsr->accent_boost_q12 = 1024u;
    return VB_OK;
}

vb_status_t vb_dual_adsr_set_split(vb_dual_adsr_t *adsr, uint8_t split_enable) {
    if (adsr == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    adsr->split_mode = (split_enable != 0u) ? 1u : 0u;
    return VB_OK;
}

vb_status_t vb_dual_adsr_note_on(vb_dual_adsr_t *adsr, uint8_t velocity) {
    uint8_t vel;
    uint32_t vcf_peak;
    uint32_t vca_peak;

    if (adsr == NULL || velocity > 127u) {
        return VB_ERR_INVALID_ARG;
    }
    if (velocity == 0u) {
        return vb_dual_adsr_note_off(adsr);
    }

    vel = velocity;
    adsr->last_velocity = vel;

    /* Velocity sensitivity + TB-303 style accent boost */
    vcf_peak = 4095u - (((uint32_t)adsr->vel_to_cutoff * (127u - vel) * 4095u) / (127u * 127u));
    vca_peak = 4095u - (((uint32_t)adsr->vel_to_amp * (127u - vel) * 4095u) / (127u * 127u));

    if (adsr->accent_thresh < 127u && vel >= adsr->accent_thresh) {
        adsr->accent_active = 1u;
        vcf_peak += adsr->accent_boost_q12;
        if (vcf_peak > 4095u) {
            vcf_peak = 4095u;
        }
    } else {
        adsr->accent_active = 0u;
    }

    adsr->vcf.peak_q12 = (uint16_t)vcf_peak;
    adsr->vcf.stage = VB_ADSR_ATTACK;

    if (adsr->split_mode == 0u) {
        /* Shared Stock EG mode mirrors VCF parameters to VCA */
        adsr->vca.attack = adsr->vcf.attack;
        adsr->vca.decay = adsr->vcf.decay;
        adsr->vca.sustain = adsr->vcf.sustain;
        adsr->vca.release = adsr->vcf.release;
    }
    adsr->vca.peak_q12 = (uint16_t)vca_peak;
    adsr->vca.stage = VB_ADSR_ATTACK;

    return VB_OK;
}

vb_status_t vb_dual_adsr_note_off(vb_dual_adsr_t *adsr) {
    if (adsr == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    adsr->vcf.stage = VB_ADSR_RELEASE;
    adsr->vca.stage = VB_ADSR_RELEASE;
    adsr->accent_active = 0u;
    return VB_OK;
}

vb_status_t vb_dual_adsr_step(vb_dual_adsr_t *adsr, uint16_t *out_vcf_q12,
                              uint16_t *out_vca_q12) {
    uint16_t vcf_out;
    uint16_t vca_out;

    if (adsr == NULL || out_vcf_q12 == NULL || out_vca_q12 == NULL) {
        return VB_ERR_INVALID_ARG;
    }

    if (adsr->split_mode == 0u) {
        adsr->vca.attack = adsr->vcf.attack;
        adsr->vca.decay = adsr->vcf.decay;
        adsr->vca.sustain = adsr->vcf.sustain;
        adsr->vca.release = adsr->vcf.release;
    }

    vcf_out = vb_adsr_step_channel(&adsr->vcf);
    vca_out = vb_adsr_step_channel(&adsr->vca);

    *out_vcf_q12 = vcf_out;
    *out_vca_q12 = vca_out;
    return VB_OK;
}

vb_status_t vb_lfo2_init(vb_lfo2_t *lfo) {
    if (lfo == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(lfo, sizeof(*lfo));
    lfo->wave = VB_LFO2_TRI;
    lfo->rate = 32u;
    lfo->lfsr16 = 0xD4E7u;
    return VB_OK;
}

vb_status_t vb_lfo2_configure(vb_lfo2_t *lfo, vb_lfo2_wave_t wave, uint8_t sync_div,
                              uint8_t cutoff_depth, uint8_t amp_depth, uint8_t mod_wheel) {
    if (lfo == NULL || wave > VB_LFO2_SAH || sync_div > 5u) {
        return VB_ERR_INVALID_ARG;
    }
    lfo->wave = (uint8_t)wave;
    lfo->sync_div = sync_div;
    lfo->cutoff_depth = vb_midi_clamp7((int32_t)cutoff_depth);
    lfo->amp_depth = vb_midi_clamp7((int32_t)amp_depth);
    lfo->mod_wheel = vb_midi_clamp7((int32_t)mod_wheel);
    return VB_OK;
}

int16_t vb_lfo2_step_isr(vb_lfo2_t *lfo, uint8_t sync_ticks) {
    uint32_t inc;
    uint32_t prev_phase;
    uint32_t next_phase;
    uint8_t phase_hi;
    int16_t val = 0;

    if (lfo == NULL) {
        return 0;
    }

    if (lfo->sync_div == 0u) {
        inc = ((uint32_t)lfo->rate + 1u) * 32u;
    } else {
        static const uint16_t sync_step[6] = { 0u, 2731u, 5461u, 8192u, 10923u, 21845u };
        uint32_t ticks = (sync_ticks == 0u) ? 1u : (uint32_t)sync_ticks;
        inc = (uint32_t)sync_step[lfo->sync_div] * ticks;
    }

    prev_phase = lfo->phase_q16;
    next_phase = (prev_phase + inc) & 0xFFFFu;
    lfo->phase_q16 = (uint16_t)next_phase;
    phase_hi = (uint8_t)(next_phase >> 8u);

    switch (lfo->wave) {
        case VB_LFO2_TRI: {
            /* 0..127 -> -127..+127, 128..255 -> +127..-127 */
            if (phase_hi < 128u) {
                val = (int16_t)((int32_t)phase_hi * 2 - 127);
            } else {
                val = (int16_t)(127 - ((int32_t)(phase_hi - 128u) * 2));
            }
            break;
        }
        case VB_LFO2_SAW_DOWN:
            val = (int16_t)(127 - (int32_t)phase_hi);
            break;
        case VB_LFO2_SAW_UP:
            val = (int16_t)((int32_t)phase_hi - 127);
            break;
        case VB_LFO2_SQUARE:
            val = (phase_hi < 128u) ? 127 : -127;
            break;
        case VB_LFO2_SAH:
            if (next_phase < prev_phase || prev_phase == 0u) {
                lfo->lfsr16 = vb_lfsr16_next(lfo->lfsr16);
                lfo->sah_hold = (int16_t)((int32_t)(lfo->lfsr16 % 255u) - 127);
            }
            val = lfo->sah_hold;
            break;
        default:
            val = 0;
            break;
    }

    if (val > 127) {
        val = 127;
    } else if (val < -127) {
        val = -127;
    }
    lfo->last_value = val;
    return val;
}

uint16_t vb_synth_compute_cutoff_target(uint8_t pot_cutoff, uint8_t cc74_cutoff,
                                        uint8_t active_note, uint8_t keytrack_pct,
                                        int16_t lfo_mod, uint16_t vcf_env_q12) {
    int32_t base_q16;
    int32_t keytrack_offset;
    int32_t lfo_offset;
    int32_t env_offset;
    int32_t total;

    /* CC74 bit 7 (0x80) disables MIDI override and follows physical pot */
    if ((cc74_cutoff & 0x80u) != 0u) {
        base_q16 = ((int32_t)vb_midi_clamp7((int32_t)pot_cutoff) * 65535) / 127;
    } else {
        int32_t combined = ((int32_t)vb_midi_clamp7((int32_t)pot_cutoff) +
                            (int32_t)vb_midi_clamp7((int32_t)cc74_cutoff)) / 2;
        base_q16 = (combined * 65535) / 127;
    }

    /* Key-tracking centered around MIDI note 60 (C4) */
    {
        uint8_t kt = (keytrack_pct > 100u) ? 100u : keytrack_pct;
        int32_t note_delta = (int32_t)vb_midi_clamp7((int32_t)active_note) - 60;
        keytrack_offset = (note_delta * 256 * (int32_t)kt) / 100;
    }

    lfo_offset = (int32_t)lfo_mod * 64;
    env_offset = ((int32_t)((vcf_env_q12 > 4095u) ? 4095u : vcf_env_q12) * 16384) / 4095;

    total = base_q16 + keytrack_offset + lfo_offset + env_offset;
    if (total < 0) {
        total = 0;
    } else if (total > 65535) {
        total = 65535;
    }
    return (uint16_t)total;
}
