#include "vb_internal.h"

static const int8_t vb_chord_intervals[8][3] = {
    { 0, 4, 7 },  /* VB_CHORD_MAJ  */
    { 0, 3, 7 },  /* VB_CHORD_MIN  */
    { 0, 2, 7 },  /* VB_CHORD_SUS2 */
    { 0, 5, 7 },  /* VB_CHORD_SUS4 */
    { 0, 4, 11 }, /* VB_CHORD_MAJ7 */
    { 0, 3, 10 }, /* VB_CHORD_MIN7 */
    { 0, 4, 10 }, /* VB_CHORD_DOM7 */
    { 0, 3, 6 }   /* VB_CHORD_DIM  */
};

static uint8_t vb_clamp_note_i32(int32_t note) {
    if (note < 0) {
        return 0u;
    }
    if (note > 127) {
        return 127u;
    }
    return (uint8_t)note;
}

vb_status_t vb_voice_init(vb_voice_alloc_t *alloc, uint8_t base_channel,
                          vb_trigger_mode_t trig_mode, vb_chord_type_t chord_type) {
    if (alloc == NULL || base_channel >= 16u ||
        trig_mode > VB_TRIG_MULTI || chord_type > VB_CHORD_DIM) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(alloc, sizeof(*alloc));
    alloc->base_channel = base_channel;
    alloc->active_rx_channel = base_channel;
    alloc->trig_mode = (uint8_t)trig_mode;
    alloc->chord_type = (uint8_t)chord_type;
    alloc->preserve_root = 1u;
    alloc->drift_lfsr = 0x5A3Cu;
    vb_memset_u8(alloc->vco_notes, VB_ARP_NOTE_NONE, sizeof(alloc->vco_notes));
    return VB_OK;
}

static uint8_t vb_pick_poly3_slot(const vb_voice_alloc_t *alloc, uint8_t note) {
    uint8_t i;
    uint8_t best_idle = 0xFFu;
    uint8_t best_steal = 0u;
    uint8_t root_slot = 0xFFu;
    uint8_t min_note = 0xFFu;
    uint32_t oldest_idle_age = 0xFFFFFFFFu;
    uint32_t oldest_active_age = 0xFFFFFFFFu;

    /* 1. Reuse slot already playing the exact same note */
    for (i = 0u; i < 3u; ++i) {
        if (alloc->vco_notes[i] == note) {
            return i;
        }
    }

    /* 2. Unassigned slot (prefer oldest released) */
    for (i = 0u; i < 3u; ++i) {
        if ((alloc->vco_active_mask & (1u << i)) == 0u) {
            if (alloc->vco_age[i] < oldest_idle_age) {
                oldest_idle_age = alloc->vco_age[i];
                best_idle = i;
            }
        }
    }
    if (best_idle != 0xFFu) {
        return best_idle;
    }

    /* 3. Smart voice stealing: preserve lowest/root note when configured */
    if (alloc->preserve_root != 0u) {
        for (i = 0u; i < 3u; ++i) {
            if (alloc->vco_notes[i] < min_note) {
                min_note = alloc->vco_notes[i];
                root_slot = i;
            }
        }
    }

    for (i = 0u; i < 3u; ++i) {
        if (i == root_slot && alloc->preserve_root != 0u) {
            continue;
        }
        if (alloc->vco_age[i] < oldest_active_age) {
            oldest_active_age = alloc->vco_age[i];
            best_steal = i;
        }
    }
    return best_steal;
}

vb_status_t vb_voice_allocate_channel(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                                      uint8_t midi_ch, uint8_t note, uint8_t vel,
                                      uint8_t out_vcos[3]) {
    uint8_t i;
    uint8_t prev_active_mask;

    if (alloc == NULL || out_vcos == NULL || mode > VB_VOICE_MULTI_3CH ||
        midi_ch >= 16u || note > 127u || vel > 127u) {
        return VB_ERR_INVALID_ARG;
    }

    if (vel == 0u) {
        return vb_voice_release(alloc, mode, midi_ch, note, out_vcos);
    }

    prev_active_mask = alloc->vco_active_mask;
    alloc->age_seq += 1u;

    switch (mode) {
        case VB_VOICE_UNISON:
            for (i = 0u; i < 3u; ++i) {
                alloc->vco_notes[i] = note;
                alloc->vco_vels[i] = vel;
                alloc->vco_age[i] = alloc->age_seq;
            }
            alloc->vco_active_mask = 0x07u;
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;

        case VB_VOICE_POLY3: {
            uint8_t slot = vb_pick_poly3_slot(alloc, note);
            alloc->vco_notes[slot] = note;
            alloc->vco_vels[slot] = vel;
            alloc->vco_age[slot] = alloc->age_seq;
            alloc->vco_active_mask |= (uint8_t)(1u << slot);
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;
        }

        case VB_VOICE_OCTAVE:
            alloc->vco_notes[0] = note;
            alloc->vco_notes[1] = vb_clamp_note_i32((int32_t)note + 12);
            alloc->vco_notes[2] = (note >= 12u) ? (uint8_t)(note - 12u) : note;
            for (i = 0u; i < 3u; ++i) {
                alloc->vco_vels[i] = vel;
                alloc->vco_age[i] = alloc->age_seq;
            }
            alloc->vco_active_mask = 0x07u;
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;

        case VB_VOICE_FIFTH:
            alloc->vco_notes[0] = note;
            alloc->vco_notes[1] = vb_clamp_note_i32((int32_t)note + 7);
            alloc->vco_notes[2] = vb_clamp_note_i32((int32_t)note + 12);
            for (i = 0u; i < 3u; ++i) {
                alloc->vco_vels[i] = vel;
                alloc->vco_age[i] = alloc->age_seq;
            }
            alloc->vco_active_mask = 0x07u;
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;

        case VB_VOICE_CHORD: {
            uint8_t ct = (alloc->chord_type <= VB_CHORD_DIM) ? alloc->chord_type : 0u;
            for (i = 0u; i < 3u; ++i) {
                alloc->vco_notes[i] = vb_clamp_note_i32((int32_t)note + (int32_t)vb_chord_intervals[ct][i]);
                alloc->vco_vels[i] = vel;
                alloc->vco_age[i] = alloc->age_seq;
            }
            alloc->vco_active_mask = 0x07u;
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;
        }

        case VB_VOICE_VCO_CYCLE: {
            uint8_t slot = (uint8_t)(alloc->cursor % 3u);
            alloc->vco_notes[slot] = note;
            alloc->vco_vels[slot] = vel;
            alloc->vco_age[slot] = alloc->age_seq;
            alloc->vco_active_mask |= (uint8_t)(1u << slot);
            alloc->cursor = (uint8_t)((slot + 1u) % 3u);
            alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI || prev_active_mask == 0u) ? 1u : 0u;
            break;
        }

        case VB_VOICE_MULTI_3CH: {
            uint8_t ch_off = (uint8_t)((midi_ch + 16u - alloc->base_channel) % 16u);
            if (ch_off < 3u) {
                alloc->vco_notes[ch_off] = note;
                alloc->vco_vels[ch_off] = vel;
                alloc->vco_age[ch_off] = alloc->age_seq;
                alloc->vco_active_mask |= (uint8_t)(1u << ch_off);
                alloc->eg_retrigger = (alloc->trig_mode == VB_TRIG_MULTI ||
                                       (prev_active_mask & (1u << ch_off)) == 0u) ? 1u : 0u;
            } else {
                alloc->eg_retrigger = 0u;
            }
            break;
        }
    }

    for (i = 0u; i < 3u; ++i) {
        out_vcos[i] = alloc->vco_notes[i];
    }
    return VB_OK;
}

vb_status_t vb_voice_allocate(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                              uint8_t note, uint8_t vel, uint8_t out_vcos[3]) {
    if (alloc == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    return vb_voice_allocate_channel(alloc, mode, alloc->active_rx_channel, note, vel, out_vcos);
}

vb_status_t vb_voice_release(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                             uint8_t midi_ch, uint8_t note, uint8_t out_vcos[3]) {
    uint8_t i;

    if (alloc == NULL || out_vcos == NULL || mode > VB_VOICE_MULTI_3CH ||
        midi_ch >= 16u || note > 127u) {
        return VB_ERR_INVALID_ARG;
    }

    alloc->eg_retrigger = 0u;

    if (mode == VB_VOICE_MULTI_3CH) {
        uint8_t ch_off = (uint8_t)((midi_ch + 16u - alloc->base_channel) % 16u);
        if (ch_off < 3u && alloc->vco_notes[ch_off] == note) {
            alloc->vco_active_mask &= (uint8_t)(~(1u << ch_off));
            alloc->vco_notes[ch_off] = VB_ARP_NOTE_NONE;
            alloc->vco_vels[ch_off] = 0u;
        }
    } else if (mode == VB_VOICE_POLY3 || mode == VB_VOICE_VCO_CYCLE) {
        for (i = 0u; i < 3u; ++i) {
            if (alloc->vco_notes[i] == note) {
                alloc->vco_active_mask &= (uint8_t)(~(1u << i));
                alloc->vco_notes[i] = VB_ARP_NOTE_NONE;
                alloc->vco_vels[i] = 0u;
            }
        }
    } else {
        if (alloc->vco_notes[0] == note) {
            alloc->vco_active_mask = 0u;
            for (i = 0u; i < 3u; ++i) {
                alloc->vco_notes[i] = VB_ARP_NOTE_NONE;
                alloc->vco_vels[i] = 0u;
            }
        }
    }

    for (i = 0u; i < 3u; ++i) {
        out_vcos[i] = alloc->vco_notes[i];
    }
    return VB_OK;
}

vb_status_t vb_voice_analog_drift_cents(vb_voice_alloc_t *alloc, uint8_t drift_depth,
                                        int8_t out_cents[3]) {
    uint8_t i;
    uint8_t depth;

    if (alloc == NULL || out_cents == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    depth = vb_midi_clamp7((int32_t)drift_depth);
    if (depth == 0u) {
        out_cents[0] = 0;
        out_cents[1] = 0;
        out_cents[2] = 0;
        return VB_OK;
    }

    for (i = 0u; i < 3u; ++i) {
        int32_t raw_signed;
        int32_t scaled;
        alloc->drift_lfsr = vb_lfsr16_next(alloc->drift_lfsr);
        /* Map lower 5 bits 0..30 -> -15..+15 cents, scaled by drift_depth/127 */
        raw_signed = (int32_t)(alloc->drift_lfsr % 31u) - 15;
        scaled = (raw_signed * (int32_t)depth) / 127;
        if (scaled > 15) {
            scaled = 15;
        } else if (scaled < -15) {
            scaled = -15;
        }
        out_cents[i] = (int8_t)scaled;
    }
    return VB_OK;
}
