#include <stddef.h>
#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"
#include "volca_bass_hal/vb_hal_flash.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_INIT_SEC
#define REWORKD_SRAM_SEC  __attribute__((used, section(".reworkd_sram")))
#define REWORKD_RO_SEC
#else
#define REWORKD_INIT_SEC
#define REWORKD_SRAM_SEC
#define REWORKD_RO_SEC
#endif

REWORKD_SRAM_SEC reworkd_sram_t g_reworkd_sram;

REWORKD_RO_SEC const char reworkd_ui_strs4[] =
    "ArPoArP1"                      /* 0..1:   Glob Step 8  / Mk2 Pad 1  Arp En */
    "Ltc0Ltc1"                      /* 2..3:   Glob Step 9  / Mk2 Pad 5  Arp Latch */
    "AtX0AtX1"                      /* 4..5:   Glob Step 10 */
    "PLy0PLy1"                      /* 6..7:   Glob Step 11 */
    "dEn0dEn1"                      /* 8..9:   Glob Step 12 / Mk2 Pad 14 Dual ADSR */
    "VLo0VLo1"                      /* 10..11: Glob Step 13 */
    "drF0drF1"                      /* 12..13: Glob Step 14 */
    "CCt0CCt1"                      /* 14..15: Glob Step 15 */
    "UP  dn  Ud  ordrrnd "          /* 16..20: Mk2 Pad 2  Arp Mode */
    "oc 1oc 2oc 3oc 4"              /* 21..24: Mk2 Pad 3  Arp Oct */
    "d  4d  8d 8td 16d16td 32"      /* 25..30: Mk2 Pad 4  Arp Div */
    "Gt25Gt50Gt75Gt95"              /* 31..34: Mk2 Pad 6  Arp Gate */
    "S 50S 55S 60S 66S 72"          /* 35..39: Mk2 Pad 7  Swing */
    "UnISPLy3oct 5th ChrdCycL3Ch "  /* 40..46: Mk2 Pad 8  Voice Mode */
    "MAJ MIn SuS2SuS4MAJ7MIn7doM7dIM " /* 47..54: Mk2 Pad 9  Chord Type */
    "SngLMLtI"                      /* 55..56: Mk2 Pad 10 EG Trigger */
    "trI SAdnSAUPSqr S-H "          /* 57..61: Mk2 Pad 11 LFO Wave */
    "FrEE1- 41- 81-8t1-161-32"      /* 62..67: Mk2 Pad 12 LFO Sync */
    "Ld 0Ld32Ld64Ld96Ld12"          /* 68..72: Mk2 Pad 13 LFO Depth */
    "drF0drF1drF2drF3";             /* 73..76: Mk2 Pad 15 Drift */

REWORKD_INIT_SEC void reworkd_sram_zero_init(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t *raw = (uint8_t *)s;
    uint32_t i;

    for (i = 0u; i < (uint32_t)sizeof(reworkd_sram_t); ++i) {
        raw[i] = 0u;
    }

    s->magic = REWORKD_SRAM_MAGIC;
    s->vco_notes[0] = REWORKD_NOTE_NONE;
    s->vco_notes[1] = REWORKD_NOTE_NONE;
    s->vco_notes[2] = REWORKD_NOTE_NONE;
    /* Encode 0 octave shift (code 1) for VCO1, VCO2, VCO3: 1 | (1<<2) | (1<<4) = 0x15 */
    s->vco_oct_packed = (int8_t)0x15;
    s->lfsr16 = 0xACE1u;

    s->arp_div = (uint8_t)(((uint8_t)VB_ARP_STATE_DISABLED << REWORKD_ARP_STATE_SHIFT) |
                           (uint8_t)VB_ARP_DIV_1_16);
    s->arp_gate = 50u;
    s->arp_active_note = REWORKD_NOTE_NONE;

    for (i = 0u; i < 32u; ++i) {
        raw[0x14u + i] = REWORKD_NOTE_NONE;
    }

    s->vcf_adsr[1] = 48u;
    s->vcf_adsr[2] = 64u;
    s->vcf_adsr[3] = 32u;

    s->vca_adsr[1] = 48u;
    s->vca_adsr[2] = 127u;
    s->vca_adsr[3] = 32u;

    /* Default accent threshold = 100 (q=12), v2cut=1, v2amp=1 */
    s->vel_cfg = (uint8_t)(12u | (1u << 4u) | (1u << 6u));
    s->cutoff_cc74 = 0x80u; /* Pot-follow bypass until CC 74 received */
    s->reso_cc71 = 64u;
    s->seq_vel_default = 127u;
    s->ext_status = 127u | (127u << REWORKD_EXT_LEVEL_SHIFT);
    s->mk2_held_pad = REWORKD_MK2_PAD_NONE;
    s->mk2_prev_step = 0xFFu;
    s->mk2_pending_slot = 0xFFu;
}

static REWORKD_INIT_SEC void reworkd_glob_set_u8_bit(uint8_t *dst, uint8_t mask, uint8_t cond) {
    *dst = (cond != 0u) ? (uint8_t)(*dst | mask) : (uint8_t)(*dst & (uint8_t)(~mask));
}

REWORKD_INIT_SEC void reworkd_glob_apply_bits(uint16_t glob_flags) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t rw_bits = vb_flash_glob_get_reworkd_flags(glob_flags);

    /* Bit 8 (rw bit 0): Arp default enable */
    reworkd_glob_set_u8_bit(&s->arp_cfg, REWORKD_ARP_CFG_ENABLE, (uint8_t)(rw_bits & 0x01u));
    if ((rw_bits & 0x01u) != 0u) {
        if (reworkd_arp_get_state() == (uint8_t)VB_ARP_STATE_DISABLED) {
            reworkd_arp_set_state((s->arp_count > 0u)
                                  ? (uint8_t)VB_ARP_STATE_GATE_ON
                                  : (uint8_t)VB_ARP_STATE_IDLE);
        }
    } else {
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_DISABLED);
    }

    reworkd_glob_set_u8_bit(&s->arp_cfg, REWORKD_ARP_CFG_LATCH, (uint8_t)(rw_bits & 0x02u));
    reworkd_glob_set_u8_bit(&s->arp_cfg, REWORKD_ARP_CFG_TX_ECHO, (uint8_t)(rw_bits & 0x04u));
    s->voice_mode = ((rw_bits & 0x08u) != 0u)
                    ? (uint8_t)VB_VOICE_POLY3
                    : (uint8_t)VB_VOICE_UNISON;
    reworkd_glob_set_u8_bit(&s->lfo_cfg, REWORKD_LFO_DUAL_ENV_BIT, (uint8_t)(rw_bits & 0x10u));
    reworkd_glob_set_u8_bit(&s->lfo_cfg, REWORKD_LFO_DRIFT_EN_BIT, (uint8_t)(rw_bits & 0x40u));
    if ((rw_bits & 0x40u) != 0u) {
        if (reworkd_ext_get_drift(s) == 0u) {
            reworkd_ext_set_drift(s, 32u);
        }
    } else {
        reworkd_ext_set_drift(s, 0u);
    }
    {
        uint32_t ext = s->ext_status & ~(REWORKD_EXT_VEL_EN_BIT | REWORKD_EXT_CC_ECHO_BIT);
        if ((rw_bits & 0x20u) != 0u) {
            ext |= REWORKD_EXT_VEL_EN_BIT;
        }
        if ((rw_bits & 0x80u) != 0u) {
            ext |= REWORKD_EXT_CC_ECHO_BIT;
        }
        s->ext_status = ext;
    }
}

REWORKD_INIT_SEC void reworkd_init_lazy(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (s->magic != REWORKD_SRAM_MAGIC) {
        reworkd_sram_zero_init();
        reworkd_glob_apply_bits(reworkd_plat_glob_read_flags());
    }
}

static REWORKD_INIT_SEC void reworkd_glob_format_buf(uint8_t step_0_15, uint8_t bit_val,
                                                     char out5[5]) {
    uint8_t i;
    if (step_0_15 < 8u || step_0_15 >= 16u) {
        out5[0] = 'E'; out5[1] = 'r'; out5[2] = 'r'; out5[3] = ' ';
    } else {
        uint8_t idx = (uint8_t)(((step_0_15 - 8u) * 2u) + (bit_val & 1u));
        const char *src = &reworkd_ui_strs4[(uint32_t)idx * 4u];
        for (i = 0u; i < 4u; ++i) {
            out5[i] = src[i];
        }
    }
    out5[4] = '\0';
}

#ifndef REWORKD_TARGET_TMPM330
REWORKD_INIT_SEC const char *reworkd_glob_format_label(uint8_t step_0_15, uint8_t bit_val) {
    static char s_glob_label[5];
    reworkd_glob_format_buf(step_0_15, bit_val, s_glob_label);
    return s_glob_label;
}
#endif

REWORKD_INIT_SEC void reworkd_glob_ext_ui_entry(uint8_t step_0_15, uint8_t bit_val) {
    char buf[5];
    reworkd_glob_format_buf(step_0_15, bit_val, buf);
    reworkd_plat_display_7seg4(buf);
}

REWORKD_INIT_SEC REWORKD_USED void reworkd_glob_commit_entry(uint16_t new_flags) {
    uint8_t rw_bits = vb_flash_glob_get_reworkd_flags(new_flags);
    uint16_t merged = vb_flash_glob_set_reworkd_flags(new_flags, rw_bits);

    /* Keep stock bits from new_flags (user toggled in Global Menu) and safe mask */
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
    reworkd_init_lazy();
    if ((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u &&
        reworkd_plat_is_playing() == 0u) {
        s->glob_pending &= (uint8_t)(~REWORKD_PEND_FLASH_SAVE);
        reworkd_plat_flash_commit_all();
    }
}
