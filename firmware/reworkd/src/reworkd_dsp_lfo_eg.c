#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_DSP_SEC __attribute__((section(".reworkd.dsp_lfo_eg")))
#define REWORKD_RO_SEC  __attribute__((section(".rodata")))
#else
#define REWORKD_DSP_SEC
#define REWORKD_RO_SEC
#endif

/* 24-PPQN phase increments per tick (0..255 cycle) for LFO 2.0 synced divisions */
REWORKD_RO_SEC static const uint8_t reworkd_lfo_sync_inc[6] = {
    2u,  /* 0: Ungated rate delta */
    3u,  /* 1: 1/4  */
    5u,  /* 2: 1/8  */
    8u,  /* 3: 1/8T */
    11u, /* 4: 1/16 */
    21u  /* 5: 1/32 */
};

/* O(1) strictly non-blocking LFO 2.0 waveform value (-127..+127) */
REWORKD_DSP_SEC int8_t reworkd_lfo2_sample_bipolar(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t wave = (uint8_t)(s->lfo_cfg & REWORKD_LFO_WAVE_MASK);
    uint8_t ph = s->lfo_phase_hi;
    int32_t val;

    switch (wave) {
        case (uint8_t)VB_LFO2_TRI:
            val = (ph < 128u) ? (((int32_t)ph * 2) - 127) : (127 - (((int32_t)(ph - 128u)) * 2));
            break;

        case (uint8_t)VB_LFO2_SAW_DOWN:
            val = 127 - (int32_t)ph;
            break;

        case (uint8_t)VB_LFO2_SAW_UP:
            val = (int32_t)ph - 127;
            break;

        case (uint8_t)VB_LFO2_SQUARE:
            val = (ph < 128u) ? 127 : -127;
            break;

        case (uint8_t)VB_LFO2_SAH:
        default:
            /* S&H latched in lfsr16 updated on phase wrap in reworkd_lfo2_ppqn_tick */
            val = (int32_t)(int8_t)((s->lfsr16 >> 8u) & 0xFFu);
            if (val == -128) {
                val = -127;
            }
            break;
    }

    if (val > 127) {
        val = 127;
    } else if (val < -127) {
        val = -127;
    }
    return (int8_t)val;
}

REWORKD_DSP_SEC void reworkd_lfo2_ppqn_tick(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t sync_div = (uint8_t)((s->lfo_cfg & REWORKD_LFO_SYNC_MASK) >> REWORKD_LFO_SYNC_SHIFT);
    uint8_t inc = (sync_div < 6u) ? reworkd_lfo_sync_inc[sync_div] : 2u;
    uint16_t next_ph = (uint16_t)s->lfo_phase_hi + (uint16_t)inc;

    if (next_ph >= 256u) {
        s->lfsr16 = reworkd_lfsr16_next(s->lfsr16);
    }
    s->lfo_phase_hi = (uint8_t)(next_ph & 0xFFu);
}

REWORKD_DSP_SEC void reworkd_dsp_on_note_on(uint8_t note, uint8_t vel) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t q_thresh;
    uint8_t thresh;
    uint8_t v2cut_q;
    uint8_t v2amp_q;
    (void)note;

    reworkd_init_lazy();
    reworkd_ext_set_last_vel(s, (uint8_t)(vel & 0x7Fu));

    q_thresh = (uint8_t)(s->vel_cfg & 0x0Fu);
    thresh = (q_thresh >= 15u) ? 127u : (uint8_t)(q_thresh * 8u + 4u);
    v2cut_q = (uint8_t)((s->vel_cfg >> 4u) & 0x03u);
    v2amp_q = (uint8_t)((s->vel_cfg >> 6u) & 0x03u);
    (void)v2amp_q;

    /* Split Dual ADSR + Velocity->VCF Accent boost on CC 74/Resonance */
    if ((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u && v2cut_q > 0u) {
        if (thresh < 127u && vel >= thresh && (s->cutoff_cc74 & 0x80u) == 0u) {
            uint16_t boosted = (uint16_t)s->cutoff_cc74 +
                               (uint16_t)(((uint32_t)s->reso_cc71 * (uint32_t)v2cut_q) / 6u);
            if (boosted > 127u) {
                boosted = 127u;
            }
            s->cutoff_cc74 = (uint8_t)boosted;
        }
    }
}

REWORKD_DSP_SEC void reworkd_dsp_on_note_off(void) {
    /* State transition handled cleanly without blocking */
}

/* Strictly O(1) ISR hook (< 25 cycles, VB-SAFE-09):
 * Zero loops, zero delays, zero Flash/I2C calls. */
REWORKD_DSP_SEC uint32_t reworkd_dsp_isr_fast(uint32_t raw_filter_pwm) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    int32_t total = (int32_t)raw_filter_pwm;
    int8_t lfo_val = reworkd_lfo2_sample_bipolar();
    uint32_t cut_depth = (uint32_t)s->lfo_cutoff_depth;

    if (s->mod_wheel > 0u && cut_depth > 0u) {
        cut_depth = (cut_depth * (uint32_t)s->mod_wheel) >> 7u;
    }

    if (cut_depth > 0u) {
        int32_t lfo_delta = ((int32_t)lfo_val * (int32_t)cut_depth) << 7;
        total += lfo_delta;
    }

    /* CC 74 Filter Cutoff override (bit 7 = 0x80 means pot-follow bypass) */
    if ((s->cutoff_cc74 & 0x80u) == 0u) {
        int32_t cc74_bias = ((int32_t)(s->cutoff_cc74 & 0x7Fu) - 64) << 16;
        total += cc74_bias;
    }

    /* Master VCA Level Trim (CC 7) + LFO 2.0 Amp Depth (CC 30) */
    {
        int32_t amp_mod = 0;
        if (s->lfo_amp_depth > 0u) {
            amp_mod += ((int32_t)lfo_val * (int32_t)s->lfo_amp_depth) << 6;
        }
        reworkd_plat_set_dsp_vca_mod(amp_mod);
    }

    if (total < 0x00010000) {
        total = 0x00010000;
    } else if (total > 0x00F8FFFF) {
        total = 0x00F8FFFF;
    }

    reworkd_plat_set_dsp_cutoff_raw((uint32_t)total);
    return (uint32_t)total;
}

REWORKD_DSP_SEC void reworkd_step_tx_hook(uint8_t note, uint8_t step_idx) {
    uint8_t base_ch = reworkd_plat_get_base_channel();
    uint8_t vel = reworkd_plat_read_step_vel((uint8_t)(step_idx & 0x0Fu));
    reworkd_sram_t *s = reworkd_sram_ptr();

    reworkd_init_lazy();
    if (vel == 0u || vel > 127u) {
        vel = 127u;
    }
    reworkd_ext_set_last_vel(s, vel);
    reworkd_plat_midi_tx_note_on(base_ch, (uint8_t)(note & 0x7Fu), vel);
}
