#ifndef VOLCA_BASS_HAL_SYNTH_H
#define VOLCA_BASS_HAL_SYNTH_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_ARP_NOTE_NONE 0xFFu

/* ------------------------------------------------------------------------- */
/* Arpeggiator Engine (O(1) tick, 24 PPQN, Galois LFSR 0xB400)               */
/* ------------------------------------------------------------------------- */

vb_status_t vb_arp_init(vb_arp_engine_t *arp);
vb_status_t vb_arp_configure(vb_arp_engine_t *arp, const vb_arp_config_t *cfg);
vb_status_t vb_arp_note_on(vb_arp_engine_t *arp, uint8_t note, uint8_t vel);
vb_status_t vb_arp_note_off(vb_arp_engine_t *arp, uint8_t note);
vb_status_t vb_arp_tick(vb_arp_engine_t *arp, vb_arp_event_t *out_ev);
vb_status_t vb_arp_flush(vb_arp_engine_t *arp, vb_arp_event_t *out_ev);

/* ------------------------------------------------------------------------- */
/* Voice Allocation (7 Modes incl. POLY3 Stealing & MULTI_3CH)               */
/* ------------------------------------------------------------------------- */

vb_status_t vb_voice_init(vb_voice_alloc_t *alloc, uint8_t base_channel,
                          vb_trigger_mode_t trig_mode, vb_chord_type_t chord_type);
vb_status_t vb_voice_allocate(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                              uint8_t note, uint8_t vel, uint8_t out_vcos[3]);
vb_status_t vb_voice_allocate_channel(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                                      uint8_t midi_ch, uint8_t note, uint8_t vel,
                                      uint8_t out_vcos[3]);
vb_status_t vb_voice_release(vb_voice_alloc_t *alloc, vb_voice_mode_t mode,
                             uint8_t midi_ch, uint8_t note, uint8_t out_vcos[3]);
vb_status_t vb_voice_analog_drift_cents(vb_voice_alloc_t *alloc, uint8_t drift_depth,
                                        int8_t out_cents[3]);

/* ------------------------------------------------------------------------- */
/* Dual ADSR (VCF/VCA), Velocity Accent, LFO 2.0 & Cutoff CC 74              */
/* ------------------------------------------------------------------------- */

vb_status_t vb_dual_adsr_init(vb_dual_adsr_t *adsr);
vb_status_t vb_dual_adsr_set_split(vb_dual_adsr_t *adsr, uint8_t split_enable);
vb_status_t vb_dual_adsr_note_on(vb_dual_adsr_t *adsr, uint8_t velocity);
vb_status_t vb_dual_adsr_note_off(vb_dual_adsr_t *adsr);
vb_status_t vb_dual_adsr_step(vb_dual_adsr_t *adsr, uint16_t *out_vcf_q12,
                              uint16_t *out_vca_q12);

vb_status_t vb_lfo2_init(vb_lfo2_t *lfo);
vb_status_t vb_lfo2_configure(vb_lfo2_t *lfo, vb_lfo2_wave_t wave, uint8_t sync_div,
                              uint8_t cutoff_depth, uint8_t amp_depth, uint8_t mod_wheel);
int16_t     vb_lfo2_step_isr(vb_lfo2_t *lfo, uint8_t sync_ticks);

uint16_t    vb_synth_compute_cutoff_target(uint8_t pot_cutoff, uint8_t cc74_cutoff,
                                           uint8_t active_note, uint8_t keytrack_pct,
                                           int16_t lfo_mod, uint16_t vcf_env_q12);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_SYNTH_H */
