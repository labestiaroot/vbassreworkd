#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_ARP_SEC __attribute__((section(".reworkd.midi_voice_arp")))
#define REWORKD_RO_SEC  __attribute__((section(".rodata")))
#else
#define REWORKD_ARP_SEC
#define REWORKD_RO_SEC
#endif

REWORKD_RO_SEC static const int8_t reworkd_chord_intervals[8][3] = {
    { 0, 4, 7 },  /* Maj  */
    { 0, 3, 7 },  /* Min  */
    { 0, 2, 7 },  /* Sus2 */
    { 0, 5, 7 },  /* Sus4 */
    { 0, 4, 11 }, /* Maj7 */
    { 0, 3, 10 }, /* Min7 */
    { 0, 4, 10 }, /* Dom7 */
    { 0, 3, 6 }   /* Dim  */
};

REWORKD_RO_SEC static const uint8_t reworkd_arp_ppqn_table[6] = {
    24u, /* 1/4   */
    12u, /* 1/8   */
    8u,  /* 1/8T  */
    6u,  /* 1/16  */
    4u,  /* 1/16T */
    3u   /* 1/32  */
};

static REWORKD_ARP_SEC uint16_t reworkd_note_to_vco_q8(uint8_t vco_idx, uint8_t note, int16_t drift_q8);

static REWORKD_ARP_SEC uint8_t reworkd_clamp_note_i32(int32_t note) {
    if (note < 0) {
        return 0u;
    }
    if (note > 127) {
        return 127u;
    }
    return (uint8_t)note;
}

REWORKD_ARP_SEC void reworkd_arp_set_state(uint8_t new_state) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    s->arp_div = (uint8_t)((s->arp_div & (uint8_t)(~REWORKD_ARP_STATE_MASK)) |
                           (((uint8_t)(new_state & 0x07u)) << REWORKD_ARP_STATE_SHIFT));
}

REWORKD_ARP_SEC uint8_t reworkd_arp_get_state(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    return (uint8_t)((s->arp_div & REWORKD_ARP_STATE_MASK) >> REWORKD_ARP_STATE_SHIFT);
}

REWORKD_ARP_SEC uint8_t reworkd_arp_is_enabled(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    return ((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u) ? 1u : 0u;
}

REWORKD_ARP_SEC uint8_t reworkd_arp_step_ticks_for_current(void) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t div_idx = (uint8_t)(s->arp_div & REWORKD_ARP_DIV_MASK);
    uint8_t base = (div_idx < 6u) ? reworkd_arp_ppqn_table[div_idx] : 6u;
    uint16_t swing_pct;
    uint16_t two_steps;
    uint16_t even_ticks;
    uint16_t odd_ticks;

    if (s->seq_swing == 0u || base <= 1u) {
        return base;
    }

    swing_pct = (uint16_t)(50u + (((uint32_t)s->seq_swing * 25u) / 127u));
    if (swing_pct <= 50u) {
        return base;
    }
    two_steps = (uint16_t)((uint16_t)base * 2u);
    even_ticks = (uint16_t)(((uint32_t)base * (uint32_t)swing_pct + 25u) / 50u);
    if (even_ticks >= two_steps) {
        even_ticks = (uint16_t)(two_steps - 1u);
    }
    odd_ticks = (uint16_t)(two_steps - even_ticks);
    if (odd_ticks == 0u) {
        odd_ticks = 1u;
    }
    return ((s->arp_step_idx & 1u) == 0u) ? (uint8_t)even_ticks : (uint8_t)odd_ticks;
}

REWORKD_ARP_SEC uint8_t reworkd_arp_gate_ticks_for_step(uint8_t step_ticks) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t gate_pct = s->arp_gate;
    uint16_t g;

    if (gate_pct < 5u) {
        gate_pct = 5u;
    } else if (gate_pct > 100u) {
        gate_pct = 100u;
    }
    g = (uint16_t)(((uint32_t)step_ticks * (uint32_t)gate_pct + 50u) / 100u);
    if (g == 0u) {
        g = 1u;
    } else if (g > step_ticks) {
        g = step_ticks;
    }
    return (uint8_t)g;
}

static REWORKD_ARP_SEC void reworkd_arp_emit_active_off(reworkd_sram_t *s) {
    if (s->arp_active_note != REWORKD_NOTE_NONE) {
        uint8_t note = s->arp_active_note;
        uint8_t base_ch = reworkd_plat_get_base_channel();
        s->arp_active_note = REWORKD_NOTE_NONE;
        s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_GATE_HIGH_BIT);
        if (reworkd_voice_note_off(base_ch, note) == 0u) {
            uint8_t rel_mask = (uint8_t)(0x07u & (uint8_t)(~s->vco_mute_mask));
            s->vco_notes[0] = REWORKD_NOTE_NONE;
            s->vco_notes[1] = REWORKD_NOTE_NONE;
            s->vco_notes[2] = REWORKD_NOTE_NONE;
            if (rel_mask != 0u) {
                reworkd_plat_eg_note_off(rel_mask);
            }
        }
        if ((s->arp_cfg & REWORKD_ARP_CFG_TX_ECHO) != 0u) {
            reworkd_plat_midi_tx_note_off(base_ch, note);
        }
    }
}

static REWORKD_ARP_SEC void reworkd_arp_clear_queues(reworkd_sram_t *s) {
    uint8_t i;
    for (i = 0u; i < 16u; ++i) {
        s->arp_notes[i] = REWORKD_NOTE_NONE;
        s->arp_sorted[i] = REWORKD_NOTE_NONE;
    }
    s->arp_count = 0u;
    s->arp_step_idx = 0u;
    s->arp_tick_rem = 0u;
    s->arp_div &= (uint8_t)(~REWORKD_ARP_LATCHED_HOLD_BIT);
    s->arp_dir_oct &= (uint8_t)(~(REWORKD_ARP_DIR_DESC_BIT | REWORKD_ARP_CUR_OCT_MASK));
}

static REWORKD_ARP_SEC uint8_t reworkd_arp_pick_note(reworkd_sram_t *s, uint8_t *out_oct) {
    uint8_t octaves = (uint8_t)(((s->arp_cfg & REWORKD_ARP_CFG_OCT_MASK) >> REWORKD_ARP_CFG_OCT_SHIFT) + 1u);
    uint8_t mode = (uint8_t)((s->arp_cfg & REWORKD_ARP_CFG_MODE_MASK) >> REWORKD_ARP_CFG_MODE_SHIFT);
    uint16_t total = (uint16_t)s->arp_count * (uint16_t)octaves;
    uint16_t linear_idx = 0u;
    uint8_t oct_idx = 0u;
    uint8_t note_idx = 0u;
    uint8_t base_note;

    if (total == 0u) {
        *out_oct = 0u;
        return REWORKD_NOTE_NONE;
    }

    switch (mode) {
        case (uint8_t)VB_ARP_UP:
            linear_idx = (uint16_t)(s->arp_step_idx % total);
            oct_idx = (uint8_t)(linear_idx / s->arp_count);
            note_idx = (uint8_t)(linear_idx % s->arp_count);
            base_note = s->arp_sorted[note_idx];
            break;

        case (uint8_t)VB_ARP_DOWN:
            linear_idx = (uint16_t)(total - 1u - (s->arp_step_idx % total));
            oct_idx = (uint8_t)(linear_idx / s->arp_count);
            note_idx = (uint8_t)(linear_idx % s->arp_count);
            base_note = s->arp_sorted[note_idx];
            break;

        case (uint8_t)VB_ARP_UP_DOWN: {
            uint16_t cycle = (total > 1u) ? (uint16_t)(2u * total - 2u) : 1u;
            uint16_t pos = (uint16_t)(s->arp_step_idx % cycle);
            if (pos < total) {
                linear_idx = pos;
                s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_DIR_DESC_BIT);
            } else {
                linear_idx = (uint16_t)(cycle - pos);
                s->arp_dir_oct |= REWORKD_ARP_DIR_DESC_BIT;
            }
            oct_idx = (uint8_t)(linear_idx / s->arp_count);
            note_idx = (uint8_t)(linear_idx % s->arp_count);
            base_note = s->arp_sorted[note_idx];
            break;
        }

        case (uint8_t)VB_ARP_ORDER:
            linear_idx = (uint16_t)(s->arp_step_idx % total);
            oct_idx = (uint8_t)(linear_idx / s->arp_count);
            note_idx = (uint8_t)(linear_idx % s->arp_count);
            base_note = s->arp_notes[note_idx];
            break;

        case (uint8_t)VB_ARP_RANDOM:
        default:
            s->lfsr16 = reworkd_lfsr16_next(s->lfsr16);
            linear_idx = (uint16_t)(s->lfsr16 % total);
            oct_idx = (uint8_t)(linear_idx / s->arp_count);
            note_idx = (uint8_t)(linear_idx % s->arp_count);
            base_note = s->arp_sorted[note_idx];
            break;
    }

    s->arp_dir_oct = (uint8_t)((s->arp_dir_oct & (uint8_t)(~REWORKD_ARP_CUR_OCT_MASK)) |
                               ((oct_idx << REWORKD_ARP_CUR_OCT_SHIFT) & REWORKD_ARP_CUR_OCT_MASK));
    *out_oct = oct_idx;
    return reworkd_clamp_note_i32((int32_t)base_note + ((int32_t)oct_idx * 12));
}

static REWORKD_ARP_SEC void reworkd_arp_fire_step(reworkd_sram_t *s) {
    uint8_t oct_idx = 0u;
    uint8_t note = reworkd_arp_pick_note(s, &oct_idx);
    uint8_t step_ticks = reworkd_arp_step_ticks_for_current();
    uint8_t vel = reworkd_ext_get_last_vel(s);
    uint8_t base_ch = reworkd_plat_get_base_channel();
    uint8_t octaves = (uint8_t)(((s->arp_cfg & REWORKD_ARP_CFG_OCT_MASK) >> REWORKD_ARP_CFG_OCT_SHIFT) + 1u);
    uint8_t mode = (uint8_t)((s->arp_cfg & REWORKD_ARP_CFG_MODE_MASK) >> REWORKD_ARP_CFG_MODE_SHIFT);
    uint16_t total = (uint16_t)s->arp_count * (uint16_t)octaves;
    uint16_t cycle;
    uint8_t rec_active_now = 0u;
    (void)oct_idx;

    if (note == REWORKD_NOTE_NONE) {
        return;
    }
    if (vel == 0u) {
        vel = 100u;
    }

    if (reworkd_plat_is_playing() != 0u && reworkd_plat_is_rec_armed() != 0u) {
        if ((s->glob_pending & REWORKD_PEND_ARP_REC_ACTIVE) == 0u) {
            s->glob_pending |= REWORKD_PEND_ARP_REC_ACTIVE;
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
        }
        rec_active_now = 1u;
    }

    reworkd_arp_emit_active_off(s);

    s->arp_active_note = note;
    s->arp_tick_rem = step_ticks;
    s->arp_dir_oct |= REWORKD_ARP_GATE_HIGH_BIT;

    if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_LATCHED);
    } else {
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_GATE_ON);
    }

    if (reworkd_voice_note_on(base_ch, note, vel) == 0u) {
        int16_t drift_q8[3];
        uint8_t trig_mask = 0u;
        uint8_t i;

        reworkd_voice_compute_drift_q8(drift_q8);
        for (i = 0u; i < 3u; ++i) {
            if ((s->vco_mute_mask & (1u << i)) == 0u) {
                s->vco_notes[i] = note;
                reworkd_plat_trigger_vco_note_q8(
                    i,
                    reworkd_note_to_vco_q8(i, note, drift_q8[i]),
                    3u);
                trig_mask |= (uint8_t)(1u << i);
            } else {
                s->vco_notes[i] = REWORKD_NOTE_NONE;
            }
        }
        if (trig_mask != 0u) {
            reworkd_plat_eg_note_on(trig_mask, vel);
        }
    }
    if ((s->arp_cfg & REWORKD_ARP_CFG_TX_ECHO) != 0u) {
        reworkd_plat_midi_tx_note_on(base_ch, note, vel);
    }

    if (mode == (uint8_t)VB_ARP_UP_DOWN && total > 1u) {
        cycle = (uint16_t)(2u * total - 2u);
    } else {
        cycle = (total > 0u) ? total : 1u;
    }
    s->arp_step_idx = (uint8_t)(((uint16_t)s->arp_step_idx + 1u) % cycle);

    if (rec_active_now != 0u) {
        uint8_t done_steps = (uint8_t)(((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) >>
                                        REWORKD_ARP_REC_STEPS_SHIFT) + 1u);
        if (done_steps >= 16u) {
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
            reworkd_plat_seq_transport(2u);
            reworkd_arp_flush();
        } else {
            s->arp_dir_oct = (uint8_t)((s->arp_dir_oct & (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK)) |
                                       ((done_steps << REWORKD_ARP_REC_STEPS_SHIFT) &
                                        REWORKD_ARP_REC_STEPS_MASK));
        }
    }
}

REWORKD_ARP_SEC void reworkd_arp_reset_on_start(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_init_lazy();
    if (reworkd_arp_is_enabled() != 0u && s->arp_count > 0u) {
        s->arp_step_idx = 0u;
        s->arp_tick_rem = 0u;
        reworkd_arp_fire_step(s);
    }
}

REWORKD_ARP_SEC void reworkd_arp_stop(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_init_lazy();
    reworkd_arp_emit_active_off(s);
    s->arp_tick_rem = 0u;
    if (reworkd_arp_is_enabled() != 0u) {
        reworkd_arp_set_state((s->arp_count > 0u && (s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u)
                              ? (uint8_t)VB_ARP_STATE_LATCHED
                              : (uint8_t)VB_ARP_STATE_IDLE);
    }
}

REWORKD_ARP_SEC void reworkd_arp_flush(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_init_lazy();
    reworkd_arp_emit_active_off(s);
    reworkd_arp_clear_queues(s);
    reworkd_ext_set_held(s, 0u);
    reworkd_arp_set_state((reworkd_arp_is_enabled() != 0u)
                          ? (uint8_t)VB_ARP_STATE_IDLE
                          : (uint8_t)VB_ARP_STATE_DISABLED);
}

static REWORKD_ARP_SEC void reworkd_arp_insert_sorted(reworkd_sram_t *s, uint8_t note) {
    uint8_t i;
    uint8_t pos = s->arp_count;
    for (i = 0u; i < s->arp_count; ++i) {
        if (s->arp_sorted[i] > note) {
            pos = i;
            break;
        }
    }
    for (i = s->arp_count; i > pos; --i) {
        s->arp_sorted[i] = s->arp_sorted[i - 1u];
    }
    s->arp_sorted[pos] = note;
}

static REWORKD_ARP_SEC void reworkd_arp_remove_note(reworkd_sram_t *s, uint8_t note) {
    uint8_t i;
    uint8_t found = 0u;

    for (i = 0u; i < s->arp_count; ++i) {
        if (found == 0u && s->arp_notes[i] == note) {
            found = 1u;
        }
        if (found != 0u && (i + 1u) < s->arp_count) {
            s->arp_notes[i] = s->arp_notes[i + 1u];
        }
    }
    if (found == 0u) {
        return;
    }
    s->arp_notes[s->arp_count - 1u] = REWORKD_NOTE_NONE;

    found = 0u;
    for (i = 0u; i < s->arp_count; ++i) {
        if (found == 0u && s->arp_sorted[i] == note) {
            found = 1u;
        }
        if (found != 0u && (i + 1u) < s->arp_count) {
            s->arp_sorted[i] = s->arp_sorted[i + 1u];
        }
    }
    s->arp_sorted[s->arp_count - 1u] = REWORKD_NOTE_NONE;
    s->arp_count = (uint8_t)(s->arp_count - 1u);
}

REWORKD_ARP_SEC void reworkd_arp_note_on(uint8_t note, uint8_t vel) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t i;
    uint8_t present = 0u;
    uint8_t held = reworkd_ext_get_held(s);
    uint8_t was_idle;

    reworkd_init_lazy();
    if (note > 127u) {
        return;
    }
    if (vel == 0u) {
        reworkd_arp_note_off(note);
        return;
    }

    if ((s->arp_cfg & REWORKD_ARP_CFG_LATCH) != 0u &&
        (s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u &&
        held == 0u) {
        reworkd_arp_clear_queues(s);
    }

    was_idle = (s->arp_count == 0u) ? 1u : 0u;

    for (i = 0u; i < s->arp_count; ++i) {
        if (s->arp_notes[i] == note) {
            present = 1u;
            break;
        }
    }
    if (present == 0u && s->arp_count < 16u) {
        reworkd_arp_insert_sorted(s, note);
        s->arp_notes[s->arp_count] = note;
        s->arp_count = (uint8_t)(s->arp_count + 1u);
    }

    if (held < 16u) {
        reworkd_ext_set_held(s, (uint8_t)(held + 1u));
    }
    reworkd_ext_set_last_vel(s, vel);

    if (reworkd_arp_is_enabled() != 0u && was_idle != 0u && s->arp_count > 0u) {
        s->arp_step_idx = 0u;
        s->arp_tick_rem = 0u;
        reworkd_arp_fire_step(s);
    }
}

REWORKD_ARP_SEC void reworkd_arp_note_off(uint8_t note) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t held = reworkd_ext_get_held(s);

    reworkd_init_lazy();
    if (note > 127u) {
        return;
    }
    if (held > 0u) {
        held = (uint8_t)(held - 1u);
        reworkd_ext_set_held(s, held);
    }

    if ((s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u || reworkd_plat_is_playing() == 0u) {
        reworkd_arp_remove_note(s, note);
        if (s->arp_count == 0u) {
            reworkd_arp_emit_active_off(s);
            s->arp_step_idx = 0u;
            s->arp_tick_rem = 0u;
            if (reworkd_arp_is_enabled() != 0u) {
                reworkd_arp_set_state((uint8_t)VB_ARP_STATE_IDLE);
            }
        }
    } else if (held == 0u && s->arp_count > 0u && reworkd_arp_is_enabled() != 0u) {
        s->arp_div |= REWORKD_ARP_LATCHED_HOLD_BIT;
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_LATCHED);
    }
}

REWORKD_ARP_SEC void reworkd_arp_ppqn_tick(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t step_ticks;
    uint8_t gate_ticks;
    uint8_t elapsed;

    reworkd_init_lazy();

    if ((s->glob_pending & REWORKD_PEND_ARP_REC_ACTIVE) != 0u &&
        (reworkd_plat_is_playing() == 0u || reworkd_plat_is_rec_armed() == 0u)) {
        s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
        s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
    }
    if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u &&
        reworkd_plat_is_playing() == 0u) {
        reworkd_arp_flush();
        return;
    }

    if (reworkd_arp_is_enabled() == 0u) {
        reworkd_arp_emit_active_off(s);
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_DISABLED);
        return;
    }

    if (s->arp_count == 0u) {
        reworkd_arp_emit_active_off(s);
        s->arp_tick_rem = 0u;
        reworkd_arp_set_state((uint8_t)VB_ARP_STATE_IDLE);
        return;
    }

    if (s->arp_tick_rem == 0u) {
        reworkd_arp_fire_step(s);
        return;
    }

    s->arp_tick_rem = (uint8_t)(s->arp_tick_rem - 1u);
    step_ticks = reworkd_arp_step_ticks_for_current();
    gate_ticks = reworkd_arp_gate_ticks_for_step(step_ticks);
    elapsed = (step_ticks >= s->arp_tick_rem) ? (uint8_t)(step_ticks - s->arp_tick_rem) : step_ticks;

    if ((s->arp_dir_oct & REWORKD_ARP_GATE_HIGH_BIT) != 0u &&
        gate_ticks < step_ticks &&
        elapsed >= gate_ticks) {
        reworkd_arp_emit_active_off(s);
        if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) == 0u) {
            reworkd_arp_set_state((uint8_t)VB_ARP_STATE_GATE_OFF);
        }
    }

    if (s->arp_tick_rem == 0u) {
        reworkd_arp_fire_step(s);
    }
}

REWORKD_ARP_SEC void reworkd_arp_toggle_latch_ui(void) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    reworkd_init_lazy();
    s->arp_cfg ^= REWORKD_ARP_CFG_LATCH;
    if ((s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u && reworkd_ext_get_held(s) == 0u) {
        reworkd_arp_flush();
    }
    reworkd_plat_display_7seg4(((s->arp_cfg & REWORKD_ARP_CFG_LATCH) != 0u) ? "Ltc1" : "Ltc0");
}

/* ------------------------------------------------------------------------- */
/* 7 Voice Modes, VCO Octaves & Analog Drift                                 */
/* ------------------------------------------------------------------------- */

REWORKD_ARP_SEC void reworkd_voice_set_mode(uint8_t cc14_val) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t mode;

    reworkd_init_lazy();
    if (cc14_val <= 21u) {
        mode = (uint8_t)VB_VOICE_UNISON;
    } else if (cc14_val <= 42u) {
        mode = (uint8_t)VB_VOICE_POLY3;
    } else if (cc14_val <= 63u) {
        mode = (uint8_t)VB_VOICE_OCTAVE;
    } else if (cc14_val <= 85u) {
        mode = (uint8_t)VB_VOICE_FIFTH;
    } else if (cc14_val <= 106u) {
        mode = (uint8_t)VB_VOICE_CHORD;
    } else if (cc14_val <= 117u) {
        mode = (uint8_t)VB_VOICE_VCO_CYCLE;
    } else {
        mode = (uint8_t)VB_VOICE_MULTI_3CH;
    }
    s->voice_mode = mode;
}

REWORKD_ARP_SEC void reworkd_voice_set_chord_type(uint8_t cc15_val) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t ct = (uint8_t)((cc15_val >> 4u) & 0x07u);
    reworkd_init_lazy();
    s->voice_cursor = (uint8_t)((s->voice_cursor & (uint8_t)(~REWORKD_VC_CHORD_MASK)) |
                                ((ct << REWORKD_VC_CHORD_SHIFT) & REWORKD_VC_CHORD_MASK));
}

REWORKD_ARP_SEC void reworkd_voice_set_vco_oct(uint8_t vco_idx, uint8_t cc_val) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t code;
    uint8_t shift;
    uint8_t mask;
    uint8_t packed;

    if (vco_idx >= 3u) {
        return;
    }
    reworkd_init_lazy();
    if (cc_val <= 42u) {
        code = 0u; /* -1 oct */
    } else if (cc_val <= 84u) {
        code = 1u; /* 0 oct */
    } else {
        code = 2u; /* +1 oct */
    }
    shift = (uint8_t)(vco_idx * 2u);
    mask = (uint8_t)(0x03u << shift);
    packed = (uint8_t)s->vco_oct_packed;
    packed = (uint8_t)((packed & (uint8_t)(~mask)) | ((code << shift) & mask));
    s->vco_oct_packed = (int8_t)packed;
}

REWORKD_ARP_SEC int8_t reworkd_voice_get_vco_oct(uint8_t vco_idx) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t code;
    if (vco_idx >= 3u) {
        return 0;
    }
    code = (uint8_t)(((uint8_t)s->vco_oct_packed >> (vco_idx * 2u)) & 0x03u);
    if (code == 0u) {
        return -1;
    }
    if (code == 2u) {
        return 1;
    }
    return 0;
}

REWORKD_ARP_SEC void reworkd_voice_compute_chord_notes(uint8_t root_note, uint8_t out_vcos[3]) {
    const reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t ct = (uint8_t)((s->voice_cursor & REWORKD_VC_CHORD_MASK) >> REWORKD_VC_CHORD_SHIFT);
    uint8_t i;

    switch (s->voice_mode) {
        case (uint8_t)VB_VOICE_OCTAVE:
            out_vcos[0] = root_note;
            out_vcos[1] = reworkd_clamp_note_i32((int32_t)root_note + 12);
            out_vcos[2] = (root_note >= 12u) ? (uint8_t)(root_note - 12u) : root_note;
            break;

        case (uint8_t)VB_VOICE_FIFTH:
            out_vcos[0] = root_note;
            out_vcos[1] = reworkd_clamp_note_i32((int32_t)root_note + 7);
            out_vcos[2] = reworkd_clamp_note_i32((int32_t)root_note + 12);
            break;

        case (uint8_t)VB_VOICE_CHORD:
            for (i = 0u; i < 3u; ++i) {
                out_vcos[i] = reworkd_clamp_note_i32((int32_t)root_note +
                                                     (int32_t)reworkd_chord_intervals[ct & 0x07u][i]);
            }
            break;

        default:
            out_vcos[0] = root_note;
            out_vcos[1] = root_note;
            out_vcos[2] = root_note;
            break;
    }
}

REWORKD_ARP_SEC void reworkd_voice_compute_drift_q8(int16_t out_q8[3]) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t depth = reworkd_ext_get_drift(s);
    uint8_t i;

    if (depth == 0u || (s->lfo_cfg & REWORKD_LFO_DRIFT_EN_BIT) == 0u) {
        out_q8[0] = 0;
        out_q8[1] = 0;
        out_q8[2] = 0;
        return;
    }

    for (i = 0u; i < 3u; ++i) {
        int32_t raw_cents;
        int32_t q8;
        s->lfsr16 = reworkd_lfsr16_next(s->lfsr16);
        raw_cents = (int32_t)(s->lfsr16 % 31u) - 15; /* -15..+15 cents */
        q8 = (raw_cents * (int32_t)depth * 256) / (127 * 100);
        if (q8 > 39) {
            q8 = 39;
        } else if (q8 < -39) {
            q8 = -39;
        }
        out_q8[i] = (int16_t)q8;
    }
}

static REWORKD_ARP_SEC uint16_t reworkd_note_to_vco_q8(uint8_t vco_idx, uint8_t note, int16_t drift_q8) {
    int32_t shifted = ((int32_t)note + ((int32_t)reworkd_voice_get_vco_oct(vco_idx) * 12)) * 256;
    shifted += (int32_t)drift_q8;
    if (shifted < 0) {
        shifted = 0;
    } else if (shifted > (127 * 256)) {
        shifted = 127 * 256;
    }
    return (uint16_t)shifted;
}

static REWORKD_ARP_SEC uint8_t reworkd_pick_poly3_slot(reworkd_sram_t *s, uint8_t note) {
    uint8_t i;
    uint8_t min_note = 0xFFu;
    uint8_t root_slot = 0xFFu;
    uint8_t cursor = (uint8_t)(s->voice_cursor & REWORKD_VC_CURSOR_MASK);

    for (i = 0u; i < 3u; ++i) {
        if (s->vco_notes[i] == note) {
            return i;
        }
    }
    for (i = 0u; i < 3u; ++i) {
        uint8_t slot = (uint8_t)((cursor + i) % 3u);
        if (s->vco_notes[slot] == REWORKD_NOTE_NONE &&
            (s->vco_mute_mask & (1u << slot)) == 0u) {
            s->voice_cursor = (uint8_t)((s->voice_cursor & (uint8_t)(~REWORKD_VC_CURSOR_MASK)) |
                                        ((slot + 1u) % 3u));
            return slot;
        }
    }
    /* Smart voice stealing: preserve lowest root note */
    for (i = 0u; i < 3u; ++i) {
        if (s->vco_notes[i] < min_note) {
            min_note = s->vco_notes[i];
            root_slot = i;
        }
    }
    for (i = 0u; i < 3u; ++i) {
        uint8_t slot = (uint8_t)((cursor + i) % 3u);
        if (slot != root_slot) {
            s->voice_cursor = (uint8_t)((s->voice_cursor & (uint8_t)(~REWORKD_VC_CURSOR_MASK)) |
                                        ((slot + 1u) % 3u));
            return slot;
        }
    }
    return 0u;
}

REWORKD_ARP_SEC uint8_t reworkd_voice_note_on(uint8_t rx_ch, uint8_t note, uint8_t vel) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t base_ch = reworkd_plat_get_base_channel();
    int16_t drift_q8[3];
    uint8_t prev_active;
    uint8_t trig_mask = 0u;
    uint8_t i;

    reworkd_init_lazy();
    if (vel == 0u) {
        return reworkd_voice_note_off(rx_ch, note);
    }

    if (s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH) {
        uint8_t ch_off = (uint8_t)((rx_ch + 16u - base_ch) % 16u);
        if (ch_off >= 3u) {
            return 0u;
        }
        reworkd_plat_reset_apo();
        reworkd_dsp_on_note_on(note, vel);
        if ((s->vco_mute_mask & (1u << ch_off)) != 0u) {
            return 1u;
        }
        reworkd_voice_compute_drift_q8(drift_q8);
        prev_active = (s->vco_notes[ch_off] != REWORKD_NOTE_NONE) ? 1u : 0u;
        s->vco_notes[ch_off] = note;
        reworkd_plat_trigger_vco_note_q8(ch_off,
                                         reworkd_note_to_vco_q8(ch_off, note, drift_q8[ch_off]),
                                         3u);
        if ((s->voice_cursor & REWORKD_VC_TRIG_MULTI_BIT) != 0u || prev_active == 0u) {
            reworkd_plat_eg_note_on((uint8_t)(1u << ch_off), vel);
        }
        return 1u;
    }

    if (rx_ch != base_ch) {
        return 0u;
    }

    reworkd_plat_reset_apo();
    reworkd_dsp_on_note_on(note, vel);

    if (s->voice_mode == (uint8_t)VB_VOICE_UNISON) {
        s->vco_notes[0] = note;
        s->vco_notes[1] = note;
        s->vco_notes[2] = note;
        /* Signal caller to allow stock 16-note LIFO + FUN_00005374 */
        return 0u;
    }

    reworkd_voice_compute_drift_q8(drift_q8);
    prev_active = (uint8_t)((s->vco_notes[0] != REWORKD_NOTE_NONE) ||
                            (s->vco_notes[1] != REWORKD_NOTE_NONE) ||
                            (s->vco_notes[2] != REWORKD_NOTE_NONE));

    if (s->voice_mode == (uint8_t)VB_VOICE_POLY3) {
        uint8_t slot = reworkd_pick_poly3_slot(s, note);
        if ((s->vco_mute_mask & (1u << slot)) == 0u) {
            s->vco_notes[slot] = note;
            reworkd_plat_trigger_vco_note_q8(slot,
                                             reworkd_note_to_vco_q8(slot, note, drift_q8[slot]),
                                             3u);
            trig_mask = (uint8_t)(1u << slot);
        }
    } else if (s->voice_mode == (uint8_t)VB_VOICE_VCO_CYCLE) {
        uint8_t slot = (uint8_t)((s->voice_cursor & REWORKD_VC_CURSOR_MASK) % 3u);
        s->voice_cursor = (uint8_t)((s->voice_cursor & (uint8_t)(~REWORKD_VC_CURSOR_MASK)) |
                                    ((slot + 1u) % 3u));
        if ((s->vco_mute_mask & (1u << slot)) == 0u) {
            s->vco_notes[slot] = note;
            reworkd_plat_trigger_vco_note_q8(slot,
                                             reworkd_note_to_vco_q8(slot, note, drift_q8[slot]),
                                             3u);
            trig_mask = (uint8_t)(1u << slot);
        }
    } else {
        uint8_t vcos[3];
        reworkd_voice_compute_chord_notes(note, vcos);
        for (i = 0u; i < 3u; ++i) {
            if ((s->vco_mute_mask & (1u << i)) == 0u) {
                s->vco_notes[i] = vcos[i];
                reworkd_plat_trigger_vco_note_q8(i,
                                                 reworkd_note_to_vco_q8(i, vcos[i], drift_q8[i]),
                                                 3u);
                trig_mask |= (uint8_t)(1u << i);
            } else {
                s->vco_notes[i] = REWORKD_NOTE_NONE;
            }
        }
    }

    if (trig_mask != 0u) {
        if ((s->voice_cursor & REWORKD_VC_TRIG_MULTI_BIT) != 0u || prev_active == 0u) {
            reworkd_plat_eg_note_on(trig_mask, vel);
        } else {
            reworkd_plat_eg_note_on(trig_mask, 0u);
        }
    }
    return 1u;
}

REWORKD_ARP_SEC uint8_t reworkd_voice_note_off(uint8_t rx_ch, uint8_t note) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t base_ch = reworkd_plat_get_base_channel();
    uint8_t rel_mask = 0u;
    uint8_t i;

    reworkd_init_lazy();

    if (s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH) {
        uint8_t ch_off = (uint8_t)((rx_ch + 16u - base_ch) % 16u);
        if (ch_off >= 3u) {
            return 0u;
        }
        if (s->vco_notes[ch_off] == note) {
            s->vco_notes[ch_off] = REWORKD_NOTE_NONE;
            reworkd_plat_eg_note_off((uint8_t)(1u << ch_off));
        }
        if (s->vco_notes[0] == REWORKD_NOTE_NONE &&
            s->vco_notes[1] == REWORKD_NOTE_NONE &&
            s->vco_notes[2] == REWORKD_NOTE_NONE) {
            reworkd_dsp_on_note_off();
        }
        return 1u;
    }

    if (rx_ch != base_ch) {
        return 0u;
    }

    if (s->voice_mode == (uint8_t)VB_VOICE_UNISON) {
        if (s->vco_notes[0] == note) {
            s->vco_notes[0] = REWORKD_NOTE_NONE;
            s->vco_notes[1] = REWORKD_NOTE_NONE;
            s->vco_notes[2] = REWORKD_NOTE_NONE;
        }
        reworkd_dsp_on_note_off();
        return 0u;
    }

    if (s->voice_mode == (uint8_t)VB_VOICE_POLY3 ||
        s->voice_mode == (uint8_t)VB_VOICE_VCO_CYCLE) {
        for (i = 0u; i < 3u; ++i) {
            if (s->vco_notes[i] == note) {
                s->vco_notes[i] = REWORKD_NOTE_NONE;
                rel_mask |= (uint8_t)(1u << i);
            }
        }
    } else {
        if (s->vco_notes[0] == note) {
            s->vco_notes[0] = REWORKD_NOTE_NONE;
            s->vco_notes[1] = REWORKD_NOTE_NONE;
            s->vco_notes[2] = REWORKD_NOTE_NONE;
            rel_mask = 0x07u;
        }
    }

    if (rel_mask != 0u) {
        reworkd_plat_eg_note_off(rel_mask);
    }
    if (s->vco_notes[0] == REWORKD_NOTE_NONE &&
        s->vco_notes[1] == REWORKD_NOTE_NONE &&
        s->vco_notes[2] == REWORKD_NOTE_NONE) {
        reworkd_dsp_on_note_off();
    }
    return 1u;
}

REWORKD_ARP_SEC uint8_t reworkd_vco_assign_hook(uint32_t vco_idx, uint32_t note_q8,
                                                uint32_t mode_flags) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t base_note;
    uint8_t target_note;
    int16_t drift_q8[3];
    uint16_t effective_q8;

    reworkd_init_lazy();
    if (vco_idx >= 3u) {
        return 0u;
    }
    if ((s->vco_mute_mask & (1u << vco_idx)) != 0u) {
        return 0u;
    }

    base_note = (uint8_t)((note_q8 >> 8u) & 0x7Fu);
    if (vco_idx == 0u) {
        uint8_t vcos[3];
        reworkd_voice_compute_chord_notes(base_note, vcos);
        s->vco_notes[0] = vcos[0];
        s->vco_notes[1] = vcos[1];
        s->vco_notes[2] = vcos[2];
    }

    target_note = (s->vco_notes[vco_idx] <= 127u) ? s->vco_notes[vco_idx] : base_note;
    reworkd_voice_compute_drift_q8(drift_q8);
    effective_q8 = reworkd_note_to_vco_q8((uint8_t)vco_idx, target_note, drift_q8[vco_idx]);
    reworkd_plat_trigger_vco_note_q8((uint8_t)vco_idx, effective_q8, (uint8_t)mode_flags);
    return 1u;
}

REWORKD_ARP_SEC uint8_t reworkd_touch_arp_ingest(uint16_t touch_mask, uint16_t prev_mask,
                                                 uint8_t ui_mode) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    uint8_t arp_on;
    uint8_t poly_touch;
    uint16_t pressed;
    uint16_t released;
    uint8_t oct;
    uint8_t k;

    reworkd_init_lazy();

    arp_on = reworkd_arp_is_enabled();
    poly_touch = (uint8_t)(s->voice_mode != (uint8_t)VB_VOICE_UNISON &&
                           s->voice_mode != (uint8_t)VB_VOICE_MULTI_3CH);

    /* Only intercept touch keyboard for arpeggiator/paraphonic in Play mode (0x00) */
    if ((arp_on == 0u && poly_touch == 0u) || ui_mode != 0x00u) {
        return 0u;
    }

    oct = (uint8_t)(reworkd_plat_get_touch_octave() & 0x07u);
    {
        uint8_t prev_oct = (uint8_t)((s->glob_pending & REWORKD_PEND_TOUCH_OCT_MASK) >>
                                     REWORKD_PEND_TOUCH_OCT_SHIFT);
        if (prev_mask != 0u && oct != prev_oct) {
            uint8_t base_ch = reworkd_plat_get_base_channel();
            for (k = 0u; k < 16u; ++k) {
                uint16_t bit = (uint16_t)(1u << k);
                if ((prev_mask & bit) != 0u) {
                    uint8_t old_note = reworkd_clamp_note_i32(21 + ((int32_t)prev_oct * 12) + (int32_t)k);
                    if (arp_on != 0u) {
                        reworkd_arp_note_off(old_note);
                    } else {
                        reworkd_voice_note_off(base_ch, old_note);
                    }
                }
            }
            prev_mask = 0u;
        }
    }
    s->glob_pending = (uint8_t)((s->glob_pending & (uint8_t)(~REWORKD_PEND_TOUCH_OCT_MASK)) |
                                ((oct << REWORKD_PEND_TOUCH_OCT_SHIFT) & REWORKD_PEND_TOUCH_OCT_MASK));

    pressed = (uint16_t)(touch_mask & (uint16_t)(~prev_mask));
    released = (uint16_t)(prev_mask & (uint16_t)(~touch_mask));

    if (arp_on != 0u && pressed != 0u &&
        reworkd_plat_is_playing() == 0u && reworkd_plat_is_rec_armed() != 0u) {
        reworkd_plat_seq_transport(1u);
    }

    if (arp_on != 0u) {
        for (k = 0u; k < 16u; ++k) {
            uint16_t bit = (uint16_t)(1u << k);
            uint8_t midi_note = reworkd_clamp_note_i32(21 + ((int32_t)oct * 12) + (int32_t)k);
            if ((pressed & bit) != 0u) {
                reworkd_arp_note_on(midi_note, 127u);
            }
            if ((released & bit) != 0u) {
                reworkd_arp_note_off(midi_note);
            }
        }
    } else {
        uint8_t base_ch = reworkd_plat_get_base_channel();
        for (k = 0u; k < 16u; ++k) {
            uint16_t bit = (uint16_t)(1u << k);
            if ((released & bit) != 0u) {
                uint8_t midi_note = reworkd_clamp_note_i32(21 + ((int32_t)oct * 12) + (int32_t)k);
                reworkd_voice_note_off(base_ch, midi_note);
            }
        }
        for (k = 0u; k < 16u; ++k) {
            uint16_t bit = (uint16_t)(1u << k);
            if ((pressed & bit) != 0u) {
                uint8_t midi_note = reworkd_clamp_note_i32(21 + ((int32_t)oct * 12) + (int32_t)k);
                reworkd_voice_note_on(base_ch, midi_note, 127u);
            }
        }
    }

    if (touch_mask != 0u) {
        s->glob_pending |= REWORKD_PEND_TOUCH_ACTIVE;
    } else {
        s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE);
    }
    reworkd_plat_reset_apo();
    return 1u;
}
