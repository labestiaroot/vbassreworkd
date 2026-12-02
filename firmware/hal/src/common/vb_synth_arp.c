#include "vb_internal.h"

static uint16_t vb_arp_base_ticks(uint8_t div) {
    switch (div) {
        case VB_ARP_DIV_1_4:   return 24u;
        case VB_ARP_DIV_1_8:   return 12u;
        case VB_ARP_DIV_1_8T:  return 8u;
        case VB_ARP_DIV_1_16:  return 6u;
        case VB_ARP_DIV_1_16T: return 4u;
        case VB_ARP_DIV_1_32:  return 3u;
        default:               return 6u;
    }
}

static uint16_t vb_arp_compute_step_ticks(uint8_t div, uint8_t swing_pct, uint8_t step_idx) {
    uint16_t base = vb_arp_base_ticks(div);
    uint16_t even_ticks;
    uint16_t odd_ticks;
    uint16_t two_steps;

    if (swing_pct <= 50u || base <= 1u) {
        return base;
    }
    two_steps = (uint16_t)(base * 2u);
    even_ticks = (uint16_t)(((uint32_t)base * (uint32_t)swing_pct + 25u) / 50u);
    if (even_ticks >= two_steps) {
        even_ticks = (uint16_t)(two_steps - 1u);
    }
    odd_ticks = (uint16_t)(two_steps - even_ticks);
    if (odd_ticks == 0u) {
        odd_ticks = 1u;
    }
    return ((step_idx & 1u) == 0u) ? even_ticks : odd_ticks;
}

static void vb_arp_clear_buffers(vb_arp_engine_t *arp) {
    vb_memset_u8(arp->notes_order, VB_ARP_NOTE_NONE, sizeof(arp->notes_order));
    vb_memset_u8(arp->notes_sorted, VB_ARP_NOTE_NONE, sizeof(arp->notes_sorted));
    vb_memzero(arp->notes_vel, sizeof(arp->notes_vel));
    arp->count = 0u;
    arp->step_idx = 0u;
    arp->tick_in_step = 0u;
    arp->latched_holding = 0u;
}

static void vb_arp_insert_sorted(vb_arp_engine_t *arp, uint8_t note) {
    uint8_t i;
    uint8_t pos = arp->count;
    for (i = 0u; i < arp->count; ++i) {
        if (arp->notes_sorted[i] > note) {
            pos = i;
            break;
        }
    }
    for (i = arp->count; i > pos; --i) {
        arp->notes_sorted[i] = arp->notes_sorted[i - 1u];
    }
    arp->notes_sorted[pos] = note;
}

static void vb_arp_remove_note_from_arrays(vb_arp_engine_t *arp, uint8_t note) {
    uint8_t i;
    uint8_t found = 0u;
    for (i = 0u; i < arp->count; ++i) {
        if (found == 0u && arp->notes_order[i] == note) {
            found = 1u;
        }
        if (found != 0u && (i + 1u) < arp->count) {
            arp->notes_order[i] = arp->notes_order[i + 1u];
            arp->notes_vel[i] = arp->notes_vel[i + 1u];
        }
    }
    if (found != 0u) {
        arp->notes_order[arp->count - 1u] = VB_ARP_NOTE_NONE;
        arp->notes_vel[arp->count - 1u] = 0u;

        found = 0u;
        for (i = 0u; i < arp->count; ++i) {
            if (found == 0u && arp->notes_sorted[i] == note) {
                found = 1u;
            }
            if (found != 0u && (i + 1u) < arp->count) {
                arp->notes_sorted[i] = arp->notes_sorted[i + 1u];
            }
        }
        arp->notes_sorted[arp->count - 1u] = VB_ARP_NOTE_NONE;
        arp->count = (uint8_t)(arp->count - 1u);
    }
}

vb_status_t vb_arp_init(vb_arp_engine_t *arp) {
    if (arp == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(arp, sizeof(*arp));
    arp->cfg.enable = 0u;
    arp->cfg.mode = VB_ARP_UP;
    arp->cfg.octaves = 1u;
    arp->cfg.div = VB_ARP_DIV_1_16;
    arp->cfg.latch = 0u;
    arp->cfg.tx_echo = 0u;
    arp->cfg.gate_pct = 50u;
    arp->cfg.swing_pct = 50u;
    arp->state = VB_ARP_STATE_DISABLED;
    arp->active_note = VB_ARP_NOTE_NONE;
    arp->lfsr16 = 0xACE1u;
    vb_memset_u8(arp->notes_order, VB_ARP_NOTE_NONE, sizeof(arp->notes_order));
    vb_memset_u8(arp->notes_sorted, VB_ARP_NOTE_NONE, sizeof(arp->notes_sorted));
    vb_memset_u8(arp->held_notes, VB_ARP_NOTE_NONE, sizeof(arp->held_notes));
    return VB_OK;
}

vb_status_t vb_arp_configure(vb_arp_engine_t *arp, const vb_arp_config_t *cfg) {
    uint8_t oct;
    uint8_t gate;
    uint8_t swing;

    if (arp == NULL || cfg == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (cfg->mode > VB_ARP_RANDOM || cfg->div > VB_ARP_DIV_1_32) {
        return VB_ERR_INVALID_ARG;
    }

    oct = cfg->octaves;
    if (oct < 1u) {
        oct = 1u;
    } else if (oct > 4u) {
        oct = 4u;
    }

    gate = cfg->gate_pct;
    if (gate < 5u) {
        gate = 5u;
    } else if (gate > 100u) {
        gate = 100u;
    }

    swing = cfg->swing_pct;
    if (swing < 50u) {
        swing = 50u;
    } else if (swing > 75u) {
        swing = 75u;
    }

    arp->cfg.enable = (cfg->enable != 0u) ? 1u : 0u;
    arp->cfg.mode = cfg->mode;
    arp->cfg.octaves = oct;
    arp->cfg.div = cfg->div;
    arp->cfg.latch = (cfg->latch != 0u) ? 1u : 0u;
    arp->cfg.tx_echo = (cfg->tx_echo != 0u) ? 1u : 0u;
    arp->cfg.gate_pct = gate;
    arp->cfg.swing_pct = swing;

    if (arp->cfg.enable == 0u) {
        arp->state = VB_ARP_STATE_DISABLED;
        vb_arp_clear_buffers(arp);
        vb_memset_u8(arp->held_notes, VB_ARP_NOTE_NONE, sizeof(arp->held_notes));
        arp->held_count = 0u;
    } else {
        if (arp->cfg.latch == 0u && arp->latched_holding != 0u) {
            vb_arp_clear_buffers(arp);
        }
        if (arp->state == VB_ARP_STATE_DISABLED) {
            arp->state = (arp->count > 0u) ? VB_ARP_STATE_GATE_ON : VB_ARP_STATE_IDLE;
            arp->tick_in_step = 0u;
        }
    }

    return VB_OK;
}

vb_status_t vb_arp_note_on(vb_arp_engine_t *arp, uint8_t note, uint8_t vel) {
    uint8_t i;
    uint8_t already_held = 0u;
    uint8_t in_arp = 0u;

    if (arp == NULL || note > 127u || vel > 127u) {
        return VB_ERR_INVALID_ARG;
    }
    if (vel == 0u) {
        return vb_arp_note_off(arp, note);
    }

    /* If latched notes were held after key release, new chord replaces them */
    if (arp->cfg.latch != 0u && arp->latched_holding != 0u && arp->held_count == 0u) {
        vb_arp_clear_buffers(arp);
    }

    for (i = 0u; i < arp->held_count; ++i) {
        if (arp->held_notes[i] == note) {
            already_held = 1u;
            break;
        }
    }
    if (already_held == 0u) {
        if (arp->held_count >= VB_ARP_MAX_NOTES) {
            return VB_ERR_BUFFER_FULL;
        }
        arp->held_notes[arp->held_count] = note;
        arp->held_count = (uint8_t)(arp->held_count + 1u);
    }

    for (i = 0u; i < arp->count; ++i) {
        if (arp->notes_order[i] == note) {
            in_arp = 1u;
            arp->notes_vel[i] = vel;
            break;
        }
    }
    if (in_arp == 0u) {
        if (arp->count >= VB_ARP_MAX_NOTES) {
            return VB_ERR_BUFFER_FULL;
        }
        vb_arp_insert_sorted(arp, note);
        arp->notes_order[arp->count] = note;
        arp->notes_vel[arp->count] = vel;
        arp->count = (uint8_t)(arp->count + 1u);
    }

    arp->last_velocity = vel;
    if (arp->cfg.enable != 0u && arp->state == VB_ARP_STATE_IDLE) {
        arp->step_idx = 0u;
        arp->tick_in_step = 0u;
        arp->state = VB_ARP_STATE_GATE_ON;
    }
    return VB_OK;
}

vb_status_t vb_arp_note_off(vb_arp_engine_t *arp, uint8_t note) {
    uint8_t i;
    uint8_t found = 0u;

    if (arp == NULL || note > 127u) {
        return VB_ERR_INVALID_ARG;
    }

    for (i = 0u; i < arp->held_count; ++i) {
        if (found == 0u && arp->held_notes[i] == note) {
            found = 1u;
        }
        if (found != 0u && (i + 1u) < arp->held_count) {
            arp->held_notes[i] = arp->held_notes[i + 1u];
        }
    }
    if (found != 0u) {
        arp->held_notes[arp->held_count - 1u] = VB_ARP_NOTE_NONE;
        arp->held_count = (uint8_t)(arp->held_count - 1u);
    }

    if (arp->cfg.latch == 0u) {
        vb_arp_remove_note_from_arrays(arp, note);
        if (arp->count == 0u && arp->cfg.enable != 0u) {
            arp->state = VB_ARP_STATE_IDLE;
            arp->tick_in_step = 0u;
            arp->step_idx = 0u;
        }
    } else {
        if (arp->held_count == 0u && arp->count > 0u && arp->cfg.enable != 0u) {
            arp->latched_holding = 1u;
            arp->state = VB_ARP_STATE_LATCHED;
        }
    }

    return VB_OK;
}

static uint8_t vb_arp_lookup_vel_for_note(const vb_arp_engine_t *arp, uint8_t base_note) {
    uint8_t i;
    for (i = 0u; i < arp->count; ++i) {
        if (arp->notes_order[i] == base_note) {
            return (arp->notes_vel[i] != 0u) ? arp->notes_vel[i] : 100u;
        }
    }
    return (arp->last_velocity != 0u) ? arp->last_velocity : 100u;
}

static void vb_arp_pick_step(vb_arp_engine_t *arp, uint8_t *out_note, uint8_t *out_vel,
                             uint8_t *out_oct) {
    uint16_t total = (uint16_t)arp->count * (uint16_t)arp->cfg.octaves;
    uint16_t linear_idx = 0u;
    uint8_t note_idx = 0u;
    uint8_t oct_idx = 0u;
    uint8_t base_note;
    uint16_t transposed;

    if (total == 0u) {
        *out_note = VB_ARP_NOTE_NONE;
        *out_vel = 0u;
        *out_oct = 0u;
        return;
    }

    switch (arp->cfg.mode) {
        case VB_ARP_UP:
            linear_idx = (uint16_t)(arp->step_idx % total);
            oct_idx = (uint8_t)(linear_idx / arp->count);
            note_idx = (uint8_t)(linear_idx % arp->count);
            base_note = arp->notes_sorted[note_idx];
            break;

        case VB_ARP_DOWN:
            linear_idx = (uint16_t)(total - 1u - (arp->step_idx % total));
            oct_idx = (uint8_t)(linear_idx / arp->count);
            note_idx = (uint8_t)(linear_idx % arp->count);
            base_note = arp->notes_sorted[note_idx];
            break;

        case VB_ARP_UP_DOWN: {
            uint16_t cycle = (total > 1u) ? (uint16_t)(2u * total - 2u) : 1u;
            uint16_t pos = (uint16_t)(arp->step_idx % cycle);
            linear_idx = (pos < total) ? pos : (uint16_t)(cycle - pos);
            oct_idx = (uint8_t)(linear_idx / arp->count);
            note_idx = (uint8_t)(linear_idx % arp->count);
            base_note = arp->notes_sorted[note_idx];
            break;
        }

        case VB_ARP_ORDER:
            linear_idx = (uint16_t)(arp->step_idx % total);
            oct_idx = (uint8_t)(linear_idx / arp->count);
            note_idx = (uint8_t)(linear_idx % arp->count);
            base_note = arp->notes_order[note_idx];
            break;

        case VB_ARP_RANDOM:
        default:
            arp->lfsr16 = vb_lfsr16_next(arp->lfsr16);
            linear_idx = (uint16_t)(arp->lfsr16 % total);
            oct_idx = (uint8_t)(linear_idx / arp->count);
            note_idx = (uint8_t)(linear_idx % arp->count);
            base_note = arp->notes_sorted[note_idx];
            break;
    }

    transposed = (uint16_t)base_note + (uint16_t)oct_idx * 12u;
    if (transposed > 127u) {
        transposed = 127u;
    }
    *out_note = (uint8_t)transposed;
    *out_vel = vb_arp_lookup_vel_for_note(arp, base_note);
    *out_oct = oct_idx;
}

vb_status_t vb_arp_tick(vb_arp_engine_t *arp, vb_arp_event_t *out_ev) {
    uint16_t total;
    uint16_t cycle;

    if (arp == NULL || out_ev == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(out_ev, sizeof(*out_ev));

    if (arp->cfg.enable == 0u || arp->state == VB_ARP_STATE_DISABLED) {
        if (arp->active_note != VB_ARP_NOTE_NONE) {
            out_ev->has_note_off = 1u;
            out_ev->note_off = arp->active_note;
            out_ev->tx_echo = arp->cfg.tx_echo;
            arp->active_note = VB_ARP_NOTE_NONE;
            arp->gate_is_high = 0u;
        }
        return VB_OK;
    }

    if (arp->count == 0u) {
        if (arp->active_note != VB_ARP_NOTE_NONE) {
            out_ev->has_note_off = 1u;
            out_ev->note_off = arp->active_note;
            out_ev->tx_echo = arp->cfg.tx_echo;
            arp->active_note = VB_ARP_NOTE_NONE;
            arp->gate_is_high = 0u;
        }
        arp->state = VB_ARP_STATE_IDLE;
        arp->tick_in_step = 0u;
        return VB_OK;
    }

    if (arp->tick_in_step == 0u) {
        uint8_t note = VB_ARP_NOTE_NONE;
        uint8_t vel = 100u;
        uint8_t oct = 0u;
        uint16_t g_ticks;

        arp->step_ticks = vb_arp_compute_step_ticks(arp->cfg.div, arp->cfg.swing_pct, arp->step_idx);
        g_ticks = (uint16_t)(((uint32_t)arp->step_ticks * (uint32_t)arp->cfg.gate_pct + 50u) / 100u);
        if (g_ticks == 0u) {
            g_ticks = 1u;
        } else if (g_ticks > arp->step_ticks) {
            g_ticks = arp->step_ticks;
        }
        arp->gate_ticks = g_ticks;

        vb_arp_pick_step(arp, &note, &vel, &oct);

        if (arp->active_note != VB_ARP_NOTE_NONE) {
            out_ev->has_note_off = 1u;
            out_ev->note_off = arp->active_note;
        }
        out_ev->has_note_on = 1u;
        out_ev->note_on = note;
        out_ev->velocity = vel;
        out_ev->tx_echo = arp->cfg.tx_echo;
        out_ev->step_index = arp->step_idx;
        out_ev->octave_offset = oct;

        arp->active_note = note;
        arp->gate_is_high = 1u;
        if (arp->latched_holding != 0u) {
            arp->state = VB_ARP_STATE_LATCHED;
        } else {
            arp->state = VB_ARP_STATE_GATE_ON;
        }
    }

    arp->tick_in_step = (uint16_t)(arp->tick_in_step + 1u);

    if (arp->gate_is_high != 0u &&
        arp->tick_in_step >= arp->gate_ticks &&
        arp->gate_ticks < arp->step_ticks) {
        if (arp->active_note != VB_ARP_NOTE_NONE) {
            out_ev->has_note_off = 1u;
            out_ev->note_off = arp->active_note;
            out_ev->tx_echo = arp->cfg.tx_echo;
            arp->active_note = VB_ARP_NOTE_NONE;
        }
        arp->gate_is_high = 0u;
        if (arp->latched_holding == 0u) {
            arp->state = VB_ARP_STATE_GATE_OFF;
        }
    }

    if (arp->tick_in_step >= arp->step_ticks) {
        arp->tick_in_step = 0u;
        total = (uint16_t)arp->count * (uint16_t)arp->cfg.octaves;
        if (arp->cfg.mode == VB_ARP_UP_DOWN && total > 1u) {
            cycle = (uint16_t)(2u * total - 2u);
        } else {
            cycle = (total > 0u) ? total : 1u;
        }
        arp->step_idx = (uint8_t)(((uint16_t)arp->step_idx + 1u) % cycle);
    }

    return VB_OK;
}

vb_status_t vb_arp_flush(vb_arp_engine_t *arp, vb_arp_event_t *out_ev) {
    if (arp == NULL || out_ev == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(out_ev, sizeof(*out_ev));

    if (arp->active_note != VB_ARP_NOTE_NONE) {
        out_ev->has_note_off = 1u;
        out_ev->note_off = arp->active_note;
        out_ev->tx_echo = arp->cfg.tx_echo;
        arp->active_note = VB_ARP_NOTE_NONE;
    }
    arp->gate_is_high = 0u;
    vb_arp_clear_buffers(arp);
    vb_memset_u8(arp->held_notes, VB_ARP_NOTE_NONE, sizeof(arp->held_notes));
    arp->held_count = 0u;
    arp->state = (arp->cfg.enable != 0u) ? VB_ARP_STATE_IDLE : VB_ARP_STATE_DISABLED;
    return VB_OK;
}
