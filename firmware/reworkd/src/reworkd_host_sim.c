#include "reworkd_host_sim.h"
#include "volca_bass_hal/vb_hal_flash.h"

static reworkd_sim_ctx_t *g_sim_ctx = NULL;

static void sim_zero_mem(uint8_t *dst, uint32_t len) {
    uint32_t i;
    for (i = 0u; i < len; ++i) {
        dst[i] = 0u;
    }
}

void reworkd_sim_bind(reworkd_sim_ctx_t *ctx) {
    g_sim_ctx = ctx;
}

void reworkd_sim_init(reworkd_sim_ctx_t *ctx, uint8_t base_channel) {
    uint8_t i;
    uint16_t j;
    if (ctx == NULL) {
        return;
    }
    sim_zero_mem((uint8_t *)ctx, (uint32_t)sizeof(*ctx));
    ctx->base_channel = (uint8_t)(base_channel & 0x0Fu);
    ctx->touch_octave = 2u;
    ctx->glob_flags = 0x0061u;
    ctx->midi_tx_enabled = 1u;
    ctx->active_step_mask = 0xFFFFu;
    ctx->seq_playing = 1u;
    ctx->seq_rec_armed = 0u;

    for (i = 0u; i < 16u; ++i) {
        ctx->active_pattern[REWORKD_PATTERN_VEL_OFFSET + i] = 127u;
    }
    for (i = 0u; i < 8u; ++i) {
        for (j = 0u; j < 256u; ++j) {
            ctx->ram_patterns[i][j] = 0u;
            ctx->factory_patterns[i][j] = (uint8_t)((i + 1u) * 8u);
        }
        ctx->ram_patterns[i][0] = 0x53u;
        ctx->ram_patterns[i][1] = 0x45u;
        ctx->factory_patterns[i][0] = 0x53u;
        ctx->factory_patterns[i][1] = 0x45u;
        for (j = 0u; j < 16u; ++j) {
            ctx->ram_patterns[i][REWORKD_PATTERN_VEL_OFFSET + j] = (uint8_t)(80u + i * 4u);
            ctx->factory_patterns[i][REWORKD_PATTERN_VEL_OFFSET + j] = (uint8_t)(100u + i * 2u);
        }
    }

    g_sim_ctx = ctx;
    reworkd_sram_zero_init();
    reworkd_glob_apply_bits(ctx->glob_flags);
}

void reworkd_sim_clear_events(reworkd_sim_ctx_t *ctx) {
    if (ctx == NULL) {
        return;
    }
    ctx->midi_tx_count = 0u;
    ctx->vco_event_count = 0u;
    ctx->eg_event_count = 0u;
}

void reworkd_sim_clear_stock_btn_log(reworkd_sim_ctx_t *ctx) {
    uint8_t i;
    if (ctx == NULL) {
        return;
    }
    ctx->stock_btn_log_n = 0u;
    for (i = 0u; i < 32u; i++) {
        ctx->stock_btn_log[i] = 0u;
    }
}

reworkd_sram_t *reworkd_sim_get_sram(void) {
    return reworkd_sram_ptr();
}

/* ------------------------------------------------------------------------- */
/* Platform Bridge Implementation for Host Simulation                        */
/* ------------------------------------------------------------------------- */

void reworkd_plat_midi_tx_byte(uint8_t byte) {
    if (g_sim_ctx != NULL && g_sim_ctx->midi_tx_count < REWORKD_SIM_MAX_MIDI_TX) {
        g_sim_ctx->midi_tx_bytes[g_sim_ctx->midi_tx_count++] = byte;
    }
}

void reworkd_plat_midi_tx_note_on(uint8_t ch, uint8_t note, uint8_t vel) {
    if (g_sim_ctx != NULL && g_sim_ctx->midi_tx_enabled != 0u) {
        reworkd_plat_midi_tx_byte((uint8_t)(0x90u | (ch & 0x0Fu)));
        reworkd_plat_midi_tx_byte((uint8_t)(note & 0x7Fu));
        reworkd_plat_midi_tx_byte((uint8_t)(vel & 0x7Fu));
    }
}

void reworkd_plat_midi_tx_note_off(uint8_t ch, uint8_t note) {
    if (g_sim_ctx != NULL && g_sim_ctx->midi_tx_enabled != 0u) {
        reworkd_plat_midi_tx_byte((uint8_t)(0x80u | (ch & 0x0Fu)));
        reworkd_plat_midi_tx_byte((uint8_t)(note & 0x7Fu));
        reworkd_plat_midi_tx_byte(0u);
    }
}

uint8_t reworkd_plat_get_base_channel(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->base_channel : 0u;
}

uint8_t reworkd_plat_get_touch_octave(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->touch_octave : 2u;
}

uint16_t reworkd_plat_glob_read_flags(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->glob_flags : 0x0061u;
}

void reworkd_plat_glob_write_flags(uint16_t flags) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->glob_flags = flags;
    }
}

void reworkd_plat_flash_commit_all(void) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->flash_commit_count += 1u;
    }
}

void reworkd_plat_display_7seg4(const char *str4) {
    uint8_t i;
    if (g_sim_ctx != NULL && str4 != NULL) {
        for (i = 0u; i < 4u; ++i) {
            g_sim_ctx->last_7seg[i] = str4[i];
        }
        g_sim_ctx->last_7seg[4] = '\0';
    }
}

void reworkd_plat_display_7seg4_timed(const char *str4) {
    reworkd_plat_display_7seg4(str4);
}

void reworkd_plat_reset_apo(void) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->apo_reset_count += 1u;
    }
}

void reworkd_plat_all_notes_off(void) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->all_notes_off_count += 1u;
    }
}

void reworkd_plat_set_vco_waves(uint8_t wave_mask_3b) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->wave_mask = (uint8_t)(wave_mask_3b & 0x07u);
    }
}

void reworkd_plat_trigger_vco_note_q8(uint8_t vco_idx, uint16_t note_q8, uint8_t mode_flags) {
    if (g_sim_ctx != NULL && g_sim_ctx->vco_event_count < REWORKD_SIM_MAX_EVENTS) {
        reworkd_sim_vco_ev_t *ev = &g_sim_ctx->vco_events[g_sim_ctx->vco_event_count++];
        ev->vco_idx = vco_idx;
        ev->note_q8 = note_q8;
        ev->mode_flags = mode_flags;
    }
}

void reworkd_plat_eg_note_on(uint8_t vco_mask, uint8_t velocity) {
    if (velocity == 0u) {
        return;
    }
    if (g_sim_ctx != NULL && g_sim_ctx->eg_event_count < REWORKD_SIM_MAX_EVENTS) {
        reworkd_sim_eg_ev_t *ev = &g_sim_ctx->eg_events[g_sim_ctx->eg_event_count++];
        ev->is_on = 1u;
        ev->vco_mask = vco_mask;
        ev->velocity = velocity;
    }
}

void reworkd_plat_eg_note_off(uint8_t vco_mask) {
    if (g_sim_ctx != NULL && g_sim_ctx->eg_event_count < REWORKD_SIM_MAX_EVENTS) {
        reworkd_sim_eg_ev_t *ev = &g_sim_ctx->eg_events[g_sim_ctx->eg_event_count++];
        ev->is_on = 0u;
        ev->vco_mask = vco_mask;
        ev->velocity = 0u;
    }
}

void reworkd_plat_load_pattern(uint8_t program_idx_0_15) {
    uint16_t i;
    if (g_sim_ctx == NULL) {
        return;
    }
    if (program_idx_0_15 < 8u) {
        g_sim_ctx->active_mem_slot = program_idx_0_15;
        for (i = 0u; i < 256u; ++i) {
            g_sim_ctx->active_pattern[i] = g_sim_ctx->ram_patterns[program_idx_0_15][i];
        }
    } else if (program_idx_0_15 < 16u) {
        for (i = 0u; i < 256u; ++i) {
            g_sim_ctx->active_pattern[i] = g_sim_ctx->factory_patterns[program_idx_0_15 - 8u][i];
        }
    }
}

void reworkd_plat_set_active_step_mask(uint16_t group_clear_mask, uint16_t group_set_bits) {
    if (g_sim_ctx == NULL) {
        return;
    }
    g_sim_ctx->active_step_mask = (uint16_t)((g_sim_ctx->active_step_mask & (uint16_t)(~group_clear_mask)) |
                                             (group_set_bits & group_clear_mask));
}

void reworkd_plat_write_step_vel(uint8_t step_idx, uint8_t vel) {
    if (g_sim_ctx != NULL) {
        vb_pattern_slot_t *slot = (vb_pattern_slot_t *)g_sim_ctx->active_pattern;
        (void)vb_flash_pattern_set_step_vel(slot, step_idx, vel);
    }
}

uint8_t reworkd_plat_read_step_vel(uint8_t step_idx) {
    if (g_sim_ctx == NULL) {
        return 127u;
    }
    return vb_flash_pattern_get_step_vel((const vb_pattern_slot_t *)g_sim_ctx->active_pattern,
                                         step_idx);
}

void reworkd_plat_set_dsp_cutoff_raw(uint32_t pwm_word) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->last_dsp_cutoff_pwm = pwm_word;
    }
}

void reworkd_plat_set_dsp_vca_mod(int32_t amp_offset) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->last_dsp_vca_mod = amp_offset;
    }
}

uint8_t reworkd_plat_is_playing(void) {
    return (g_sim_ctx != NULL && g_sim_ctx->seq_playing != 0u) ? 1u : 0u;
}

uint8_t reworkd_plat_is_rec_armed(void) {
    return (g_sim_ctx != NULL && g_sim_ctx->seq_rec_armed != 0u) ? 1u : 0u;
}

void reworkd_plat_seq_transport(uint8_t cmd) {
    if (g_sim_ctx == NULL) {
        return;
    }
    if (cmd == 1u) {
        g_sim_ctx->seq_playing = 1u;
        g_sim_ctx->seq_play_start_count += 1u;
    } else if (cmd == 2u) {
        if (g_sim_ctx->seq_rec_armed != 0u) {
            g_sim_ctx->seq_rec_armed = 0u;
            g_sim_ctx->seq_rec_stop_count += 1u;
        }
    }
}

uint8_t reworkd_plat_now_4ms(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->sim_time_4ms : 0u;
}

uint8_t reworkd_plat_now_16ms(void) {
    return (g_sim_ctx != NULL) ? (uint8_t)(g_sim_ctx->sim_ticks_4ms >> 2u) : 0u;
}

uint8_t reworkd_plat_get_seq_step(void) {
    return (g_sim_ctx != NULL) ? (uint8_t)(g_sim_ctx->seq_step & 0x0Fu) : 0u;
}

void reworkd_plat_set_func_led_blink(uint8_t enable) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->func_led_blink = (enable != 0u) ? 1u : 0u;
    }
}

void reworkd_plat_set_step_mode_led(uint8_t on) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->step_mode_led = (on != 0u) ? 1u : 0u;
    }
}

void reworkd_plat_set_step_leds(uint16_t mask16) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->step_leds_mask = mask16;
    }
}

void reworkd_plat_restore_panel_leds(void) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->step_leds_mask = 0u;
        g_sim_ctx->step_mode_led = 0u;
    }
}

uint8_t reworkd_plat_get_active_mem_slot(void) {
    return (g_sim_ctx != NULL) ? (uint8_t)(g_sim_ctx->active_mem_slot & 0x07u) : 0u;
}

uint8_t *reworkd_plat_get_active_pat_ptr(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->active_pattern : NULL;
}

uint8_t *reworkd_plat_get_ram_bank_slot_ptr(uint8_t slot_0_7) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->ram_patterns[slot_0_7 & 0x07u] : NULL;
}

void reworkd_plat_copy_256b(void *dst, const void *src) {
    reworkd_plat_copy_raw(dst, src, REWORKD_PATTERN_SIZE_BYTES);
}

void reworkd_plat_copy_raw(void *dst, const void *src, uint32_t len) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;
    if (d == NULL || s == NULL) {
        return;
    }
    for (i = 0u; i < len; ++i) {
        d[i] = s[i];
    }
}

uint8_t reworkd_plat_get_ui_mode(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->ui_mode : 0u;
}

uint16_t reworkd_plat_get_touch_shadow(void) {
    return (g_sim_ctx != NULL) ? g_sim_ctx->prev_touch_mask : 0u;
}

void reworkd_plat_set_touch_shadow(uint16_t mask) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->prev_touch_mask = mask;
    }
}

void reworkd_plat_stock_touch_led(uint16_t mask) {
    if (g_sim_ctx != NULL) {
        g_sim_ctx->step_leds_mask = mask;
    }
}

void reworkd_plat_stock_touch(uint16_t touch_mask, uint8_t extra) {
    (void)extra;
    if (g_sim_ctx != NULL) {
        g_sim_ctx->prev_touch_mask = touch_mask;
        g_sim_ctx->stock_touch_count += 1u;
    }
}

void reworkd_plat_stock_button(uint32_t btn_idx, uint32_t pressed) {
    if (g_sim_ctx != NULL) {
        if (btn_idx == 7u) {
            if (pressed != 0u && g_sim_ctx->ui_mode == 0x00u) {
                g_sim_ctx->ui_mode = 0x13u;
            } else if (pressed == 0u && g_sim_ctx->ui_mode == 0x13u) {
                g_sim_ctx->ui_mode = 0x00u;
            }
        }
        g_sim_ctx->stock_button_count += 1u;
        if (g_sim_ctx->stock_btn_log_n < 32u) {
            g_sim_ctx->stock_btn_log[g_sim_ctx->stock_btn_log_n] =
                (uint8_t)((((uint8_t)btn_idx & 0x7Fu) << 1) | (pressed != 0u ? 1u : 0u));
        }
        if (g_sim_ctx->stock_btn_log_n < 255u) {
            g_sim_ctx->stock_btn_log_n = (uint8_t)(g_sim_ctx->stock_btn_log_n + 1u);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Host Sim Public API Wrappers                                              */
/* ------------------------------------------------------------------------- */

void reworkd_sim_midi_cc(uint8_t rx_ch, uint8_t cc, uint8_t val) {
    reworkd_midi_cc_dispatch(rx_ch, cc, val);
}

uint8_t reworkd_sim_midi_note_on(uint8_t rx_ch, uint8_t note, uint8_t vel) {
    if (vel == 0u) {
        return reworkd_sim_midi_note_off(rx_ch, note);
    }
    if (reworkd_arp_is_enabled() != 0u && rx_ch == reworkd_plat_get_base_channel()) {
        reworkd_plat_reset_apo();
        reworkd_arp_note_on(note, vel);
        return 1u;
    }
    return reworkd_voice_note_on(rx_ch, note, vel);
}

uint8_t reworkd_sim_midi_note_off(uint8_t rx_ch, uint8_t note) {
    if (reworkd_arp_is_enabled() != 0u && rx_ch == reworkd_plat_get_base_channel()) {
        reworkd_arp_note_off(note);
        return 1u;
    }
    return reworkd_voice_note_off(rx_ch, note);
}

void reworkd_sim_midi_program_change(uint8_t rx_ch, uint8_t pc) {
    (void)reworkd_midi_rx_ext(rx_ch, 0xC0u, pc, 0u);
}

void reworkd_sim_midi_aftertouch(uint8_t rx_ch, uint8_t pressure) {
    (void)reworkd_midi_rx_ext(rx_ch, 0xD0u, pressure, 0u);
}

void reworkd_sim_midi_realtime(uint8_t status_byte) {
    if (status_byte == 0xFAu) {
        reworkd_arp_reset_on_start();
    } else if (status_byte == 0xFCu) {
        reworkd_arp_stop();
    }
}

uint8_t reworkd_sim_touch_update(uint16_t touch_mask) {
    uint8_t handled;
    if (g_sim_ctx == NULL) {
        return 0u;
    }
    handled = reworkd_touch_arp_ingest(touch_mask, g_sim_ctx->prev_touch_mask, g_sim_ctx->ui_mode);
    g_sim_ctx->prev_touch_mask = touch_mask;
    return handled;
}

void reworkd_sim_clock_tick(void) {
    reworkd_arp_ppqn_tick();
    reworkd_lfo2_ppqn_tick();
    reworkd_mk2_on_clock_tick();
}

uint32_t reworkd_sim_dsp_isr_fast(uint32_t raw_filter_pwm) {
    return reworkd_dsp_isr_fast(raw_filter_pwm);
}

void reworkd_sim_step_tx(uint8_t note, uint8_t step_idx) {
    reworkd_step_tx_hook(note, step_idx);
}

const char *reworkd_sim_glob_get_label(uint8_t step_0_15, uint8_t bit_val) {
    return reworkd_glob_format_label(step_0_15, bit_val);
}

void reworkd_sim_glob_commit(uint16_t new_flags) {
    reworkd_glob_commit_entry(new_flags);
}

void reworkd_sim_main_poll(void) {
    reworkd_ui_on_main_tick();
}

void reworkd_sim_advance_4ms(reworkd_sim_ctx_t *ctx, uint8_t delta) {
    if (ctx != NULL) {
        ctx->sim_time_4ms = (uint8_t)(ctx->sim_time_4ms + delta);
        ctx->sim_ticks_4ms += (uint32_t)delta;
    }
}

uint8_t reworkd_sim_button(uint32_t btn_idx, uint32_t pressed) {
    return reworkd_ui_on_button_event(btn_idx, pressed);
}

uint8_t reworkd_sim_touch_ui(uint16_t touch_mask) {
    return reworkd_ui_on_touch_event(touch_mask, 0u);
}
