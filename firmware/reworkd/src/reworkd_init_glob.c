#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"
#include "volca_bass_hal/vb_hal_flash.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_INIT_SEC  __attribute__((section(".reworkd.init_glob")))
#define REWORKD_SRAM_SEC  __attribute__((section(".reworkd_sram")))
#define REWORKD_RO_SEC    __attribute__((section(".rodata")))
#else
#define REWORKD_INIT_SEC
#define REWORKD_SRAM_SEC
#define REWORKD_RO_SEC
#endif

REWORKD_SRAM_SEC reworkd_sram_t g_reworkd_sram;

REWORKD_RO_SEC static const char reworkd_glob_labels[8][2][5] = {
    { "ArPo", "ArP1" }, /* Step 9  (bit 8)  */
    { "Ltc0", "Ltc1" }, /* Step 10 (bit 9)  */
    { "AtX0", "AtX1" }, /* Step 11 (bit 10) */
    { "PLy0", "PLy1" }, /* Step 12 (bit 11) */
    { "dEn0", "dEn1" }, /* Step 13 (bit 12) */
    { "VLo0", "VLo1" }, /* Step 14 (bit 13) */
    { "drF0", "drF1" }, /* Step 15 (bit 14) */
    { "CCt0", "CCt1" }  /* Step 16 (bit 15) */
};

REWORKD_INIT_SEC void reworkd_sram_zero_init(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t *raw = (uint8_t *)s;
    uint32_t i;

    for (i = 0u; i < (uint32_t)sizeof(reworkd_sram_t); ++i) {
        raw[i] = 0u;
    }

    s->magic = REWORKD_SRAM_MAGIC;
    s->voice_mode = (uint8_t)VB_VOICE_UNISON;
    s->voice_cursor = 0u;
    s->vco_notes[0] = REWORKD_NOTE_NONE;
    s->vco_notes[1] = REWORKD_NOTE_NONE;
    s->vco_notes[2] = REWORKD_NOTE_NONE;
    s->vco_wave_mask = 0u;
    s->vco_mute_mask = 0u;
    /* Encode 0 octave shift (code 1) for VCO1, VCO2, VCO3: 1 | (1<<2) | (1<<4) = 0x15 */
    s->vco_oct_packed = (int8_t)0x15;
    s->lfsr16 = 0xACE1u;

    s->arp_cfg = 0u;
    s->arp_div = (uint8_t)(((uint8_t)VB_ARP_STATE_DISABLED << REWORKD_ARP_STATE_SHIFT) |
                           (uint8_t)VB_ARP_DIV_1_16);
    s->arp_gate = 50u;
    s->arp_count = 0u;
    s->arp_step_idx = 0u;
    s->arp_dir_oct = 0u;
    s->arp_active_note = REWORKD_NOTE_NONE;
    s->arp_tick_rem = 0u;

    for (i = 0u; i < 16u; ++i) {
        s->arp_notes[i] = REWORKD_NOTE_NONE;
        s->arp_sorted[i] = REWORKD_NOTE_NONE;
    }

    s->vcf_adsr[0] = 0u;
    s->vcf_adsr[1] = 48u;
    s->vcf_adsr[2] = 64u;
    s->vcf_adsr[3] = 32u;

    s->vca_adsr[0] = 0u;
    s->vca_adsr[1] = 48u;
    s->vca_adsr[2] = 127u;
    s->vca_adsr[3] = 32u;

    /* Default accent threshold = 100 (q=12), v2cut=1, v2amp=1 */
    s->vel_cfg = (uint8_t)(12u | (1u << 4u) | (1u << 6u));
    s->lfo_cfg = 0u;
    s->lfo_cutoff_depth = 0u;
    s->lfo_amp_depth = 0u;
    s->lfo_phase_hi = 0u;
    s->mod_wheel = 0u;
    s->cutoff_cc74 = 0x80u; /* Pot-follow bypass until CC 74 received */
    s->reso_cc71 = 64u;
    s->seq_swing = 0u;
    s->seq_vel_default = 127u;
    s->step_edit_idx = 0u;
    s->glob_pending = 0u;
    s->ext_status = 0u;

    reworkd_ext_set_last_vel(s, 127u);
    reworkd_ext_set_drift(s, 0u);
    reworkd_ext_set_program(s, 0u);
    reworkd_ext_set_level(s, 127u);
    reworkd_ext_set_held(s, 0u);
}

REWORKD_INIT_SEC void reworkd_glob_apply_bits(uint16_t glob_flags) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t rw_bits = vb_flash_glob_get_reworkd_flags(glob_flags);

    /* Bit 8 (rw bit 0): Arp default enable */
    if ((rw_bits & 0x01u) != 0u) {
        s->arp_cfg |= REWORKD_ARP_CFG_ENABLE;
        if (reworkd_arp_get_state() == (uint8_t)VB_ARP_STATE_DISABLED) {
            reworkd_arp_set_state((s->arp_count > 0u)
                                  ? (uint8_t)VB_ARP_STATE_GATE_ON
                                  : (uint8_t)VB_ARP_STATE_IDLE);
        }
    } else {
        s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_ENABLE);
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_DISABLED);
    }

    /* Bit 9 (rw bit 1): Arp latch default */
    if ((rw_bits & 0x02u) != 0u) {
        s->arp_cfg |= REWORKD_ARP_CFG_LATCH;
    } else {
        s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_LATCH);
    }

    /* Bit 10 (rw bit 2): Arp MIDI TX Echo */
    if ((rw_bits & 0x04u) != 0u) {
        s->arp_cfg |= REWORKD_ARP_CFG_TX_ECHO;
    } else {
        s->arp_cfg &= (uint8_t)(~REWORKD_ARP_CFG_TX_ECHO);
    }

    /* Bit 11 (rw bit 3): Poly3 default voice mode */
    s->voice_mode = ((rw_bits & 0x08u) != 0u)
                    ? (uint8_t)VB_VOICE_POLY3
                    : (uint8_t)VB_VOICE_UNISON;

    /* Bit 12 (rw bit 4): Split Dual ADSR */
    if ((rw_bits & 0x10u) != 0u) {
        s->lfo_cfg |= REWORKD_LFO_DUAL_ENV_BIT;
    } else {
        s->lfo_cfg &= (uint8_t)(~REWORKD_LFO_DUAL_ENV_BIT);
    }

    /* Bit 13 (rw bit 5): Dynamic Velocity Response */
    if ((rw_bits & 0x20u) != 0u) {
        s->ext_status |= REWORKD_EXT_VEL_EN_BIT;
    } else {
        s->ext_status &= ~REWORKD_EXT_VEL_EN_BIT;
    }

    /* Bit 14 (rw bit 6): Analog VCO Drift */
    if ((rw_bits & 0x40u) != 0u) {
        s->lfo_cfg |= REWORKD_LFO_DRIFT_EN_BIT;
        if (reworkd_ext_get_drift(s) == 0u) {
            reworkd_ext_set_drift(s, 32u);
        }
    } else {
        s->lfo_cfg &= (uint8_t)(~REWORKD_LFO_DRIFT_EN_BIT);
        reworkd_ext_set_drift(s, 0u);
    }

    /* Bit 15 (rw bit 7): MIDI TX Knob/CC Echo */
    if ((rw_bits & 0x80u) != 0u) {
        s->ext_status |= REWORKD_EXT_CC_ECHO_BIT;
    } else {
        s->ext_status &= ~REWORKD_EXT_CC_ECHO_BIT;
    }
}

REWORKD_INIT_SEC void reworkd_init_lazy(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (s->magic != REWORKD_SRAM_MAGIC) {
        uint16_t glob_flags;
        reworkd_sram_zero_init();
        glob_flags = reworkd_plat_glob_read_flags();
        reworkd_glob_apply_bits(glob_flags);
    }
}

REWORKD_INIT_SEC const char *reworkd_glob_format_label(uint8_t step_0_15, uint8_t bit_val) {
    if (step_0_15 < 8u || step_0_15 >= 16u) {
        return "Err ";
    }
    return reworkd_glob_labels[step_0_15 - 8u][bit_val & 1u];
}

REWORKD_INIT_SEC void reworkd_glob_ext_ui_entry(uint8_t step_0_15, uint8_t bit_val) {
    const char *label = reworkd_glob_format_label(step_0_15, bit_val);
    reworkd_plat_display_7seg4(label);
}

REWORKD_INIT_SEC void reworkd_glob_commit_entry(uint16_t new_flags) {
    uint16_t existing = reworkd_plat_glob_read_flags();
    uint8_t rw_bits = vb_flash_glob_get_reworkd_flags(new_flags);
    uint16_t merged = vb_flash_glob_set_reworkd_flags(new_flags, rw_bits);

    /* Keep stock bits from new_flags (user toggled in Global Menu) and safe mask */
    (void)existing;
    reworkd_init_lazy();
    reworkd_plat_glob_write_flags(merged);
    reworkd_glob_apply_bits(merged);
}

REWORKD_INIT_SEC void reworkd_request_flash_save(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_init_lazy();
    s->glob_pending |= REWORKD_PEND_FLASH_SAVE;
}

REWORKD_INIT_SEC void reworkd_service_deferred_flash(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (s->magic != REWORKD_SRAM_MAGIC) {
        reworkd_init_lazy();
    }
    if ((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u) {
        s->glob_pending &= (uint8_t)(~REWORKD_PEND_FLASH_SAVE);
        reworkd_plat_flash_commit_all();
    }
}
