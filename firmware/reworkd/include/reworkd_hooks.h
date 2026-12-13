#ifndef REWORKD_HOOKS_H
#define REWORKD_HOOKS_H

#include <stdint.h>
#include "reworkd_sram.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Verified v1.02 Hook Sites & Stock RAM Anchors                              */
/* ------------------------------------------------------------------------- */

#define REWORKD_HOOK_GLOB_MENU_ADDR    0x000007C8u
#define REWORKD_HOOK_PANEL_BTN_ADDR    0x00001AA8u
#define REWORKD_HOOK_MIDI_RX_ADDR      0x00001DF8u
#define REWORKD_HOOK_CLOCK_TICK_ADDR   0x00002A90u
#define REWORKD_HOOK_DOWNGRADE_ADDR    0x00003800u
#define REWORKD_HOOK_CC_DISPATCH_ADDR  0x00003AE8u
#define REWORKD_HOOK_MIDI_NOTE_ADDR    0x00003BFAu
#define REWORKD_HOOK_STEP_PLAY_ADDR    0x00004F18u
#define REWORKD_HOOK_STEP_TX_ADDR      0x00005196u
#define REWORKD_HOOK_VOICE_DISP_ADDR   0x00005374u
#define REWORKD_HOOK_TOUCH_KEY_ADDR    0x00007D58u
#define REWORKD_HOOK_DSP_ISR_ADDR      0x0000A0EAu

#define REWORKD_RAM_PANEL_STATE_ADDR   0x20000360u
#define REWORKD_RAM_UART_PARSER_ADDR   0x20000410u
#define REWORKD_RAM_CLOCK_ENGINE_ADDR  0x20000450u
#define REWORKD_RAM_MIDI_TX_EN_ADDR    0x20000790u
#define REWORKD_RAM_EG_STATE_ADDR      0x200007BCu
#define REWORKD_RAM_SYNTH_STATE_ADDR   0x200008BCu
#define REWORKD_RAM_GLOB_CACHE_ADDR    0x20000F54u
#define REWORKD_RAM_TOUCH_STATE_ADDR   0x20000F70u
#define REWORKD_RAM_DSP_STATE_ADDR     0x20001000u
#define REWORKD_RAM_PATTERN_BANK_ADDR  0x200012B4u
#define REWORKD_RAM_ACTIVE_PAT_ADDR    0x20001AB4u
#define REWORKD_ROM_FACTORY_PAT_ADDR   0x0000AF48u

#define REWORKD_PATTERN_SIZE_BYTES     256u
#define REWORKD_PATTERN_VEL_OFFSET     0xD0u

/* ------------------------------------------------------------------------- */
/* Platform Bridge (TMPM330 Stock Calls vs Host Deterministic Sim)           */
/* ------------------------------------------------------------------------- */

#if defined(__GNUC__) || defined(__clang__)
#define REWORKD_USED          __attribute__((used))
#define REWORKD_NOINLINE      __attribute__((noinline))
#define REWORKD_NOINLINE_USED __attribute__((noinline, used))
#else
#define REWORKD_USED
#define REWORKD_NOINLINE
#define REWORKD_NOINLINE_USED
#endif

void     reworkd_plat_midi_tx_byte(uint8_t byte);
void     reworkd_plat_midi_tx_note_on(uint8_t ch, uint8_t note, uint8_t vel);
void     reworkd_plat_midi_tx_note_off(uint8_t ch, uint8_t note);
uint8_t  reworkd_plat_get_base_channel(void);
uint16_t reworkd_plat_glob_read_flags(void);
void     reworkd_plat_glob_write_flags(uint16_t flags);
void     reworkd_plat_flash_commit_all(void);
void     reworkd_plat_display_7seg4(const char *str4);
void     reworkd_plat_display_7seg4_timed(const char *str4);
void     reworkd_plat_reset_apo(void);
void     reworkd_plat_all_notes_off(void);
void     reworkd_plat_set_vco_waves(uint8_t wave_mask_3b);
void     reworkd_plat_trigger_vco_note_q8(uint8_t vco_idx, uint16_t note_q8, uint8_t mode_flags);
void     reworkd_plat_eg_note_on(uint8_t vco_mask, uint8_t velocity);
void     reworkd_plat_eg_note_off(uint8_t vco_mask);
void     reworkd_plat_load_pattern(uint8_t program_idx_0_15);
void     reworkd_plat_set_active_step_mask(uint16_t group_clear_mask, uint16_t group_set_bits);
void     reworkd_plat_write_step_vel(uint8_t step_idx, uint8_t vel);
uint8_t  reworkd_plat_read_step_vel(uint8_t step_idx);
void     reworkd_plat_seq_transport(uint8_t cmd);
void     reworkd_plat_set_func_led_blink(uint8_t enable);
void     reworkd_plat_set_step_mode_led(uint8_t on);
void     reworkd_plat_set_step_leds(uint16_t mask16);
void     reworkd_plat_restore_panel_leds(void);

#ifdef REWORKD_TARGET_TMPM330
#define REWORKD_STOCK_FN(addr, type) ((type)((addr) | 1u))
static inline uint8_t reworkd_plat_get_touch_octave(void) {
    return *(volatile const uint8_t *)(REWORKD_RAM_SYNTH_STATE_ADDR + 0x85u);
}
static inline void reworkd_plat_set_dsp_cutoff_raw(uint32_t pwm_word) {
    *(volatile uint32_t *)(REWORKD_RAM_DSP_STATE_ADDR + 0x70u) = pwm_word;
}
static inline void reworkd_plat_set_dsp_vca_mod(int32_t amp_offset) {
    if (amp_offset != 0) {
        volatile int32_t *vca_mod = (volatile int32_t *)(REWORKD_RAM_DSP_STATE_ADDR + 0x58u);
        *vca_mod = (*vca_mod) + amp_offset;
    }
}
static inline uint8_t reworkd_plat_is_playing(void) {
    return (*(volatile const uint8_t *)(REWORKD_RAM_SYNTH_STATE_ADDR + 0x64u) != 0u) ? 1u : 0u;
}
static inline uint8_t reworkd_plat_is_rec_armed(void) {
    return (*(volatile const uint8_t *)(REWORKD_RAM_SYNTH_STATE_ADDR + 0x60u) != 0u) ? 1u : 0u;
}
static inline uint8_t reworkd_plat_now_4ms(void) {
    return (uint8_t)((*(volatile const uint32_t *)(0x20000208u + 0x0Cu)) >> 3u);
}
static inline uint8_t reworkd_plat_now_16ms(void) {
    return (uint8_t)((*(volatile const uint32_t *)0x20000214u) >> 5u);
}
static inline uint8_t reworkd_plat_get_seq_step(void) {
    return (uint8_t)((*(volatile const uint8_t *)(REWORKD_RAM_SYNTH_STATE_ADDR + 0x0Cu)) & 0x0Fu);
}
static inline uint8_t reworkd_plat_get_active_mem_slot(void) {
    uint8_t slot = *(volatile const uint8_t *)(REWORKD_RAM_SYNTH_STATE_ADDR + 0x5Bu);
    return (slot < 8u) ? slot : 0u;
}
static inline uint8_t *reworkd_plat_get_active_pat_ptr(void) {
    return (uint8_t *)REWORKD_RAM_ACTIVE_PAT_ADDR;
}
static inline uint8_t *reworkd_plat_get_ram_bank_slot_ptr(uint8_t slot_0_7) {
    return (uint8_t *)(REWORKD_RAM_PATTERN_BANK_ADDR +
                       ((uint32_t)(slot_0_7 & 0x07u) * REWORKD_PATTERN_SIZE_BYTES));
}
static inline void reworkd_plat_copy_raw(void *dst, const void *src, uint32_t len) {
    REWORKD_STOCK_FN(0x0000A068u, void (*)(void *, const void *, uint32_t))(dst, src, len);
}
static inline void reworkd_plat_copy_256b(void *dst, const void *src) {
    reworkd_plat_copy_raw(dst, src, REWORKD_PATTERN_SIZE_BYTES);
}
static inline uint8_t reworkd_plat_get_ui_mode(void) {
    return *(volatile const uint8_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x0Fu);
}
static inline uint16_t reworkd_plat_get_touch_shadow(void) {
    return *(volatile const uint16_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x14u);
}
static inline void reworkd_plat_set_touch_shadow(uint16_t mask) {
    *(volatile uint16_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x14u) = mask;
}
static inline void reworkd_plat_stock_touch_led(uint16_t mask) {
    REWORKD_STOCK_FN(0x000053F8u, void (*)(uint32_t))((uint32_t)mask);
}
static inline void reworkd_plat_stock_touch(uint16_t touch_mask, uint8_t extra) {
    REWORKD_STOCK_FN(0x00007D58u, void (*)(uint16_t, uint8_t))(touch_mask, extra);
}
static inline void reworkd_plat_stock_button(uint32_t btn_idx, uint32_t pressed) {
    REWORKD_STOCK_FN(0x00007AC8u, void (*)(uint32_t, uint32_t))(btn_idx, pressed);
}
#else
uint8_t  reworkd_plat_get_touch_octave(void);
void     reworkd_plat_set_dsp_cutoff_raw(uint32_t pwm_word);
void     reworkd_plat_set_dsp_vca_mod(int32_t amp_offset);
uint8_t  reworkd_plat_is_playing(void);
uint8_t  reworkd_plat_is_rec_armed(void);
uint8_t  reworkd_plat_now_4ms(void);
uint8_t  reworkd_plat_now_16ms(void);
uint8_t  reworkd_plat_get_seq_step(void);
uint8_t  reworkd_plat_get_active_mem_slot(void);
uint8_t *reworkd_plat_get_active_pat_ptr(void);
uint8_t *reworkd_plat_get_ram_bank_slot_ptr(uint8_t slot_0_7);
void     reworkd_plat_copy_256b(void *dst, const void *src);
void     reworkd_plat_copy_raw(void *dst, const void *src, uint32_t len);
uint8_t  reworkd_plat_get_ui_mode(void);
uint16_t reworkd_plat_get_touch_shadow(void);
void     reworkd_plat_set_touch_shadow(uint16_t mask);
void     reworkd_plat_stock_touch_led(uint16_t mask);
void     reworkd_plat_stock_touch(uint16_t touch_mask, uint8_t extra);
void     reworkd_plat_stock_button(uint32_t btn_idx, uint32_t pressed);
#endif

/* ------------------------------------------------------------------------- */
/* Core REWORKD C11 Functions (Shared between Cortex-M3 & Host Static Lib)   */
/* ------------------------------------------------------------------------- */

/* reworkd_init_glob.c */
extern const char reworkd_ui_strs4[];
void        reworkd_sram_zero_init(void);
void        reworkd_init_lazy(void);
void        reworkd_glob_apply_bits(uint16_t glob_flags);
#ifndef REWORKD_TARGET_TMPM330
const char *reworkd_glob_format_label(uint8_t step_0_15, uint8_t bit_val);
#endif
void        reworkd_glob_ext_ui_entry(uint8_t step_0_15, uint8_t bit_val);
void        reworkd_glob_commit_entry(uint16_t new_flags);
void        reworkd_request_flash_save(void);
void        reworkd_service_deferred_flash(void);

/* reworkd_midi_cc.c */
uint8_t     reworkd_midi_clamp7(int32_t val);
uint8_t     reworkd_midi_is_stock_cc(uint8_t cc);
void        reworkd_midi_cc_dispatch(uint8_t rx_ch, uint8_t cc, uint8_t val);
void        reworkd_program_change(uint8_t pc);
uint32_t    reworkd_midi_rx_ext(uint32_t rx_ch, uint32_t status_hi,
                                uint32_t d1, uint32_t d2);

/* reworkd_voice_arp.c */
void        reworkd_arp_set_state(uint8_t new_state);
uint8_t     reworkd_arp_get_state(void);
uint8_t     reworkd_arp_is_enabled(void);
uint8_t     reworkd_arp_step_ticks_for_current(void);
uint8_t     reworkd_arp_gate_ticks_for_step(uint8_t step_ticks);
void        reworkd_arp_reset_on_start(void);
void        reworkd_arp_stop(void);
void        reworkd_arp_flush(void);
void        reworkd_arp_note_on(uint8_t note, uint8_t vel);
void        reworkd_arp_note_off(uint8_t note);
void        reworkd_arp_ppqn_tick(void);
void        reworkd_arp_toggle_latch_ui(void);

void        reworkd_voice_set_mode(uint8_t cc14_val);
void        reworkd_voice_set_chord_type(uint8_t cc15_val);
void        reworkd_voice_set_vco_oct(uint8_t vco_idx, uint8_t cc_val);
int8_t      reworkd_voice_get_vco_oct(uint8_t vco_idx);
void        reworkd_voice_compute_chord_notes(uint8_t root_note, uint8_t out_vcos[3]);
void        reworkd_voice_compute_drift_q8(int16_t out_q8[3]);
uint8_t     reworkd_voice_note_on(uint8_t rx_ch, uint8_t note, uint8_t vel);
uint8_t     reworkd_voice_note_off(uint8_t rx_ch, uint8_t note);
uint8_t     reworkd_vco_assign_hook(uint32_t vco_idx, uint32_t note_q8, uint32_t mode_flags);
uint8_t     reworkd_touch_arp_ingest(uint16_t touch_mask, uint16_t prev_mask, uint8_t ui_mode);
void        reworkd_voice_flush_all(void);
void        reworkd_arp_set_enable(uint8_t enable);
void        reworkd_arp_clear_rec_state(void);
uint16_t    reworkd_sram_next_lfsr(reworkd_sram_t *s);

/* reworkd_dsp_lfo_eg.c */
void        reworkd_dsp_on_note_on(uint8_t note, uint8_t vel);
void        reworkd_dsp_on_note_off(void);
void        reworkd_lfo2_ppqn_tick(void);
int8_t      reworkd_lfo2_sample_bipolar(void);
uint32_t    reworkd_dsp_isr_fast(uint32_t raw_filter_pwm);
void        reworkd_step_tx_hook(uint8_t note, uint8_t step_idx);

/* reworkd_mk2_menu.c */
void        reworkd_mem_pack_bytes(uint8_t out16[16]);
uint8_t     reworkd_mem_unpack_bytes(const uint8_t in16[16]);
void        reworkd_mem_apply_glob_defaults(void);
uint8_t     reworkd_mem_unpack_slot(const uint8_t *slot_256b);
void        reworkd_c_mem_save_hook(void *dst, const void *src, uint32_t len);
void        reworkd_c_mem_load_hook(void *dst, const void *src, uint32_t len);

uint16_t    reworkd_mk2_led_mask(void);
#ifndef REWORKD_TARGET_TMPM330
const char *reworkd_mk2_format_pad_val(uint8_t pad_0_15);
#endif
uint8_t     reworkd_mk2_is_open(void);
void        reworkd_mk2_menu_tick(void);
void        reworkd_mk2_on_clock_tick(void);
uint8_t     reworkd_mk2_handle_button(uint32_t btn_idx, uint32_t pressed,
                                      uint8_t ui_mode, uint16_t touch_mask);
uint8_t     reworkd_mk2_handle_touch(uint16_t touch_mask, uint16_t prev_mask);

/* Shared UI entry points (exercised identically on TMPM330 and Host Sim) */
uint8_t     reworkd_ui_on_button_event(uint32_t btn_idx, uint32_t pressed);
uint8_t     reworkd_ui_on_touch_event(uint16_t touch_mask, uint8_t extra);
void        reworkd_ui_on_main_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* REWORKD_HOOKS_H */
