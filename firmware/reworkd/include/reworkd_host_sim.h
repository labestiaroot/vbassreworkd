#ifndef REWORKD_HOST_SIM_H
#define REWORKD_HOST_SIM_H

#include <stdint.h>
#include "reworkd_sram.h"
#include "reworkd_hooks.h"
#include "reworkd_midi_map.h"

#ifdef __cplusplus
extern "C" {
#endif

#define REWORKD_SIM_MAX_MIDI_TX 256u
#define REWORKD_SIM_MAX_EVENTS  128u

typedef struct reworkd_sim_vco_ev {
    uint8_t  vco_idx;
    uint16_t note_q8;
    uint8_t  mode_flags;
} reworkd_sim_vco_ev_t;

typedef struct reworkd_sim_eg_ev {
    uint8_t is_on;
    uint8_t vco_mask;
    uint8_t velocity;
} reworkd_sim_eg_ev_t;

typedef struct reworkd_sim_ctx {
    uint8_t               base_channel;
    uint8_t               touch_octave;
    uint16_t              glob_flags;
    uint8_t               midi_tx_enabled;
    uint8_t               wave_mask;
    uint16_t              active_step_mask;
    uint16_t              prev_touch_mask;
    uint8_t               ui_mode;
    uint8_t               seq_playing;
    uint8_t               seq_rec_armed;
    uint8_t               sim_time_4ms;
    uint8_t               func_led_blink;
    uint8_t               step_mode_led;
    uint8_t               seq_step;
    uint8_t               active_mem_slot;
    uint16_t              step_leds_mask;
    uint32_t              sim_ticks_4ms;
    uint32_t              mem_load_count;
    uint32_t              stock_button_count;
    uint32_t              stock_touch_count;
    uint32_t              seq_play_start_count;
    uint32_t              seq_rec_stop_count;
    uint32_t              flash_commit_count;
    uint32_t              all_notes_off_count;
    uint32_t              apo_reset_count;
    char                  last_7seg[5];
    uint32_t              last_dsp_cutoff_pwm;
    int32_t               last_dsp_vca_mod;
    uint8_t               active_pattern[256];
    uint8_t               ram_patterns[8][256];
    uint8_t               factory_patterns[8][256];
    uint8_t               midi_tx_bytes[REWORKD_SIM_MAX_MIDI_TX];
    uint16_t              midi_tx_count;
    reworkd_sim_vco_ev_t  vco_events[REWORKD_SIM_MAX_EVENTS];
    uint16_t              vco_event_count;
    reworkd_sim_eg_ev_t   eg_events[REWORKD_SIM_MAX_EVENTS];
    uint16_t              eg_event_count;
    uint8_t               stock_btn_log[32];
    uint8_t               stock_btn_log_n;
} reworkd_sim_ctx_t;

void                  reworkd_sim_init(reworkd_sim_ctx_t *ctx, uint8_t base_channel);
void                  reworkd_sim_bind(reworkd_sim_ctx_t *ctx);
void                  reworkd_sim_clear_events(reworkd_sim_ctx_t *ctx);
void                  reworkd_sim_clear_stock_btn_log(reworkd_sim_ctx_t *ctx);
reworkd_sram_t       *reworkd_sim_get_sram(void);

void                  reworkd_sim_midi_cc(uint8_t rx_ch, uint8_t cc, uint8_t val);
uint8_t               reworkd_sim_midi_note_on(uint8_t rx_ch, uint8_t note, uint8_t vel);
uint8_t               reworkd_sim_midi_note_off(uint8_t rx_ch, uint8_t note);
void                  reworkd_sim_midi_program_change(uint8_t rx_ch, uint8_t pc);
void                  reworkd_sim_midi_aftertouch(uint8_t rx_ch, uint8_t pressure);
void                  reworkd_sim_midi_realtime(uint8_t status_byte);
uint8_t               reworkd_sim_touch_update(uint16_t touch_mask);
void                  reworkd_sim_clock_tick(void);
uint32_t              reworkd_sim_dsp_isr_fast(uint32_t raw_filter_pwm);
void                  reworkd_sim_step_tx(uint8_t note, uint8_t step_idx);
const char           *reworkd_sim_glob_get_label(uint8_t step_0_15, uint8_t bit_val);
void                  reworkd_sim_glob_commit(uint16_t new_flags);
void                  reworkd_sim_main_poll(void);
void                  reworkd_sim_advance_4ms(reworkd_sim_ctx_t *ctx, uint8_t delta);
uint8_t               reworkd_sim_button(uint32_t btn_idx, uint32_t pressed);
uint8_t               reworkd_sim_touch_ui(uint16_t touch_mask);

#ifdef __cplusplus
}
#endif

#endif /* REWORKD_HOST_SIM_H */
