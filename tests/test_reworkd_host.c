#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reworkd_host_sim.h"
#include "volca_bass_hal/vb_hal.h"

_Static_assert(sizeof(reworkd_sram_t) == 116u, "reworkd_sram_t must be exact 116 bytes");
_Static_assert(sizeof(vb_reworkd_sram_t) == 116u, "vb_reworkd_sram_t must be exact 116 bytes");

static int g_failures = 0;

#define assert(cond)                                                            \
    do {                                                                        \
        if (!(cond)) {                                                          \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            g_failures += 1;                                                    \
        }                                                                       \
    } while (0)

static void clear_all_events(reworkd_sim_ctx_t *ctx) {
    reworkd_sim_clear_events(ctx);
    ctx->flash_commit_count = 0u;
    ctx->all_notes_off_count = 0u;
    ctx->apo_reset_count = 0u;
}

static void test_sram_layout_and_init(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;

    assert(sizeof(reworkd_sram_t) == 116u);
    assert(sizeof(vb_reworkd_sram_t) == 116u);

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    assert(s != NULL);
    assert(s->magic == REWORKD_SRAM_MAGIC);
    assert(s->mk2_flags2 == 0u);
    assert(s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    assert(s->mk2_prev_step == 0xFFu);
    assert(s->mk2_pending_slot == 0xFFu);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == REWORKD_NOTE_NONE);
    assert(s->cutoff_cc74 == 0x80u);
    assert(s->arp_gate == 50u);
    assert(s->lfsr16 == 0xACE1u);
    assert(reworkd_voice_get_vco_oct(0u) == 0);
    assert(reworkd_voice_get_vco_oct(1u) == 0);
    assert(reworkd_voice_get_vco_oct(2u) == 0);
}

static void test_stress_zero_stuck_notes_and_voice_modes(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t i;
    uint8_t found_root;
    uint8_t found_new;

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();

    /* 1. Poly3 Single-Trigger + Smart Voice Stealing (preserve lowest root) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u); /* VB_VOICE_POLY3 */
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    s->voice_cursor &= (uint8_t)(~REWORKD_VC_TRIG_MULTI_BIT);

    clear_all_events(&ctx);
    assert(reworkd_sim_midi_note_on(0u, 48u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 55u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
    assert(s->vco_notes[0] == 48u && s->vco_notes[1] == 55u && s->vco_notes[2] == 60u);
    assert(ctx.vco_event_count == 3u);
    assert(ctx.vco_events[0].mode_flags == 3u &&
           ctx.vco_events[1].mode_flags == 3u &&
           ctx.vco_events[2].mode_flags == 3u);
    /* Single-Trigger: only first note fires EG while voices stay active */
    assert(ctx.eg_event_count == 1u);
    assert(ctx.eg_events[0].is_on == 1u);

    /* 4th note triggers voice stealing while preserving lowest root (48) */
    assert(reworkd_sim_midi_note_on(0u, 64u, 110u) == 1u);
    found_root = 0u;
    found_new = 0u;
    for (i = 0u; i < 3u; ++i) {
        if (s->vco_notes[i] == 48u) {
            found_root = 1u;
        }
        if (s->vco_notes[i] == 64u) {
            found_new = 1u;
        }
    }
    assert(found_root == 1u);
    assert(found_new == 1u);
    assert(ctx.eg_event_count == 1u);

    /* Out-of-order Note-Off + Note-On vel=0 releases cleanly with zero stuck notes */
    assert(reworkd_sim_midi_note_on(0u, 64u, 0u) == 1u);
    assert(reworkd_sim_midi_note_off(0u, 48u) == 1u);
    assert(reworkd_sim_midi_note_off(0u, 55u) == 1u);
    assert(reworkd_sim_midi_note_off(0u, 60u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == REWORKD_NOTE_NONE);

    /* 2. Multi-Trigger mode re-triggers EG on every active voice note */
    s->voice_cursor |= REWORKD_VC_TRIG_MULTI_BIT;
    clear_all_events(&ctx);
    assert(reworkd_sim_midi_note_on(0u, 50u, 90u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 54u, 95u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 57u, 100u) == 1u);
    assert(ctx.eg_event_count == 3u);
    assert(ctx.eg_events[0].is_on == 1u && ctx.eg_events[1].is_on == 1u && ctx.eg_events[2].is_on == 1u);

    /* Rapid 30-cycle chord stress + CC 123 / CC 120 panic -> zero stuck notes */
    for (i = 0u; i < 30u; ++i) {
        uint8_t base = (uint8_t)(36u + (i % 24u));
        (void)reworkd_sim_midi_note_on(0u, base, 100u);
        (void)reworkd_sim_midi_note_on(0u, (uint8_t)(base + 4u), 100u);
        (void)reworkd_sim_midi_note_on(0u, (uint8_t)(base + 7u), 100u);
        (void)reworkd_sim_midi_note_on(0u, (uint8_t)(base + 11u), 100u);
        (void)reworkd_sim_midi_note_off(0u, (uint8_t)(base + 7u));
        (void)reworkd_sim_midi_note_off(0u, base);
    }
    reworkd_sim_midi_cc(0u, REWORKD_CC_ALL_NOTES_OFF, 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == REWORKD_NOTE_NONE);
    assert(ctx.all_notes_off_count == 1u);

    (void)reworkd_sim_midi_note_on(0u, 60u, 100u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_FLUSH_PANIC, 127u);
    assert(ctx.all_notes_off_count == 2u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ALL_NOTES_OFF, 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == REWORKD_NOTE_NONE);
    assert(ctx.all_notes_off_count == 3u);

    /* 3. VCO Cycle, Octave, Fifth, Chord, and Unison modes */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 110u); /* VB_VOICE_VCO_CYCLE */
    assert(s->voice_mode == (uint8_t)VB_VOICE_VCO_CYCLE);
    s->voice_cursor &= (uint8_t)(~REWORKD_VC_CURSOR_MASK);
    clear_all_events(&ctx);
    assert(reworkd_sim_midi_note_on(0u, 40u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 44u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 47u, 100u) == 1u);
    assert(ctx.vco_events[0].vco_idx == 0u);
    assert(ctx.vco_events[1].vco_idx == 1u);
    assert(ctx.vco_events[2].vco_idx == 2u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ALL_NOTES_OFF, 0u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 50u); /* VB_VOICE_OCTAVE */
    assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
    assert(s->vco_notes[0] == 60u && s->vco_notes[1] == 72u && s->vco_notes[2] == 48u);
    assert(reworkd_sim_midi_note_off(0u, 60u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE && s->vco_notes[2] == REWORKD_NOTE_NONE);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 70u); /* VB_VOICE_FIFTH */
    assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
    assert(s->vco_notes[0] == 60u && s->vco_notes[1] == 67u && s->vco_notes[2] == 72u);
    assert(reworkd_sim_midi_note_off(0u, 60u) == 1u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 90u); /* VB_VOICE_CHORD */
    reworkd_sim_midi_cc(0u, REWORKD_CC_CHORD_TYPE, 0x10u); /* Min */
    assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
    assert(s->vco_notes[0] == 60u && s->vco_notes[1] == 63u && s->vco_notes[2] == 67u);
    assert(reworkd_sim_midi_note_off(0u, 60u) == 1u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_CHORD_TYPE, 0x70u); /* Dim */
    assert(reworkd_vco_assign_hook(0u, (uint32_t)(60u << 8u), 3u) == 1u);
    assert(s->vco_notes[0] == 60u && s->vco_notes[1] == 63u && s->vco_notes[2] == 66u);
    assert(reworkd_vco_assign_hook(3u, (uint32_t)(60u << 8u), 3u) == 0u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 10u); /* VB_VOICE_UNISON */
    assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 0u);
    assert(s->vco_notes[0] == 60u && s->vco_notes[1] == 60u && s->vco_notes[2] == 60u);
    assert(reworkd_sim_midi_note_off(0u, 60u) == 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    /* 4. Direct reworkd_voice_note_on(..., 0u) note-off reinforcement (M-09 killer) */
    assert(reworkd_voice_note_on(0u, 64u, 100u) == 0u);
    assert(s->vco_notes[0] == 64u && s->vco_notes[1] == 64u && s->vco_notes[2] == 64u);
    assert(reworkd_voice_note_on(0u, 64u, 0u) == 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE &&
           s->vco_notes[1] == REWORKD_NOTE_NONE &&
           s->vco_notes[2] == REWORKD_NOTE_NONE);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u); /* VB_VOICE_POLY3 */
    s->voice_cursor &= (uint8_t)(~REWORKD_VC_CURSOR_MASK);
    assert(reworkd_voice_note_on(0u, 64u, 100u) == 1u);
    assert(s->vco_notes[0] == 64u);
    assert(reworkd_voice_note_on(0u, 64u, 0u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    /* 5. Boundary note == 0u in Octave/Chord modes (zero underflow) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 50u); /* VB_VOICE_OCTAVE */
    assert(reworkd_voice_note_on(0u, 0u, 100u) == 1u);
    assert(s->vco_notes[0] == 0u && s->vco_notes[1] == 12u && s->vco_notes[2] == 0u);
    assert(reworkd_voice_note_on(0u, 0u, 0u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE &&
           s->vco_notes[1] == REWORKD_NOTE_NONE &&
           s->vco_notes[2] == REWORKD_NOTE_NONE);
}

static void test_multi_3ch_independent_and_wrap(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;

    /* Base Ch 2 -> Ch 2 (VCO1), Ch 3 (VCO2), Ch 4 (VCO3), Ch 5 ignored */
    reworkd_sim_init(&ctx, 2u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(2u, REWORKD_CC_VOICE_MODE, 127u); /* VB_VOICE_MULTI_3CH (>= 118) */
    assert(s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH);

    clear_all_events(&ctx);
    assert(reworkd_sim_midi_note_on(2u, 36u, 90u) == 1u);
    assert(reworkd_sim_midi_note_on(3u, 48u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(4u, 60u, 110u) == 1u);
    assert(reworkd_sim_midi_note_on(5u, 72u, 120u) == 0u);

    assert(s->vco_notes[0] == 36u);
    assert(s->vco_notes[1] == 48u);
    assert(s->vco_notes[2] == 60u);
    assert(ctx.vco_event_count == 3u);
    assert(ctx.vco_events[0].vco_idx == 0u && ctx.vco_events[0].note_q8 == (36u << 8u));
    assert(ctx.vco_events[1].vco_idx == 1u && ctx.vco_events[1].note_q8 == (48u << 8u));
    assert(ctx.vco_events[2].vco_idx == 2u && ctx.vco_events[2].note_q8 == (60u << 8u));
    assert(ctx.eg_event_count == 3u);
    assert(ctx.eg_events[0].vco_mask == 0x01u);
    assert(ctx.eg_events[1].vco_mask == 0x02u);
    assert(ctx.eg_events[2].vco_mask == 0x04u);

    /* Release Ch 3 only -> VCO2 off, VCO1 and VCO3 remain sounding */
    assert(reworkd_sim_midi_note_off(3u, 48u) == 1u);
    assert(s->vco_notes[0] == 36u);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == 60u);

    /* Slave channel CC 123 panic flushes all 3 VCOs */
    reworkd_sim_midi_cc(4u, REWORKD_CC_ALL_NOTES_OFF, 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert(s->vco_notes[2] == REWORKD_NOTE_NONE);

    /* Wrap test 1: base_channel = 14 (MIDI Ch 15) -> Ch 14, 15, 0 */
    reworkd_sim_init(&ctx, 14u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(14u, REWORKD_CC_VOICE_MODE, 118u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_MULTI_3CH);
    assert(reworkd_sim_midi_note_on(14u, 41u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(15u, 53u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 65u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(1u, 77u, 100u) == 0u);
    assert(s->vco_notes[0] == 41u && s->vco_notes[1] == 53u && s->vco_notes[2] == 65u);

    /* Wrap test 2: base_channel = 15 (MIDI Ch 16) -> Ch 15, 0, 1 */
    reworkd_sim_init(&ctx, 15u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(15u, REWORKD_CC_VOICE_MODE, 120u);
    assert(reworkd_sim_midi_note_on(15u, 38u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(0u, 50u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(1u, 62u, 100u) == 1u);
    assert(reworkd_sim_midi_note_on(2u, 74u, 100u) == 0u);
    assert(s->vco_notes[0] == 38u && s->vco_notes[1] == 50u && s->vco_notes[2] == 62u);
    assert(reworkd_sim_midi_note_off(0u, 50u) == 1u);
    assert(s->vco_notes[1] == REWORKD_NOTE_NONE);
}

static void run_arp_steps_and_collect(reworkd_sim_ctx_t *ctx, uint8_t div_ticks,
                                      uint8_t steps, uint8_t *out_notes) {
    uint8_t st;
    uint8_t t;
    for (st = 0u; st < steps; ++st) {
        assert(ctx->vco_event_count > 0u);
        out_notes[st] = (uint8_t)(ctx->vco_events[ctx->vco_event_count - 1u].note_q8 >> 8u);
        if (st + 1u < steps) {
            for (t = 0u; t < div_ticks; ++t) {
                reworkd_sim_clock_tick();
            }
        }
    }
}

static void test_arpeggiator_full_engine(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t seq[8];
    uint8_t rand_a[6];
    uint8_t rand_b[6];
    uint8_t i;

    const uint8_t div_cc_vals[6] = { 0u, 30u, 50u, 70u, 90u, 110u };
    const uint8_t div_expected[6] = { 24u, 12u, 8u, 6u, 4u, 3u };

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u); /* Poly3 so VCO events fire directly */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_OCTAVES, 0u);  /* 1 oct */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 70u);     /* 1/16 = 6 ticks */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_GATE, 127u);   /* 100% gate */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_TX_ECHO, 127u);
    assert(reworkd_arp_is_enabled() == 1u);
    assert(s->arp_gate == 100u);

    /* 1. Verify all 6 24-PPQN divisions */
    for (i = 0u; i < 6u; ++i) {
        reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, div_cc_vals[i]);
        assert(reworkd_arp_step_ticks_for_current() == div_expected[i]);
    }
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 70u); /* Back to 1/16 (6 ticks) */

    /* 2. Mode UP (sorted: 60, 64, 67 despite arrival 60, 67, 64) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 0u);
    clear_all_events(&ctx);
    reworkd_sim_midi_note_on(0u, 60u, 110u);
    reworkd_sim_midi_note_on(0u, 67u, 110u);
    reworkd_sim_midi_note_on(0u, 64u, 110u);
    assert(s->arp_count == 3u);
    assert(ctx.midi_tx_count >= 3u);
    assert(ctx.midi_tx_bytes[0] == 0x90u && ctx.midi_tx_bytes[1] == 60u && ctx.midi_tx_bytes[2] == 110u);
    reworkd_sim_midi_realtime(0xFAu); /* Align step 0 after full chord insertion */
    run_arp_steps_and_collect(&ctx, 6u, 6u, seq);
    assert(seq[0] == 60u && seq[1] == 64u && seq[2] == 67u);
    assert(seq[3] == 60u && seq[4] == 64u && seq[5] == 67u);

    /* 3. Mode DOWN */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 30u);
    reworkd_sim_midi_realtime(0xFAu); /* Start resets to step 0 */
    run_arp_steps_and_collect(&ctx, 6u, 6u, seq);
    assert(seq[0] == 67u && seq[1] == 64u && seq[2] == 60u);
    assert(seq[3] == 67u && seq[4] == 64u && seq[5] == 60u);

    /* 4. Mode UP-DOWN */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 60u);
    reworkd_sim_midi_realtime(0xFAu);
    run_arp_steps_and_collect(&ctx, 6u, 6u, seq);
    assert(seq[0] == 60u && seq[1] == 64u && seq[2] == 67u);
    assert(seq[3] == 64u && seq[4] == 60u && seq[5] == 64u);

    /* 5. Mode ORDER (arrival order: 60, 67, 64) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 90u);
    reworkd_sim_midi_realtime(0xFAu);
    run_arp_steps_and_collect(&ctx, 6u, 6u, seq);
    assert(seq[0] == 60u && seq[1] == 67u && seq[2] == 64u);
    assert(seq[3] == 60u && seq[4] == 67u && seq[5] == 64u);

    /* 6. Mode RANDOM (deterministic LFSR) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 120u);
    s->lfsr16 = 0x1234u;
    s->lfo_phase_hi = 0u;
    reworkd_sim_midi_realtime(0xFAu);
    run_arp_steps_and_collect(&ctx, 6u, 6u, rand_a);
    s->lfsr16 = 0x1234u;
    s->lfo_phase_hi = 0u;
    reworkd_sim_midi_realtime(0xFAu);
    run_arp_steps_and_collect(&ctx, 6u, 6u, rand_b);
    for (i = 0u; i < 6u; ++i) {
        assert(rand_a[i] == rand_b[i]);
        assert(rand_a[i] == 60u || rand_a[i] == 64u || rand_a[i] == 67u);
    }

    /* 7. UP-DOWN 1-note edge case (no underflow / wrap) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_FLUSH_PANIC, 127u);
    assert(s->arp_count == 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 60u);
    reworkd_sim_midi_note_on(0u, 52u, 100u);
    run_arp_steps_and_collect(&ctx, 6u, 3u, seq);
    assert(seq[0] == 52u && seq[1] == 52u && seq[2] == 52u);
    reworkd_sim_midi_note_off(0u, 52u);
    assert(s->arp_count == 0u && s->arp_active_note == REWORKD_NOTE_NONE);

    /* 8. 4 Octaves saturation clamping at <= 127 (M-08 killer: SRAM + MIDI TX Echo) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 0u);      /* UP */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_OCTAVES, 96u);  /* 4 octaves */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_TX_ECHO, 127u); /* MIDI TX Echo ON */
    clear_all_events(&ctx);
    reworkd_sim_midi_note_on(0u, 115u, 100u);
    reworkd_sim_midi_note_on(0u, 120u, 100u);
    /* Step through all 8 steps (oct0: 115, 120; oct1..3: 127, 127) and assert at every step */
    {
        uint8_t st;
        uint8_t t;
        uint8_t v;
        uint16_t tx_idx;
        uint8_t tx_note_on_127_count = 0u;

        for (st = 0u; st < 8u; ++st) {
            uint8_t expected = (st == 0u) ? 115u : ((st == 1u) ? 120u : 127u);
            uint8_t tx_status;
            uint8_t tx_note;

            assert(ctx.vco_event_count > 0u);
            seq[st] = (uint8_t)(ctx.vco_events[ctx.vco_event_count - 1u].note_q8 >> 8u);
            assert(seq[st] == expected);
            assert(s->arp_active_note <= 127u);
            assert(s->arp_active_note == expected);
            if (st >= 2u) {
                assert(s->arp_active_note == 127u);
            }
            for (v = 0u; v < 3u; ++v) {
                assert(s->vco_notes[v] <= 127u || s->vco_notes[v] == REWORKD_NOTE_NONE);
            }
            assert(ctx.midi_tx_count >= 3u);
            tx_status = ctx.midi_tx_bytes[ctx.midi_tx_count - 3u];
            tx_note = ctx.midi_tx_bytes[ctx.midi_tx_count - 2u];
            assert(tx_status == 0x90u);
            assert(tx_note >= 115u && tx_note <= 127u);
            assert(tx_note == expected);
            if (st >= 2u) {
                assert(tx_note == 127u);
            }

            if (st + 1u < 8u) {
                for (t = 0u; t < 6u; ++t) {
                    reworkd_sim_clock_tick();
                }
            }
        }

        assert(ctx.midi_tx_count == 3u + (7u * 6u));
        for (tx_idx = 0u; tx_idx + 2u < ctx.midi_tx_count; tx_idx = (uint16_t)(tx_idx + 3u)) {
            if ((ctx.midi_tx_bytes[tx_idx] & 0xF0u) == 0x90u) {
                uint8_t emitted_note = ctx.midi_tx_bytes[tx_idx + 1u];
                assert(emitted_note >= 115u && emitted_note <= 127u);
                if (emitted_note == 127u) {
                    tx_note_on_127_count = (uint8_t)(tx_note_on_127_count + 1u);
                }
            }
        }
        assert(tx_note_on_127_count == 6u);
    }
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_FLUSH_PANIC, 127u);

    /* 8b. Note == 0u in arp without underflow + direct reworkd_arp_note_on(64u, 0u) (M-09) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_OCTAVES, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_LATCH, 0u);
    reworkd_arp_note_on(0u, 100u);
    assert(s->arp_count == 1u);
    assert(s->arp_active_note == 0u);
    assert(s->vco_notes[0] <= 127u || s->vco_notes[0] == REWORKD_NOTE_NONE);
    reworkd_arp_note_on(0u, 0u);
    assert(s->arp_count == 0u);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);

    reworkd_arp_note_on(64u, 100u);
    assert(s->arp_count == 1u);
    assert(s->arp_notes[0] == 64u);
    assert(s->arp_active_note == 64u);
    reworkd_arp_note_on(64u, 0u);
    assert(s->arp_count == 0u);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);

    /* 9. Gate 5..100% + Swing 50..75% */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_OCTAVES, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 0u);   /* 1/4 = 24 ticks */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_GATE, 0u);  /* 5% gate */
    assert(s->arp_gate == 5u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_GATE, 60u); /* ~50% gate */
    assert(reworkd_arp_gate_ticks_for_step(24u) == 12u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_SWING, 127u); /* 75% swing */
    s->arp_step_idx = 0u;
    assert(reworkd_arp_step_ticks_for_current() == 36u); /* even */
    s->arp_step_idx = 1u;
    assert(reworkd_arp_step_ticks_for_current() == 12u); /* odd */
    assert((36u + 12u) == 48u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_SWING, 0u);

    /* Gate-off mid-step on clock ticks */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 70u);   /* 6 ticks */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_GATE, 64u);  /* ~52% -> 3 ticks */
    clear_all_events(&ctx);
    reworkd_sim_midi_note_on(0u, 60u, 100u);
    assert(s->arp_active_note == 60u);
    reworkd_sim_clock_tick();
    reworkd_sim_clock_tick();
    assert(s->arp_active_note == 60u);
    reworkd_sim_clock_tick(); /* elapsed == 3 >= gate_ticks (3) -> gate off */
    assert(s->arp_active_note == REWORKD_NOTE_NONE);
    assert(reworkd_arp_get_state() == (uint8_t)VB_ARP_STATE_GATE_OFF);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_FLUSH_PANIC, 127u);

    /* 10. Latch hold & release + MIDI Stop 0xFC */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_GATE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_LATCH, 127u);
    reworkd_sim_midi_note_on(0u, 48u, 100u);
    reworkd_sim_midi_note_on(0u, 52u, 100u);
    reworkd_sim_midi_note_off(0u, 48u);
    reworkd_sim_midi_note_off(0u, 52u);
    assert(s->arp_count == 2u);
    assert(reworkd_arp_get_state() == (uint8_t)VB_ARP_STATE_LATCHED);
    reworkd_sim_midi_realtime(0xFAu);
    run_arp_steps_and_collect(&ctx, 6u, 4u, seq);
    assert(seq[0] == 48u && seq[1] == 52u && seq[2] == 48u && seq[3] == 52u);

    /* New note replaces latched chord */
    reworkd_sim_midi_note_on(0u, 60u, 100u);
    assert(s->arp_count == 1u && s->arp_sorted[0] == 60u);
    reworkd_sim_midi_note_off(0u, 60u);
    assert(s->arp_count == 1u);

    /* 0xFC Stop silences active note immediately while keeping latched chord */
    reworkd_sim_midi_realtime(0xFCu);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);

    /* Disabling Latch while holding releases cleanly */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_LATCH, 0u);
    assert(s->arp_count == 0u);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    /* 11. Touch Keyboard Ingestion */
    ctx.ui_mode = 0x02u; /* Non-play mode ignored */
    assert(reworkd_sim_touch_update(0x0005u) == 0u);
    assert(s->arp_count == 0u);

    ctx.ui_mode = 0x00u; /* Play mode: touch_octave = 2 -> base 21 + 24 = 45 */
    ctx.prev_touch_mask = 0u;
    assert(reworkd_sim_touch_update(0x0005u) == 1u);
    assert(s->arp_count == 2u);
    assert(s->arp_sorted[0] == 45u && s->arp_sorted[1] == 47u);
    assert(reworkd_sim_touch_update(0x0000u) == 1u);
    assert(s->arp_count == 0u);

    /* 12. 16-note cap + CC 119 & CC 123 panic flush */
    for (i = 0u; i < 20u; ++i) {
        reworkd_sim_midi_note_on(0u, (uint8_t)(40u + i), 100u);
    }
    assert(s->arp_count == 16u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_FLUSH_PANIC, 127u);
    assert(s->arp_count == 0u);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE && s->vco_notes[1] == REWORKD_NOTE_NONE && s->vco_notes[2] == REWORKD_NOTE_NONE);

    reworkd_sim_midi_note_on(0u, 60u, 100u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ALL_NOTES_OFF, 0u);
    assert(s->arp_count == 0u);
    assert(s->arp_active_note == REWORKD_NOTE_NONE);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    /* 13. Touch Keyboard Poly3 with Arp OFF (reworkd_touch_arp_ingest) */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.ui_mode = 0x00u;
    ctx.touch_octave = 2u;
    ctx.prev_touch_mask = 0u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u); /* VB_VOICE_POLY3 */
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    clear_all_events(&ctx);
    assert(reworkd_sim_touch_update(0x0001u) == 1u);
    assert(ctx.vco_event_count == 1u && ctx.vco_events[0].mode_flags == 2u);
    assert(reworkd_sim_touch_update(0x0011u) == 1u);
    assert(reworkd_sim_touch_update(0x0091u) == 1u);
    assert(s->vco_notes[0] == 45u && s->vco_notes[1] == 49u && s->vco_notes[2] == 52u);

    /* Release-before-press swap in same scan frame (0x0091 -> 0x0181: release key 4, press key 8 = note 53) */
    assert(reworkd_touch_arp_ingest(0x0181u, 0x0091u, 0x00u) == 1u);
    assert(s->vco_notes[0] == 45u && s->vco_notes[1] == 53u && s->vco_notes[2] == 52u);

    /* Releasing all keys leaves zero stuck notes */
    assert(reworkd_touch_arp_ingest(0x0000u, 0x0181u, 0x00u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE &&
           s->vco_notes[1] == REWORKD_NOTE_NONE &&
           s->vco_notes[2] == REWORKD_NOTE_NONE);

    /* Switching back to VB_VOICE_UNISON with Arp OFF returns 0u */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(reworkd_touch_arp_ingest(0x0001u, 0x0000u, 0x00u) == 0u);
}

static void test_livesp16_modulation_and_v201_parity(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint32_t pwm_mid;
    uint32_t pwm_low;
    uint32_t pwm_high;
    int8_t sah_a;
    int8_t sah_b;
    int16_t drift_a[3];
    int16_t drift_b[3];
    uint8_t i;

    const char *expected_off[8] = { "ArPo", "Ltc0", "AtX0", "PLy0", "dEn0", "VLo0", "drF0", "CCt0" };
    const char *expected_on[8]  = { "ArP1", "Ltc1", "AtX1", "PLy1", "dEn1", "VLo1", "drF1", "CCt1" };

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();

    /* 1. Cutoff CC 74 + reworkd_sim_dsp_isr_fast clamping */
    pwm_mid = reworkd_sim_dsp_isr_fast(0x00500000u);
    assert(pwm_mid == 0x00500000u); /* pot-follow bypass (0x80) */

    reworkd_sim_midi_cc(0u, REWORKD_CC_FILTER_CUTOFF, 0u);
    pwm_low = reworkd_sim_dsp_isr_fast(0x00500000u);
    assert(pwm_low < pwm_mid);
    assert(reworkd_sim_dsp_isr_fast(0u) == 0x00010000u); /* lower clamp */

    reworkd_sim_midi_cc(0u, REWORKD_CC_FILTER_CUTOFF, 127u);
    pwm_high = reworkd_sim_dsp_isr_fast(0x00500000u);
    assert(pwm_high > pwm_mid);
    assert(reworkd_sim_dsp_isr_fast(0x02000000u) == 0x00F8FFFFu); /* upper clamp */

    /* 2. Velocity -> VCF Accent + vel=0 as Note-Off */
    reworkd_sim_glob_commit(0x2061u); /* Enable bit 13 (VLo1) preserving stock 0x0061 */
    assert((ctx.glob_flags & 0x00FFu) == 0x0061u);
    assert((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_FILTER_CUTOFF, 60u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_FILTER_RESO_ACCENT, 96u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VEL_ACCENT_THRESH, 80u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VEL_TO_CUTOFF, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VEL_TO_AMP, 64u);

    reworkd_sim_midi_note_on(0u, 48u, 40u); /* below thresh -> no boost */
    assert(s->cutoff_cc74 == 60u);
    reworkd_sim_midi_note_on(0u, 48u, 0u);  /* vel=0 -> Note-Off, no boost */
    assert(s->cutoff_cc74 == 60u);
    reworkd_sim_midi_note_on(0u, 48u, 120u); /* >= thresh -> accent boost */
    assert(s->cutoff_cc74 > 60u && s->cutoff_cc74 <= 127u);

    /* 3. Dual ADSR (CC 70, 72..79) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ENV_TOPOLOGY, 127u);
    assert((s->lfo_cfg & REWORKD_LFO_DUAL_ENV_BIT) != 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCA_ATTACK, 11u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCA_DECAY, 22u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCA_SUSTAIN, 33u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCA_RELEASE, 44u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCF_DECAY, 55u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCF_SUSTAIN, 66u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCF_RELEASE, 77u);
    assert(s->vca_adsr[0] == 11u && s->vca_adsr[1] == 22u && s->vca_adsr[2] == 33u && s->vca_adsr[3] == 44u);
    assert(s->vcf_adsr[1] == 55u && s->vcf_adsr[2] == 66u && s->vcf_adsr[3] == 77u);

    /* 4. LFO 2.0 (5 waveforms incl. S&H, Clock Sync, Mod Wheel CC 1, Amp Depth CC 30) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_SYNC_DIV, 110u); /* div 5 (1/32, inc 21) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_CUTOFF_DEPTH, 100u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_AMP_DEPTH, 80u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_MOD_WHEEL, 64u);
    assert(s->mod_wheel == 64u);

    for (i = 0u; i < 5u; ++i) {
        const uint8_t wave_cc[5] = { 0u, 30u, 60u, 90u, 120u };
        /* Independent literals from the LFO 2.0 contract (phase 0 / phase 192):
         * TRI -127/-1, SAW_DOWN 127/-65, SAW_UP -127/65, SQUARE 127/-127. */
        static const int8_t exp_ph0[4]   = { -127, 127, -127, 127 };
        static const int8_t exp_ph192[4] = { -1, -65, 65, -127 };
        int8_t samp;
        reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_WAVE, wave_cc[i]);
        assert((s->lfo_cfg & REWORKD_LFO_WAVE_MASK) == i);
        s->lfo_phase_hi = 0u;
        samp = reworkd_lfo2_sample_bipolar();
        if (i < 4u) {
            assert(samp == exp_ph0[i]);
        } else {
            /* S&H returns the latched LFSR high byte and never the -128 sentinel */
            int8_t latched = (int8_t)((s->lfsr16 >> 8u) & 0xFFu);
            assert(samp == ((latched == -128) ? (int8_t)-127 : latched));
            assert(samp != -128);
        }
        s->lfo_phase_hi = 192u;
        samp = reworkd_lfo2_sample_bipolar();
        if (i < 4u) {
            assert(samp == exp_ph192[i]);
        } else {
            int8_t latched = (int8_t)((s->lfsr16 >> 8u) & 0xFFu);
            assert(samp == ((latched == -128) ? (int8_t)-127 : latched));
        }
    }

    /* S&H holds value across non-wrapping ticks and updates on phase wrap */
    reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_WAVE, 120u); /* S&H */
    s->lfo_phase_hi = 0u;
    sah_a = reworkd_lfo2_sample_bipolar();
    reworkd_sim_clock_tick(); /* +21 -> 21 (no wrap) */
    sah_b = reworkd_lfo2_sample_bipolar();
    assert(sah_a == sah_b);
    for (i = 0u; i < 15u; ++i) {
        reworkd_sim_clock_tick(); /* wraps 256 */
    }
    (void)reworkd_sim_dsp_isr_fast(0x00500000u);
    assert(ctx.last_dsp_cutoff_pwm >= 0x00010000u && ctx.last_dsp_cutoff_pwm <= 0x00F8FFFFu);
    reworkd_sim_midi_aftertouch(0u, 99u);
    assert(s->mod_wheel == 99u);

    /* 5. Waveforms (CC 17..19), Mutes (CC 20..22), Octaves (CC 102..104), Drift (CC 16) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO1_WAVE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO2_WAVE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO3_WAVE, 127u);
    assert(ctx.wave_mask == 0x05u);
    assert((s->vco_wave_mask & 0x0Fu) == 0x0Du);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO2_MUTE, 127u);
    assert((s->vco_mute_mask & 0x02u) != 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO2_MUTE, 0u);
    assert((s->vco_mute_mask & 0x02u) == 0u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO1_OCT, 0u);   /* -1 */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO2_OCT, 64u);  /*  0 */
    reworkd_sim_midi_cc(0u, REWORKD_CC_VCO3_OCT, 127u); /* +1 */
    assert(reworkd_voice_get_vco_oct(0u) == -1);
    assert(reworkd_voice_get_vco_oct(1u) == 0);
    assert(reworkd_voice_get_vco_oct(2u) == 1);

    reworkd_sim_midi_cc(0u, REWORKD_CC_ANALOG_DRIFT, 0u);
    reworkd_voice_compute_drift_q8(drift_a);
    assert(drift_a[0] == 0 && drift_a[1] == 0 && drift_a[2] == 0);

    reworkd_sim_midi_cc(0u, REWORKD_CC_ANALOG_DRIFT, 127u);
    s->lfsr16 = 0xBEEFu;
    reworkd_voice_compute_drift_q8(drift_a);
    s->lfsr16 = 0xBEEFu;
    reworkd_voice_compute_drift_q8(drift_b);
    for (i = 0u; i < 3u; ++i) {
        assert(drift_a[i] == drift_b[i]);
        assert(drift_a[i] >= -39 && drift_a[i] <= 39);
    }

    /* 6. Program Change 0..15 and 16..127 deterministic no-op */
    reworkd_sim_midi_program_change(0u, 3u);
    assert(reworkd_ext_get_program(s) == 3u);
    assert(ctx.active_pattern[REWORKD_PATTERN_VEL_OFFSET] == (uint8_t)(80u + 3u * 4u));

    reworkd_sim_midi_program_change(0u, 11u); /* Factory slot 3 */
    assert(reworkd_ext_get_program(s) == 11u);
    assert(ctx.active_pattern[REWORKD_PATTERN_VEL_OFFSET] == (uint8_t)(100u + 3u * 2u));

    reworkd_sim_midi_program_change(0u, 16u); /* no-op */
    reworkd_sim_midi_program_change(0u, 127u); /* no-op */
    assert(reworkd_ext_get_program(s) == 11u);
    assert(ctx.active_pattern[REWORKD_PATTERN_VEL_OFFSET] == (uint8_t)(100u + 3u * 2u));

    /* 7. Global Steps 9..16 (GLOB 0xFF00) preserving stock bits 0..7 (0x00FF) */
    for (i = 0u; i < 8u; ++i) {
        assert(strcmp(reworkd_sim_glob_get_label((uint8_t)(8u + i), 0u), expected_off[i]) == 0);
        assert(strcmp(reworkd_sim_glob_get_label((uint8_t)(8u + i), 1u), expected_on[i]) == 0);
    }
    assert(strcmp(reworkd_sim_glob_get_label(0u, 1u), "Err ") == 0);
    reworkd_glob_ext_ui_entry(15u, 1u);
    assert(strcmp(ctx.last_7seg, "CCt1") == 0);

    reworkd_sim_glob_commit(0xAA61u); /* Keep stock 0x61, set REWORKD 0xAA */
    assert(ctx.glob_flags == 0xAA61u);
    assert((ctx.glob_flags & 0x00FFu) == 0x0061u);

    clear_all_events(&ctx);
    ctx.seq_playing = 1u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_FLASH_SAVE_REQ, 127u);
    assert(ctx.flash_commit_count == 0u);
    reworkd_sim_main_poll();
    assert(ctx.flash_commit_count == 0u);
    ctx.seq_playing = 0u;
    reworkd_sim_main_poll();
    assert(ctx.flash_commit_count == 1u);

    /* 8. v2.01 parity: reworkd_sim_step_tx reads +0xD0 + step_idx + active step mask */
    reworkd_sim_midi_cc(0u, REWORKD_CC_STEP_VEL_IDX, 5u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_STEP_VEL_VAL, 91u);
    assert(ctx.active_pattern[REWORKD_PATTERN_VEL_OFFSET + 5u] == 91u);
    clear_all_events(&ctx);
    reworkd_sim_step_tx(62u, 5u);
    assert(ctx.midi_tx_count == 3u);
    assert(ctx.midi_tx_bytes[0] == 0x90u);
    assert(ctx.midi_tx_bytes[1] == 62u);
    assert(ctx.midi_tx_bytes[2] == 91u);

    reworkd_sim_midi_cc(0u, REWORKD_CC_ACTIVE_STEP_LOW, 0x55u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ACTIVE_STEP_MID, 0x2Au);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ACTIVE_STEP_HIGH, 0x01u);
    assert(ctx.active_step_mask == (uint16_t)(0x0055u | (0x2Au << 7u) | (0x01u << 14u)));
}

static void test_midi_clamp7_and_sysex_qa_guard(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t snapshot;
    uint16_t b;
    uint8_t prev_prog;

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();

    /* 1. Corrupt MIDI data1/data2 bytes (0x80..0xFF) clamped strictly <= 127 */
    assert(reworkd_midi_clamp7(-1) == 0u);
    assert(reworkd_midi_clamp7(0) == 0u);
    assert(reworkd_midi_clamp7(127) == 127u);
    for (b = 0x80u; b <= 0xFFu; ++b) {
        assert(reworkd_midi_clamp7((int32_t)b) == 127u);
    }

    reworkd_midi_cc_dispatch(0u, REWORKD_CC_FILTER_CUTOFF, 0x80u);
    assert(s->cutoff_cc74 == 127u);
    reworkd_midi_cc_dispatch(0u, REWORKD_CC_FILTER_CUTOFF, 0xFFu);
    assert(s->cutoff_cc74 == 127u);
    reworkd_midi_cc_dispatch(0u, REWORKD_CC_MOD_WHEEL, 0xC3u);
    assert(s->mod_wheel == 127u);

    /* Corrupt Program Change & Aftertouch bytes >= 0x80 clamp to 127 (PC >= 16 -> deterministic no-op) */
    reworkd_sim_midi_program_change(0u, 2u);
    prev_prog = reworkd_ext_get_program(s);
    assert(prev_prog == 2u);
    assert(reworkd_midi_rx_ext(0u, 0xC0u, 0x85u, 0xFFu) == 0u);
    assert(reworkd_ext_get_program(s) == 2u);
    assert(reworkd_midi_rx_ext(0u, 0xD0u, 0xFEu, 0x99u) == 0u);
    assert(s->mod_wheel == 127u);

    /* 2. Stock vs REWORKD CC classification (zero collisions) */
    assert(reworkd_midi_is_stock_cc(5u) == 1u);
    assert(reworkd_midi_is_stock_cc(11u) == 1u);
    assert(reworkd_midi_is_stock_cc(40u) == 1u);
    assert(reworkd_midi_is_stock_cc(49u) == 1u);
    assert(reworkd_midi_is_stock_cc(123u) == 1u);
    assert(reworkd_midi_is_stock_cc(REWORKD_CC_FILTER_CUTOFF) == 0u);
    assert(reworkd_midi_is_stock_cc(REWORKD_CC_ARP_ENABLE) == 0u);

    /* 3. SysEx QA sequence (F0 42 22 22 03) outside Test Mode never triggers QA or mutates SRAM */
    clear_all_events(&ctx);
    memcpy(&snapshot, s, sizeof(reworkd_sram_t));
    assert(reworkd_midi_rx_ext(0u, 0xF0u, 0x42u, 0x22u) == 0u);
    assert(reworkd_midi_rx_ext(0u, 0xF0u, 0x22u, 0x03u) == 0u);
    reworkd_midi_cc_dispatch(0u, 0xF0u, 0x42u);
    assert(memcmp(&snapshot, s, sizeof(reworkd_sram_t)) == 0);
    assert(ctx.flash_commit_count == 0u);
    assert(ctx.vco_event_count == 0u);
    assert(ctx.eg_event_count == 0u);
    assert(ctx.midi_tx_count == 0u);
}

static void test_latch_on_play_arp_rec_16_and_bughunt_guards(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint16_t tick;

    /* 1. Latch-on-Play (seq_playing guard) */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_LATCH, 127u);

    ctx.seq_playing = 0u;
    reworkd_arp_note_on(48u, 100u);
    assert(s->arp_count == 1u);
    reworkd_arp_note_off(48u);
    assert(s->arp_count == 0u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) == 0u);

    ctx.seq_playing = 1u;
    reworkd_arp_note_on(48u, 100u);
    reworkd_arp_note_on(52u, 100u);
    reworkd_arp_note_off(48u);
    reworkd_arp_note_off(52u);
    assert(s->arp_count == 2u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);

    ctx.seq_playing = 0u;
    reworkd_arp_ppqn_tick();
    assert(s->arp_count == 0u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) == 0u);

    /* 2. reworkd_arp_toggle_latch_ui() */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    assert((s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u);

    reworkd_arp_toggle_latch_ui();
    assert((s->arp_cfg & REWORKD_ARP_CFG_LATCH) != 0u);
    assert(strcmp(ctx.last_7seg, "Ltc1") == 0);

    ctx.seq_playing = 1u;
    reworkd_arp_note_on(60u, 100u);
    reworkd_arp_note_off(60u);
    assert(s->arp_count == 1u);
    assert(((s->ext_status & REWORKD_EXT_HELD_MASK) >> REWORKD_EXT_HELD_SHIFT) == 0u);

    reworkd_arp_toggle_latch_ui();
    assert((s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u);
    assert(strcmp(ctx.last_7seg, "Ltc0") == 0);
    assert(s->arp_count == 0u);

    /* Verify removed HOLD REC + TAP PLAY button combo passes through to stock cleanly */
    ctx.ui_mode = 0x00u;
    ctx.stock_button_count = 0u;
    memset(ctx.last_7seg, 0, sizeof(ctx.last_7seg));
    assert(reworkd_sim_button(3u, 1u) == 0u);
    assert(reworkd_sim_button(2u, 1u) == 0u);
    assert(reworkd_sim_button(2u, 0u) == 0u);
    assert(reworkd_sim_button(3u, 0u) == 0u);
    assert(ctx.stock_button_count == 4u);
    assert((s->arp_cfg & REWORKD_ARP_CFG_LATCH) == 0u);
    assert(strcmp(ctx.last_7seg, "Ltc1") != 0);

    /* 3. Wave 2 SoD: removed Arp-Rec-16 auto-start / 16-step auto-disarm+flush.
     * (a) Stopped + REC armed + touch does NOT force-start PLAY. */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.seq_playing = 0u;
    ctx.seq_rec_armed = 1u;
    ctx.touch_octave = 2u;
    ctx.ui_mode = 0x00u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 64u); /* 6 PPQN ticks/step */
    assert(reworkd_arp_step_ticks_for_current() == 6u);

    assert(reworkd_sim_touch_update(0x0001u) == 1u);
    assert(ctx.seq_playing == 0u);
    assert(ctx.seq_rec_armed == 1u);
    assert(s->arp_count == 1u);
    assert((s->glob_pending & 0x04u) == 0u);
    assert(reworkd_sim_touch_update(0x0000u) == 1u);
    assert(ctx.seq_playing == 0u);
    assert(ctx.seq_rec_armed == 1u);
    assert(s->arp_count == 0u);

    /* (b) Playing + Latch ON + 3-note chord latched + REC armed keeps
     * arpeggiating past 16 steps (20 steps / 120 ticks) without disarming
     * REC and without flushing the latched notes. */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.seq_playing = 1u;
    ctx.seq_rec_armed = 1u;
    ctx.touch_octave = 2u;
    ctx.ui_mode = 0x00u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_LATCH, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 64u);
    assert((s->arp_cfg & REWORKD_ARP_CFG_LATCH) != 0u);
    reworkd_arp_note_on(48u, 100u);
    reworkd_arp_note_on(52u, 100u);
    reworkd_arp_note_on(55u, 100u);
    reworkd_arp_note_off(48u);
    reworkd_arp_note_off(52u);
    reworkd_arp_note_off(55u);
    assert(s->arp_count == 3u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    for (tick = 0u; tick < 120u; ++tick) {
        reworkd_arp_ppqn_tick();
    }
    assert(ctx.seq_rec_armed == 1u);
    assert(s->arp_count == 3u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    assert((s->glob_pending & 0x04u) == 0u);

    /* 4. BugHunt #2 (Live OCTAVE shift while holding key) */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.seq_playing = 1u;
    ctx.ui_mode = 0x00u;
    ctx.touch_octave = 2u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    assert(reworkd_sim_touch_update(0x0001u) == 1u);
    assert(s->arp_count == 1u && s->arp_notes[0] == 45u);

    ctx.touch_octave = 3u;
    assert(reworkd_sim_touch_update(0x0011u) == 1u);
    assert(s->arp_count == 2u);
    assert(s->arp_sorted[0] == 57u && s->arp_sorted[1] == 61u);
    assert(reworkd_sim_touch_update(0x0000u) == 1u);
    assert(s->arp_count == 0u);

    /* Same live octave shift check in VB_VOICE_POLY3 (Arp OFF) */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.ui_mode = 0x00u;
    ctx.touch_octave = 2u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u);
    assert(reworkd_sim_touch_update(0x0001u) == 1u);
    assert(s->vco_notes[0] == 45u);
    ctx.touch_octave = 3u;
    assert(reworkd_sim_touch_update(0x0011u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE &&
           s->vco_notes[1] == 57u &&
           s->vco_notes[2] == 61u);
    assert(reworkd_sim_touch_update(0x0000u) == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE &&
           s->vco_notes[1] == REWORKD_NOTE_NONE &&
           s->vco_notes[2] == REWORKD_NOTE_NONE);

    /* 5. BugHunt #3 (STEP REC ui_mode == 0x27 passthrough) */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    assert(reworkd_touch_arp_ingest(0x0001u, 0x0000u, 0x27u) == 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u);
    assert(reworkd_touch_arp_ingest(0x0001u, 0x0000u, 0x27u) == 0u);
}

static void mk2_open_via_double_tap(reworkd_sim_ctx_t *ctx, uint8_t gap_4ms) {
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(ctx, gap_4ms);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
}

static void mk2_tap_pad_at(reworkd_sim_ctx_t *ctx, uint8_t pad_0_15, const char *expected_label, int line) {
    uint16_t mask = (uint16_t)(1u << pad_0_15);
    assert(reworkd_sim_touch_ui(mask) == 1u);
    reworkd_sim_advance_4ms(ctx, 10u);
    reworkd_sim_main_poll();
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    if (expected_label != NULL) {
        if (strcmp(ctx->last_7seg, expected_label) != 0) {
            fprintf(stderr, "  mk2_tap_pad(line %d, pad=%u): expected \"%s\" got \"%s\"\n",
                    line, (unsigned)pad_0_15, expected_label, ctx->last_7seg);
        }
        assert(strcmp(ctx->last_7seg, expected_label) == 0);
    }
}

#define mk2_tap_pad(c, p, l) mk2_tap_pad_at((c), (p), (l), __LINE__)

static uint8_t mk2_xor15(const uint8_t b[16]) {
    uint8_t xr = 0u;
    uint8_t i;
    for (i = 0u; i < 15u; ++i) {
        xr ^= b[i];
    }
    return xr;
}

static void test_mk2_menu_and_per_memory_save(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t sram_snap;
    uint8_t bank_snap[256];
    uint8_t i;

    /* 1. Double-Tap FUNC Entry & Combo Guard */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.ui_mode = 0x00u;

    /* Single FUNC tap passes to stock (ui_mode 0x00 -> 0x13 -> 0x00) and does not open menu */
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(ctx.ui_mode == 0x13u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);
    assert(ctx.stock_button_count == 2u);

    /* Expired window (> 110 ticks / 440 ms) via main_poll resets arming */
    reworkd_sim_advance_4ms(&ctx, 111u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);

    /* Expired window (> 110 ticks) without main_poll also must not open */
    reworkd_sim_advance_4ms(&ctx, 111u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);

    /* Let tap-1 arming from line above expire before testing FUNC + Pad 11 combo */
    reworkd_sim_advance_4ms(&ctx, 111u);
    reworkd_sim_main_poll();

    /* FUNC + Pad 11 held combo clears arming and blocks double-tap entry */
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_touch_ui(0x0400u) == 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);

    /* Non-play ui_mode != 0x00 blocks double-tap entry */
    ctx.ui_mode = 0x05u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);

    /* Exact 110-tick (440 ms) double-tap in ui_mode == 0x00 opens Mk2 menu and swallows tap #2 */
    ctx.ui_mode = 0x00u;
    ctx.stock_button_count = 0u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.stock_button_count == 2u);
    reworkd_sim_advance_4ms(&ctx, 110u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(ctx.func_led_blink == 1u);
    assert(strcmp(ctx.last_7seg, "Mh2 ") == 0);
    assert(ctx.step_leds_mask == 0u);
    assert(ctx.stock_button_count == 2u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(ctx.stock_button_count == 2u);

    /* 2. Hold-to-Peek (>= 75 ticks / 300 ms) vs Tap-to-Cycle & Multi-Touch & All 16 Pads */
    assert((s->arp_div & REWORKD_ARP_DIV_MASK) == (uint8_t)VB_ARP_DIV_1_16);
    assert(reworkd_sim_touch_ui(0x0008u) == 1u); /* Pad 4 */
    reworkd_sim_advance_4ms(&ctx, 74u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 1u); /* 75 ticks total */
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) != 0u);
    assert(strcmp(ctx.last_7seg, "d 16") == 0);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((s->arp_div & REWORKD_ARP_DIV_MASK) == (uint8_t)VB_ARP_DIV_1_16);
    assert((ctx.step_leds_mask & (1u << 3u)) == 0u);

    /* Short tap Pad 4 (< 75 ticks) -> staged 1/16t ("d16t") in mk2_draft[5], live arp_div untouched */
    mk2_tap_pad(&ctx, 3u, "d16t");
    assert((s->mk2_draft[5] & REWORKD_ARP_DIV_MASK) == (uint8_t)VB_ARP_DIV_1_16T);
    assert((s->arp_div & REWORKD_ARP_DIV_MASK) == (uint8_t)VB_ARP_DIV_1_16);
    assert((ctx.step_leds_mask & (1u << 3u)) != 0u);

    /* Multi-touch protection: hold Pad 1, press+release Pad 2 while holding Pad 1 */
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(reworkd_sim_touch_ui(0x0003u) == 1u);
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(strcmp(ctx.last_7seg, "ArP1") == 0);
    assert(((s->mk2_draft[4] & REWORKD_ARP_CFG_MODE_MASK) >> REWORKD_ARP_CFG_MODE_SHIFT) == 0u);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u);

    /* Exercise all 15 configurable pads + Pad 16 Reserved */
    mk2_tap_pad(&ctx, 0u, "ArPo"); /* Pad 1 back to Off */
    mk2_tap_pad(&ctx, 1u, "dn  "); /* Pad 2 */
    mk2_tap_pad(&ctx, 1u, "Ud  ");
    mk2_tap_pad(&ctx, 1u, "ordr");
    mk2_tap_pad(&ctx, 1u, "rnd ");
    mk2_tap_pad(&ctx, 1u, "UP  ");

    mk2_tap_pad(&ctx, 2u, "oc 2"); /* Pad 3 */
    mk2_tap_pad(&ctx, 2u, "oc 3");
    mk2_tap_pad(&ctx, 2u, "oc 4");
    mk2_tap_pad(&ctx, 2u, "oc 1");

    mk2_tap_pad(&ctx, 3u, "d 32"); /* Pad 4 (from d16t) */
    mk2_tap_pad(&ctx, 3u, "d  4");
    mk2_tap_pad(&ctx, 3u, "d  8");
    mk2_tap_pad(&ctx, 3u, "d 8t");
    mk2_tap_pad(&ctx, 3u, "d 16");

    mk2_tap_pad(&ctx, 4u, "Ltc1"); /* Pad 5 */
    mk2_tap_pad(&ctx, 4u, "Ltc0");

    mk2_tap_pad(&ctx, 5u, "Gt75"); /* Pad 6 */
    mk2_tap_pad(&ctx, 5u, "Gt95");
    mk2_tap_pad(&ctx, 5u, "Gt25");
    mk2_tap_pad(&ctx, 5u, "Gt50");

    mk2_tap_pad(&ctx, 6u, "S 55"); /* Pad 7 */
    mk2_tap_pad(&ctx, 6u, "S 60");
    mk2_tap_pad(&ctx, 6u, "S 66");
    mk2_tap_pad(&ctx, 6u, "S 72");
    mk2_tap_pad(&ctx, 6u, "S 50");

    mk2_tap_pad(&ctx, 7u, "PLy3"); /* Pad 8 */
    mk2_tap_pad(&ctx, 7u, "oct ");
    mk2_tap_pad(&ctx, 7u, "5th ");
    mk2_tap_pad(&ctx, 7u, "Chrd");
    mk2_tap_pad(&ctx, 7u, "CycL");
    mk2_tap_pad(&ctx, 7u, "3Ch ");
    mk2_tap_pad(&ctx, 7u, "UnIS");

    mk2_tap_pad(&ctx, 8u, "MIn "); /* Pad 9 */
    mk2_tap_pad(&ctx, 8u, "SuS2");
    mk2_tap_pad(&ctx, 8u, "SuS4");
    mk2_tap_pad(&ctx, 8u, "MAJ7");
    mk2_tap_pad(&ctx, 8u, "MIn7");
    mk2_tap_pad(&ctx, 8u, "doM7");
    mk2_tap_pad(&ctx, 8u, "dIM ");
    mk2_tap_pad(&ctx, 8u, "MAJ ");

    mk2_tap_pad(&ctx, 9u, "MLtI"); /* Pad 10 */
    mk2_tap_pad(&ctx, 9u, "SngL");

    mk2_tap_pad(&ctx, 10u, "SAdn"); /* Pad 11 */
    mk2_tap_pad(&ctx, 10u, "SAUP");
    mk2_tap_pad(&ctx, 10u, "Sqr ");
    mk2_tap_pad(&ctx, 10u, "S-H ");
    mk2_tap_pad(&ctx, 10u, "trI ");

    mk2_tap_pad(&ctx, 11u, "1- 4"); /* Pad 12 */
    mk2_tap_pad(&ctx, 11u, "1- 8");
    mk2_tap_pad(&ctx, 11u, "1-8t");
    mk2_tap_pad(&ctx, 11u, "1-16");
    mk2_tap_pad(&ctx, 11u, "1-32");
    mk2_tap_pad(&ctx, 11u, "FrEE");

    mk2_tap_pad(&ctx, 12u, "Ld32"); /* Pad 13 */
    mk2_tap_pad(&ctx, 12u, "Ld64");
    mk2_tap_pad(&ctx, 12u, "Ld96");
    mk2_tap_pad(&ctx, 12u, "Ld12");
    mk2_tap_pad(&ctx, 12u, "Ld 0");

    mk2_tap_pad(&ctx, 13u, "dEn1"); /* Pad 14 */
    mk2_tap_pad(&ctx, 13u, "dEn0");

    mk2_tap_pad(&ctx, 14u, "drF1"); /* Pad 15 */
    mk2_tap_pad(&ctx, 14u, "drF2");
    mk2_tap_pad(&ctx, 14u, "drF3");
    mk2_tap_pad(&ctx, 14u, "drF0");

    /* Pad 16 Reserved: hold & tap both show "----", zero SRAM mutation, LED 16 == 0 */
    memcpy(&sram_snap, s, sizeof(reworkd_sram_t));
    assert(reworkd_sim_touch_ui(0x8000u) == 1u);
    reworkd_sim_advance_4ms(&ctx, 75u);
    reworkd_sim_main_poll();
    assert(strcmp(ctx.last_7seg, "----") == 0);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((ctx.step_leds_mask & 0x8000u) == 0u);
    assert(memcmp(&sram_snap.voice_mode, &s->voice_mode, 0x4Cu - 0x02u) == 0);

    mk2_tap_pad(&ctx, 15u, "----");
    assert((ctx.step_leds_mask & 0x8000u) == 0u);
    assert(memcmp(&sram_snap.voice_mode, &s->voice_mode, 0x4Cu - 0x02u) == 0);

    /* 3a. FUNC Clean Release (Literal Undo + Exit) */
    memcpy(bank_snap, ctx.ram_patterns[0], 256u);
    ctx.flash_commit_count = 0u;
    mk2_tap_pad(&ctx, 0u, "ArP1");
    mk2_tap_pad(&ctx, 7u, "PLy3");
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_POLY3);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON); /* Staged only! */
    mk2_tap_pad(&ctx, 14u, "drF1");
    mk2_tap_pad(&ctx, 14u, "drF2");
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_mk2_is_open() == 1u); /* Held until release/combo */
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "Undo") == 0);
    assert(ctx.func_led_blink == 0u);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(reworkd_ext_get_drift(s) == 0u);
    assert(memcmp(bank_snap, ctx.ram_patterns[0], 256u) == 0);
    assert(ctx.flash_commit_count == 0u);

    /* 3b. PLAY (Bar-End Apply when playing + Exit, seq_playing untouched) */
    reworkd_sim_advance_4ms(&ctx, 100u);
    mk2_open_via_double_tap(&ctx, 15u);
    mk2_tap_pad(&ctx, 7u, "PLy3");
    mk2_tap_pad(&ctx, 13u, "dEn1");
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    ctx.seq_playing = 1u;
    ctx.seq_step = 5u;
    assert(reworkd_sim_button(2u, 1u) == 1u);
    assert(reworkd_sim_button(2u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "LIVE") == 0);
    assert(ctx.func_led_blink == 0u);
    assert(ctx.seq_playing == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON); /* Deferred until bar wrap */
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    ctx.seq_step = 0u; /* cur_step < mk2_prev_step -> bar wrap! */
    reworkd_sim_clock_tick();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->lfo_cfg & REWORKD_LFO_DUAL_ENV_BIT) != 0u);
    assert(memcmp(bank_snap, ctx.ram_patterns[0], 256u) == 0);
    assert(ctx.flash_commit_count == 0u);

    /* 3c. MEMORY Clean Release (Reload Draft from Saved Memory + STAY inside menu) */
    reworkd_sim_advance_4ms(&ctx, 100u);
    mk2_open_via_double_tap(&ctx, 15u);
    mk2_tap_pad(&ctx, 0u, "ArP1");
    mk2_tap_pad(&ctx, 7u, "oct ");
    mk2_tap_pad(&ctx, 14u, "drF1");
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "rLd ") == 0);
    /* rLd restores the LIVE state captured at menu open (mk2_undo_snap = Poly3 + dual env from 3b),
     * never ram_bank (slot 0 is plain Unison): draft/live differ from the bank on purpose. */
    assert(ctx.ram_patterns[0][0xE2u] != (uint8_t)VB_VOICE_POLY3);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_draft[4] & REWORKD_ARP_CFG_ENABLE) == 0u);
    assert(s->mk2_draft[11] == 0u);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) == 0);
    assert(ctx.step_leds_mask == reworkd_mk2_led_mask());
    assert((ctx.step_leds_mask & 0x0080u) != 0u); /* Pad 8: Poly3 is non-default */
    assert((ctx.step_leds_mask & 0x0001u) == 0u); /* Pad 1: arp restored to off */

    /* 3d. REC (Bar-End Apply + Save to Active Memory + Exit + Deferred Flash Guard) */
    for (i = 0u; i < 12u; ++i) {
        ctx.active_pattern[0xF0u + i] = (uint8_t)(0xA0u + i);
        ctx.ram_patterns[0][0xF0u + i] = (uint8_t)(0xC0u + i);
    }
    ctx.active_mem_slot = 0u;
    ctx.seq_playing = 1u;
    ctx.seq_step = 5u;
    ctx.flash_commit_count = 0u;
    mk2_tap_pad(&ctx, 0u, "ArP1");
    mk2_tap_pad(&ctx, 7u, "oct "); /* draft restored by rLd to live Poly3 -> next is Octave */
    mk2_tap_pad(&ctx, 8u, "MIn ");
    mk2_tap_pad(&ctx, 8u, "SuS2");
    mk2_tap_pad(&ctx, 8u, "SuS4");
    mk2_tap_pad(&ctx, 8u, "MAJ7");
    mk2_tap_pad(&ctx, 14u, "drF1");

    assert(reworkd_sim_button(3u, 1u) == 1u);
    assert(reworkd_sim_button(3u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "S M1") == 0);
    assert(ctx.func_led_blink == 0u);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) ==
           (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE));
    assert(ctx.active_pattern[0xE0u] != 0x4Du); /* Not written before bar wrap */
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);

    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_SAVE) != 0u);
    assert(ctx.active_pattern[0xE0u] != 0x4Du);

    ctx.seq_step = 0u; /* Bar wrap applies & writes 0xE0..0xEF */
    reworkd_sim_clock_tick();
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
    assert(ctx.active_pattern[0xE0u] == 0x4Du && ctx.active_pattern[0xE1u] == 0x32u);
    assert(ctx.active_pattern[0xE2u] == (uint8_t)VB_VOICE_OCTAVE);
    assert(s->voice_mode == (uint8_t)VB_VOICE_OCTAVE);
    assert(mk2_xor15(&ctx.active_pattern[0xE0u]) == ctx.active_pattern[0xEFu]);
    assert(memcmp(&ctx.ram_patterns[0][0xE0u], &ctx.active_pattern[0xE0u], 16u) == 0);
    for (i = 0u; i < 12u; ++i) {
        assert(ctx.active_pattern[0xF0u + i] == (uint8_t)(0xA0u + i));
        assert(ctx.ram_patterns[0][0xF0u + i] == (uint8_t)(0xC0u + i));
    }
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u);
    assert(ctx.flash_commit_count == 0u);

    ctx.seq_playing = 0u;
    reworkd_sim_main_poll();
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);
    assert(ctx.flash_commit_count == 1u);

    /* REC while stopped (seq_playing == 0) commits immediately */
    ctx.active_mem_slot = 2u;
    reworkd_sim_advance_4ms(&ctx, 100u);
    mk2_open_via_double_tap(&ctx, 15u);
    mk2_tap_pad(&ctx, 7u, "5th "); /* live is Octave since 3d -> next is Fifth */
    assert(reworkd_sim_button(3u, 1u) == 1u);
    assert(reworkd_sim_button(3u, 0u) == 0u);
    assert(strcmp(ctx.last_7seg, "S M3") == 0);
    assert(ctx.ram_patterns[2][0xE2u] == (uint8_t)VB_VOICE_FIFTH); /* stopped REC commits instantly */
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);
    reworkd_sim_main_poll();
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);
    assert(ctx.flash_commit_count == 2u);

    /* 4. Per-Memory Hook 0xE0..0xEF, Corrupt XOR Fallback & Program Change 0..15 */
    /* Save M1 (Arp + Poly3 + MAJ7 + drF1) via reworkd_c_mem_save_hook, M2 stays stock empty */
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_VOICE_MODE, 30u); /* Poly3 */
    reworkd_sim_midi_cc(0u, REWORKD_CC_CHORD_TYPE, 0x40u); /* MAJ7 */
    reworkd_c_mem_save_hook(ctx.ram_patterns[0], ctx.active_pattern, REWORKD_PATTERN_SIZE_BYTES);
    assert(ctx.ram_patterns[0][0xE0u] == 0x4Du && ctx.ram_patterns[0][0xE1u] == 0x32u);

    /* Load M2 (empty stock without 'M','2') -> falls back cleanly to Global defaults */
    reworkd_c_mem_load_hook(ctx.active_pattern, ctx.ram_patterns[1], REWORKD_PATTERN_SIZE_BYTES);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u);

    /* Load M1 via hook -> restores Arp + Poly3 + MAJ7 */
    reworkd_c_mem_load_hook(ctx.active_pattern, ctx.ram_patterns[0], REWORKD_PATTERN_SIZE_BYTES);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u);
    assert(((s->voice_cursor & REWORKD_VC_CHORD_MASK) >> REWORKD_VC_CHORD_SHIFT) == 4u);

    /* Corrupt 1 byte in M1[0xE5] -> XOR rejected, falls back to Global defaults */
    memcpy(bank_snap, ctx.ram_patterns[0], 256u);
    bank_snap[0xE5u] ^= 0x01u;
    reworkd_c_mem_load_hook(ctx.active_pattern, bank_snap, REWORKD_PATTERN_SIZE_BYTES);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u);

    /* Program Change 0..15 */
    reworkd_program_change(0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u);
    reworkd_program_change(1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) == 0u);
    reworkd_program_change(8u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    reworkd_program_change(15u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* 5. Exit-While-Holding Touch Lockout (REC / PLAY / FUNC) */
    for (i = 0u; i < 3u; ++i) {
        static const uint32_t exit_btns[3] = { 2u, 3u, 7u };
        reworkd_sim_init(&ctx, 0u);
        s = reworkd_sim_get_sram();
        reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
        ctx.ui_mode = 0x00u;
        mk2_open_via_double_tap(&ctx, 15u);

        assert(reworkd_sim_touch_ui(0x0001u) == 1u); /* hold Pad 1 inside menu */
        assert(reworkd_sim_button(exit_btns[i], 1u) == 1u);
        assert(reworkd_sim_button(exit_btns[i], 0u) == ((exit_btns[i] == 7u) ? 1u : 0u));
        assert(reworkd_mk2_is_open() == 0u);
        assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);

        clear_all_events(&ctx);
        assert(reworkd_sim_touch_ui(0x0000u) == 1u);
        assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);
        assert(s->arp_count == 0u);
        assert(ctx.vco_event_count == 0u);
    }
}

static void mk2_seed_slot_patch(uint8_t slot_buf[256], uint8_t voice_mode, uint8_t chord_type, uint8_t arp_en) {
    uint8_t *e0 = &slot_buf[0xE0u];
    uint8_t i;
    for (i = 0u; i < 16u; ++i) {
        e0[i] = 0u;
    }
    e0[0]  = 0x4Du; /* 'M' */
    e0[1]  = 0x32u; /* '2' */
    e0[2]  = voice_mode;
    e0[3]  = (uint8_t)((chord_type & 0x07u) << REWORKD_VC_CHORD_SHIFT);
    e0[4]  = (arp_en != 0u) ? REWORKD_ARP_CFG_ENABLE : 0u;
    e0[5]  = (uint8_t)VB_ARP_DIV_1_16;
    e0[6]  = 50u;
    e0[12] = 0x5Cu;
    e0[14] = 0x15;
    e0[15] = mk2_xor15(e0);
}

static void test_mk2_menu_pro_live_flows(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t pat_notes_snap[0xE0u];
    uint8_t pat_tail_snap[16];
    uint32_t prev_btn_cnt;
    uint32_t prev_touch_cnt;
    uint32_t prev_mem_loads;
    uint16_t i;

    /* 1. STEP MODE (btn 1) Live Apply + 1.5s Timer (94 x 16ms) + Dual FUNC */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.ui_mode = 0x00u;
    ctx.seq_playing = 1u;
    ctx.seq_step = 5u;

    mk2_open_via_double_tap(&ctx, 15u);
    assert(ctx.func_led_blink == 1u);
    assert(ctx.step_mode_led == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) == 0u);

    /* Toggle STEP MODE ON -> "LIon", LED 0x21 ON, stays open */
    assert(reworkd_sim_button(1u, 1u) == 1u);
    assert(reworkd_sim_button(1u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u);
    assert(ctx.step_mode_led == 1u);
    assert(strcmp(ctx.last_7seg, "LIon") == 0);

    /* Toggle STEP MODE OFF -> "LIoF", LED 0x21 OFF, stays open */
    assert(reworkd_sim_button(1u, 1u) == 1u);
    assert(reworkd_sim_button(1u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) == 0u);
    assert(ctx.step_mode_led == 0u);
    assert(strcmp(ctx.last_7seg, "LIoF") == 0);

    /* Re-enable STEP MODE ON */
    assert(reworkd_sim_button(1u, 1u) == 1u);
    assert(reworkd_sim_button(1u, 0u) == 1u);
    assert(ctx.step_mode_led == 1u);
    assert(strcmp(ctx.last_7seg, "LIon") == 0);

    /* Edit Pad 8 -> marks LIVE_DIRTY, does NOT apply before 94 x 16ms ticks */
    mk2_tap_pad(&ctx, 7u, "PLy3");
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* Advance 93 x 16ms (372 x 4ms = 1488ms < 1504ms): still LIVE_DIRTY */
    reworkd_sim_advance_4ms(&ctx, 200u);
    reworkd_sim_advance_4ms(&ctx, 172u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* Advance +1 x 16ms (4 x 4ms -> 94 x 16ms): schedules PEND_BAR_APPLY */
    reworkd_sim_advance_4ms(&ctx, 4u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* Bar wrap (step 5 -> 15 -> 0) commits live apply while menu stays open */
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(reworkd_mk2_is_open() == 1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);

    /* With seq_playing == 0, Live Apply commits immediately at 94 x 16ms */
    ctx.seq_playing = 0u;
    mk2_tap_pad(&ctx, 7u, "oct ");
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    reworkd_sim_advance_4ms(&ctx, 188u);
    reworkd_sim_advance_4ms(&ctx, 188u);
    reworkd_sim_main_poll();
    assert(s->voice_mode == (uint8_t)VB_VOICE_OCTAVE);
    assert(reworkd_mk2_is_open() == 1u);

    /* 2. Dual FUNC: HOLD FUNC + Pad 11 passthrough stays in menu */
    prev_btn_cnt = ctx.stock_button_count;
    prev_touch_cnt = ctx.stock_touch_count;
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0400u) == 1u); /* Pad 11 */
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(ctx.stock_button_count == prev_btn_cnt + 1u);
    assert(ctx.stock_touch_count == prev_touch_cnt + 2u);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_OCTAVE);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(ctx.stock_button_count == prev_btn_cnt + 2u);
    assert(ctx.func_led_blink == 1u);
    assert(ctx.step_mode_led == 1u);
    assert(ctx.step_leds_mask == reworkd_mk2_led_mask());
    assert(reworkd_mk2_is_open() == 1u);

    /* Clean release of FUNC -> Literal Undo EVEN AFTER Live Apply! */
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "Undo") == 0);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON); /* Reverted to pre-menu snap */
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u);

    /* 3. 3-Way MEMORY (all stay open in menu) */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.ui_mode = 0x00u;
    ctx.active_mem_slot = 0u;
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH; /* live state differs from slot 0 (Unison) */
    mk2_seed_slot_patch(ctx.ram_patterns[0], (uint8_t)VB_VOICE_UNISON, 0u, 0u);
    mk2_seed_slot_patch(ctx.ram_patterns[3], (uint8_t)VB_VOICE_POLY3, 2u, 1u);
    mk2_seed_slot_patch(ctx.ram_patterns[4], (uint8_t)VB_VOICE_CHORD, 4u, 0u);
    for (i = 0u; i < 0xE0u; ++i) {
        ctx.active_pattern[i] = (uint8_t)(0x30u + (i & 0x0Fu));
        ctx.ram_patterns[4][i] = (uint8_t)(0x70u + (i & 0x0Fu));
    }
    for (i = 0u; i < 16u; ++i) {
        ctx.active_pattern[0xF0u + i] = (uint8_t)(0xB0u + i);
    }
    memcpy(pat_notes_snap, ctx.active_pattern, 0xE0u);
    memcpy(pat_tail_snap, &ctx.active_pattern[0xF0u], 16u);

    mk2_open_via_double_tap(&ctx, 15u);

    /* Way 1: Clean release of MEMORY -> reload draft from the LIVE state at menu open ("rLd "), stays open */
    mk2_tap_pad(&ctx, 7u, "Chrd"); /* Fifth -> Chord */
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_CHORD);
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "rLd ") == 0);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_FIFTH);  /* live snapshot, NOT slot 0 (Unison) */
    assert(ctx.ram_patterns[0][0xE2u] == (uint8_t)VB_VOICE_UNISON);

    /* Way 2: HOLD MEMORY + Pad 4 is DISABLED: "----", MEM_COMBO, no stock load, nothing mutates */
    prev_mem_loads = ctx.mem_load_count;
    prev_btn_cnt = ctx.stock_button_count;
    prev_touch_cnt = ctx.stock_touch_count;
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0008u) == 1u); /* Pad 4 */
    assert(strcmp(ctx.last_7seg, "----") == 0);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_MEM_COMBO) != 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(strcmp(ctx.last_7seg, "----") == 0); /* release must NOT fire rLd */
    assert(ctx.mem_load_count == prev_mem_loads);
    assert(ctx.stock_button_count == prev_btn_cnt);
    assert(ctx.stock_touch_count == prev_touch_cnt);
    assert(ctx.active_mem_slot == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_FIFTH);
    assert(reworkd_mk2_is_open() == 1u);

    /* Restore distinct active_pattern notes before testing settings-only import */
    memcpy(ctx.active_pattern, pat_notes_snap, 0xE0u);
    memcpy(&ctx.active_pattern[0xF0u], pat_tail_snap, 16u);

    /* Way 3: HOLD MEMORY + Pad 13 (k=12 -> imp_slot=4) -> import ONLY 0xE0..0xEF ("I M5"), notes intact, stays open */
    prev_mem_loads = ctx.mem_load_count;
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x1000u) == 1u); /* Pad 13 -> imp_slot 4 */
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(ctx.mem_load_count == prev_mem_loads);
    assert(ctx.active_mem_slot == 0u);
    assert(strcmp(ctx.last_7seg, "I M5") == 0);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_CHORD);
    assert(((s->mk2_draft[3] & REWORKD_VC_CHORD_MASK) >> REWORKD_VC_CHORD_SHIFT) == 4u);
    assert(memcmp(ctx.active_pattern, pat_notes_snap, 0xE0u) == 0);
    assert(memcmp(&ctx.active_pattern[0xF0u], pat_tail_snap, 16u) == 0);
    assert(reworkd_mk2_is_open() == 1u);
}

/* ========================================================================= */
/* Ola 2B - L2 integration pyramid for Mk2 Menu Pro (happy + bad paths)      */
/* Every case below drives the REAL host-sim firmware (libreworkd_host.a).   */
/* ========================================================================= */

static reworkd_sram_t *mk2_boot(reworkd_sim_ctx_t *ctx, uint8_t playing) {
    reworkd_sim_init(ctx, 0u);
    ctx->ui_mode = 0x00u;
    ctx->seq_playing = playing;
    return reworkd_sim_get_sram();
}

static void mk2_open_menu(reworkd_sim_ctx_t *ctx) {
    reworkd_sim_advance_4ms(ctx, 100u);
    mk2_open_via_double_tap(ctx, 15u);
}

static void mk2_adv4(reworkd_sim_ctx_t *ctx, uint32_t ticks_4ms) {
    while (ticks_4ms != 0u) {
        uint8_t d = (ticks_4ms > 200u) ? 200u : (uint8_t)ticks_4ms;
        reworkd_sim_advance_4ms(ctx, d);
        ticks_4ms -= d;
    }
}

static void mk2_adv16(reworkd_sim_ctx_t *ctx, uint32_t ticks_16ms) {
    mk2_adv4(ctx, ticks_16ms * 4u);
}

/* Tap (press + release) a pad with no time advance and no main poll. */
static void mk2_edit(uint8_t pad_0_15) {
    assert(reworkd_sim_touch_ui((uint16_t)(1u << pad_0_15)) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
}

static void mk2_mem_hold_pad(uint8_t pad_0_15) {
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_touch_ui((uint16_t)(1u << pad_0_15)) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
}

static void mk2_press_release(uint32_t btn, uint32_t expect_press, uint32_t expect_rel) {
    assert(reworkd_sim_button(btn, 1u) == expect_press);
    assert(reworkd_sim_button(btn, 0u) == expect_rel);
}

static void mk2_seed_defaults_literal(uint8_t out[16]) {
    /* Glob flags 0x0061 => reworkd bits 8..15 == 0 => documented Mk2 defaults. */
    static const uint8_t lit[16] = {
        0x4Du, 0x32u, 0x00u, 0x00u, 0x00u, 0x03u, 0x32u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x5Cu, 0x00u, 0x15u, 0x07u
    };
    memcpy(out, lit, 16u);
}

static void mk2_reopen_case(uint8_t is_rec, uint8_t stopped_at_reopen) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t notes_snap[0xE0u];
    uint8_t other_slot[256];
    uint8_t slot_before[16];
    uint16_t i;

    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    ctx.active_mem_slot = 2u;
    for (i = 0u; i < 0xE0u; ++i) {
        ctx.active_pattern[i] = (uint8_t)(0x40u + (i & 0x3Fu));
    }
    memcpy(notes_snap, ctx.active_pattern, 0xE0u);
    memcpy(other_slot, ctx.ram_patterns[1], 256u);
    memcpy(slot_before, &ctx.ram_patterns[2][0xE0u], 16u);

    mk2_open_menu(&ctx);
    mk2_tap_pad(&ctx, 7u, "PLy3");
    mk2_tap_pad(&ctx, 13u, "dEn1");
    mk2_press_release(is_rec != 0u ? 3u : 2u, 1u, 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_SAVE) != 0u) == (is_rec != 0u));
    assert(s->mk2_pending_slot == ((is_rec != 0u) ? 2u : 0xFFu));

    if (stopped_at_reopen != 0u) {
        ctx.seq_playing = 0u; /* transport stopped, but no clock tick / main poll served yet */
    }
    ctx.flash_commit_count = 0u;

    /* Re-open BEFORE the bar end: the pending draft must commit first, then undo_snap is taken. */
    reworkd_sim_advance_4ms(&ctx, 100u);
    mk2_open_via_double_tap(&ctx, 15u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->lfo_cfg & REWORKD_LFO_DUAL_ENV_BIT) != 0u);
    assert(s->mk2_undo_snap[2] == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_undo_snap[8] & REWORKD_LFO_DUAL_ENV_BIT) != 0u);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) == 0);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
    assert(s->mk2_pending_slot == 0xFFu);
    assert(memcmp(ctx.active_pattern, notes_snap, 0xE0u) == 0);
    assert(memcmp(ctx.ram_patterns[1], other_slot, 256u) == 0);
    assert(ctx.flash_commit_count == 0u);

    if (is_rec != 0u) {
        assert(ctx.active_pattern[0xE0u] == 0x4Du && ctx.active_pattern[0xE1u] == 0x32u);
        assert(ctx.active_pattern[0xE2u] == (uint8_t)VB_VOICE_POLY3);
        assert(mk2_xor15(&ctx.active_pattern[0xE0u]) == ctx.active_pattern[0xEFu]);
        assert(memcmp(&ctx.ram_patterns[2][0xE0u], &ctx.active_pattern[0xE0u], 16u) == 0);
        assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u);
        /* Deferred flash: only after transport stops and the main loop services it. */
        ctx.seq_playing = 0u;
        reworkd_sim_main_poll();
        assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);
        assert(ctx.flash_commit_count == 1u);
    } else {
        assert(ctx.active_pattern[0xE0u] != 0x4Du);
        assert(memcmp(&ctx.ram_patterns[2][0xE0u], slot_before, 16u) == 0);
        assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);
        reworkd_sim_main_poll();
        assert(ctx.flash_commit_count == 0u);
    }
}

static void test_mk2_reopen_commits_pending_play_and_rec(void) {
    uint8_t is_rec;
    uint8_t stopped;
    for (is_rec = 0u; is_rec < 2u; ++is_rec) {
        for (stopped = 0u; stopped < 2u; ++stopped) {
            mk2_reopen_case(is_rec, stopped);
        }
    }
}

static void test_mk2_reopen_without_pending_and_with_active_touch(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint32_t btn_before;

    /* Bad path: reopening with NOTHING pending must not commit, save or flash. */
    s = mk2_boot(&ctx, 1u);
    mk2_open_menu(&ctx);
    mk2_tap_pad(&ctx, 7u, "PLy3");
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u); /* clean FUNC -> Undo + exit */
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    mk2_open_menu(&ctx);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(s->mk2_undo_snap[2] == (uint8_t)VB_VOICE_UNISON);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_UNISON);
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);

    /* GAP-07: FUNC double-tap while holding a key (Arp ON) releases notes and locks out. */
    s = mk2_boot(&ctx, 1u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(s->arp_count == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u);
    assert(reworkd_sim_button(7u, 1u) == 0u); /* FUNC #1 press passes to stock but releases the key */
    assert(s->arp_count == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 15u);
    /* Force the ACTIVE flag again so the open path's own release branch executes too. */
    s->glob_pending |= REWORKD_PEND_TOUCH_ACTIVE;
    btn_before = ctx.stock_button_count;
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(ctx.stock_button_count == btn_before);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(s->arp_count == 0u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    /* Release the finger inside the menu and leave with PLAY; lockout survives until all-clear. */
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    mk2_press_release(2u, 1u, 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(reworkd_sim_touch_ui(0x0004u) == 1u); /* swallowed by lockout */
    assert(s->arp_count == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);
    assert(reworkd_sim_touch_ui(0x0001u) == 1u); /* keyboard live again */
    assert(s->arp_count == 1u);
}

static void test_mk2_memory_pad1_8_disabled_and_rld_from_live(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t sram_snap;
    uint8_t pat_snap[256];
    uint8_t bank_snap[8][256];
    uint8_t draft_snap[16];
    uint16_t leds_snap;
    uint32_t btn_snap;
    uint32_t touch_snap;
    uint8_t k;

    s = mk2_boot(&ctx, 0u);
    for (k = 0u; k < 8u; ++k) {
        mk2_seed_slot_patch(ctx.ram_patterns[k], (uint8_t)(k % 7u), (uint8_t)(k % 5u), (uint8_t)(k & 1u));
    }
    ctx.active_mem_slot = 0u;
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH; /* live state differs from every bank slot used below */
    mk2_open_menu(&ctx);
    mk2_tap_pad(&ctx, 0u, "ArP1"); /* draft now differs from live */
    memcpy(draft_snap, s->mk2_draft, 16u);
    memcpy(&sram_snap, s, sizeof(reworkd_sram_t));
    memcpy(pat_snap, ctx.active_pattern, 256u);
    memcpy(bank_snap, ctx.ram_patterns, sizeof(bank_snap));
    leds_snap = ctx.step_leds_mask;
    btn_snap = ctx.stock_button_count;
    touch_snap = ctx.stock_touch_count;

    for (k = 0u; k < 8u; ++k) {
        assert(reworkd_sim_button(0u, 1u) == 1u);
        assert(reworkd_sim_touch_ui((uint16_t)(1u << k)) == 1u);
        assert(strcmp(ctx.last_7seg, "----") == 0);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_MEM_COMBO) != 0u);
        assert(reworkd_sim_touch_ui(0x0000u) == 1u);
        memcpy(ctx.last_7seg, "zzzz", 5u); /* sentinel: MEMORY release after a combo must not draw rLd */
        assert(reworkd_sim_button(0u, 0u) == 1u);
        assert(strcmp(ctx.last_7seg, "zzzz") == 0);
        assert((s->mk2_flags2 & (REWORKD_MK2_F2_MEM_HELD | REWORKD_MK2_F2_MEM_COMBO)) == 0u);
        assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
        assert(memcmp(&sram_snap, s, sizeof(reworkd_sram_t)) == 0);
        assert(memcmp(pat_snap, ctx.active_pattern, 256u) == 0);
        assert(memcmp(bank_snap, ctx.ram_patterns, sizeof(bank_snap)) == 0);
        assert(ctx.step_leds_mask == leds_snap);
        assert(ctx.active_mem_slot == 0u);
        assert(ctx.mem_load_count == 0u);
        assert(ctx.stock_button_count == btn_snap);
        assert(ctx.stock_touch_count == touch_snap);
        assert(reworkd_mk2_is_open() == 1u);
    }

    /* Multitouch under MEMORY is not a single-pad combo: ignored, so MEMORY release still reloads. */
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0003u) == 1u);
    assert(reworkd_sim_touch_ui(0xFFFFu) == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_MEM_COMBO) == 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);

    /* rLd restores the LIVE snapshot taken at menu open (Fifth), never the bank slot (Unison). */
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(strcmp(ctx.last_7seg, "rLd ") == 0);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) == 0);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_FIFTH);
    assert(ctx.ram_patterns[0][0xE2u] == (uint8_t)VB_VOICE_UNISON);
    assert((s->mk2_draft[4] & REWORKD_ARP_CFG_ENABLE) == 0u);
    assert(ctx.step_leds_mask == reworkd_mk2_led_mask());
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);
    assert(ctx.mem_load_count == 0u);
    assert(memcmp(bank_snap, ctx.ram_patterns, sizeof(bank_snap)) == 0);
    assert(reworkd_mk2_is_open() == 1u);

    /* rLd after an import (9..16) throws the import away; rLd is idempotent. */
    mk2_mem_hold_pad(12u);
    assert(strcmp(ctx.last_7seg, "I M5") == 0);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) != 0);
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) == 0);
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(memcmp(s->mk2_draft, s->mk2_undo_snap, 16u) == 0);

    /* Bad path: MEMORY release without a prior press inside the menu is a harmless no-op. */
    memcpy(&sram_snap, s, sizeof(reworkd_sram_t));
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(memcmp(&sram_snap, s, sizeof(reworkd_sram_t)) == 0);
    /* ... and so is a FUNC release without a press (FUNC_MENU_HELD clear): swallowed, menu stays open. */
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(memcmp(&sram_snap, s, sizeof(reworkd_sram_t)) == 0);
    assert(reworkd_mk2_is_open() == 1u);
}

static void test_mk2_import_pads_9_16_valid_invalid_and_corrupt(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t live_snap;
    uint8_t notes_snap[256];
    uint8_t defaults[16];
    uint8_t k;
    char want[5];

    s = mk2_boot(&ctx, 0u);
    for (k = 0u; k < 8u; ++k) {
        mk2_seed_slot_patch(ctx.ram_patterns[k], (uint8_t)(k % 7u), (uint8_t)(k % 5u), (uint8_t)(k & 1u));
    }
    /* Slot 2: valid XOR but out-of-range raw bytes (voice 9, gate 0, swing 200, cutoff 255, lfo wave 7). */
    ctx.ram_patterns[2][0xE2u] = 9u;
    ctx.ram_patterns[2][0xE6u] = 0u;
    ctx.ram_patterns[2][0xE7u] = 200u;
    ctx.ram_patterns[2][0xE9u] = 255u;
    ctx.ram_patterns[2][0xE8u] = 0x07u;
    ctx.ram_patterns[2][0xEFu] = mk2_xor15(&ctx.ram_patterns[2][0xE0u]);
    /* Slot 5: no 'M','2' header. Slot 6: valid header, corrupt XOR. Slot 7: 'M','X'. */
    ctx.ram_patterns[5][0xE0u] = 'S';
    ctx.ram_patterns[5][0xE1u] = 'E';
    ctx.ram_patterns[6][0xE5u] ^= 0x01u;
    ctx.ram_patterns[7][0xE1u] = 'X';
    ctx.ram_patterns[7][0xEFu] = mk2_xor15(&ctx.ram_patterns[7][0xE0u]);
    for (k = 0u; k < 0xE0u; ++k) {
        ctx.active_pattern[k] = (uint8_t)(0x90u + (k & 0x1Fu));
    }
    memcpy(notes_snap, ctx.active_pattern, 256u);
    mk2_seed_defaults_literal(defaults);

    s->voice_mode = (uint8_t)VB_VOICE_FIFTH;
    mk2_open_menu(&ctx);
    memcpy(&live_snap, s, sizeof(reworkd_sram_t));

    for (k = 8u; k < 16u; ++k) {
        uint8_t slot = (uint8_t)(k - 8u);
        snprintf(want, sizeof(want), "I M%u", (unsigned)(slot + 1u));
        mk2_mem_hold_pad(k);
        assert(strcmp(ctx.last_7seg, want) == 0);
        assert(s->mk2_draft[0] == 0x4Du && s->mk2_draft[1] == 0x32u);
        assert(mk2_xor15(s->mk2_draft) == s->mk2_draft[15]);
        if (slot <= 4u) {
            assert(memcmp(s->mk2_draft, &ctx.ram_patterns[slot][0xE0u], 16u) == 0);
        } else {
            assert(memcmp(s->mk2_draft, defaults, 16u) == 0);
        }
        /* Live engine, pattern notes, and bank are untouched by an import. */
        assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);
        assert(memcmp(&live_snap.voice_mode, &s->voice_mode, 0x4Cu - 0x02u) == 0);
        assert(memcmp(ctx.active_pattern, notes_snap, 256u) == 0);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u); /* Live Apply is off */
        assert(reworkd_mk2_is_open() == 1u);
    }

    /* Commit the out-of-range slot-2 import: engine sanitizes to legal values. */
    mk2_mem_hold_pad(10u);
    assert(s->mk2_draft[2] == 9u); /* raw draft keeps what the slot says ... */
    mk2_press_release(2u, 1u, 0u);   /* PLAY while stopped commits immediately */
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);        /* ... but live is clamped */
    assert(s->arp_gate == 5u);
    assert(s->seq_swing == 127u);
    assert(s->lfo_cutoff_depth == 127u);
    assert((s->lfo_cfg & REWORKD_LFO_WAVE_MASK) == 0u);
    assert(memcmp(ctx.active_pattern, notes_snap, 256u) == 0);

    /* Live Apply ON: import marks LIVE_DIRTY. */
    s = mk2_boot(&ctx, 1u);
    mk2_seed_slot_patch(ctx.ram_patterns[4], (uint8_t)VB_VOICE_CHORD, 4u, 0u);
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u); /* STEP MODE ON */
    mk2_mem_hold_pad(12u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_CHORD);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
}

static void test_mk2_undo_literal_after_live_apply_import_and_step_mode_off(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t pack_now[16];

    /* Undo after Live Apply + import: live returns to the pre-menu snapshot. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH;
    mk2_seed_slot_patch(ctx.ram_patterns[4], (uint8_t)VB_VOICE_CHORD, 4u, 0u);
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_mem_hold_pad(12u); /* I M5 */
    mk2_adv16(&ctx, 94u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_CHORD);
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "Undo") == 0);
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);
    assert(s->mk2_flags2 == REWORKD_MK2_F2_LIVE_APPLY);
    assert(s->mk2_pending_slot == 0xFFu);
    reworkd_mem_pack_bytes(pack_now);
    assert(memcmp(pack_now, s->mk2_undo_snap, 16u) == 0);

    /* Undo with an edit still debouncing (LIVE_DIRTY): nothing is ever applied afterwards. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_LIVE_DIRTY | REWORKD_MK2_F2_PEND_BAR_APPLY)) == 0u);
    mk2_adv16(&ctx, 200u);
    reworkd_sim_main_poll();
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* STEP MODE off while LIVE_DIRTY cancels the pending debounce. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    mk2_press_release(1u, 1u, 1u); /* OFF */
    assert(strcmp(ctx.last_7seg, "LIoF") == 0);
    assert(ctx.step_mode_led == 0u);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_LIVE_APPLY | REWORKD_MK2_F2_LIVE_DIRTY)) == 0u);
    mk2_adv16(&ctx, 200u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* STEP MODE off AFTER the apply was queued does NOT cancel it (user decision). */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    mk2_adv16(&ctx, 94u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    mk2_press_release(1u, 1u, 1u); /* OFF */
    assert(strcmp(ctx.last_7seg, "LIoF") == 0);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert(reworkd_mk2_is_open() == 1u);
}

static void test_mk2_live_debounce_restart_and_8bit_wrap(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;

    /* Edit 1 at t=0, Edit 2 at t=80: the window restarts from the SECOND edit. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u); /* Poly3 */
    mk2_adv16(&ctx, 80u);
    reworkd_sim_main_poll();
    mk2_edit(7u); /* Octave, restarts the window */
    mk2_adv16(&ctx, 20u);
    reworkd_sim_main_poll();
    mk2_adv16(&ctx, 73u); /* 93 ticks since edit 2 (173 since edit 1) */
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    mk2_adv16(&ctx, 1u); /* exactly 94 */
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_OCTAVE);

    /* A new edit while PEND_BAR_APPLY is queued withdraws the queued apply and re-debounces. */
    mk2_edit(7u); /* Fifth */
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    ctx.seq_step = 15u;
    reworkd_sim_clock_tick();
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON); /* nothing queued => nothing applied */

    /* mk2_live_t16ms 8-bit wrap: edit at 16 ms tick 250, fires after 94 ticks (344 mod 256 = 88). */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_adv16(&ctx, 222u); /* + 115 ticks of menu opening => edit lands on 16 ms tick 250 */
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    assert(s->mk2_live_t16ms == (uint8_t)(ctx.sim_ticks_4ms >> 2u));
    mk2_adv16(&ctx, 93u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    mk2_adv16(&ctx, 1u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);

    /* Stopped transport: the same expiry commits immediately inside the same menu_tick. */
    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    mk2_adv16(&ctx, 93u);
    reworkd_sim_main_poll();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    mk2_adv16(&ctx, 1u);
    reworkd_sim_main_poll();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_LIVE_DIRTY)) == 0u);
    assert(reworkd_mk2_is_open() == 1u);
}

static void test_mk2_func_window_and_pad_hold_8bit_timers(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint16_t guard;

    /* mk2_func_t4ms 8-bit wrap: tap #1 at tick 240, tap #2 exactly 110 ticks later (wraps to 94). */
    s = mk2_boot(&ctx, 1u);
    ctx.sim_time_4ms = 240u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(ctx.ui_mode == 0x13u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    reworkd_sim_advance_4ms(&ctx, 110u);
    reworkd_sim_main_poll(); /* 110 is still inside the 440 ms window: menu_tick must NOT expire ARMED */
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);

    /* ... and 111 ticks across the wrap does NOT open (and menu_tick expires the arming). */
    s = mk2_boot(&ctx, 1u);
    ctx.sim_time_4ms = 240u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 111u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);

    /* Same boundary without main_poll: press path computes in_win itself (110 opens, 111 doesn't). */
    s = mk2_boot(&ctx, 1u);
    ctx.sim_time_4ms = 200u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 110u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);

    s = mk2_boot(&ctx, 1u);
    ctx.sim_time_4ms = 200u;
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 111u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);

    /* Long FUNC hold (> 110 ticks) never arms the double tap. */
    s = mk2_boot(&ctx, 1u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 111u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 5u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);

    /* mk2_hold_t4ms: peek at exactly 75 ticks, polled every tick, only once. */
    s = mk2_boot(&ctx, 1u);
    mk2_open_menu(&ctx);
    assert(reworkd_sim_touch_ui(0x0008u) == 1u);
    for (guard = 1u; guard <= 74u; ++guard) {
        reworkd_sim_advance_4ms(&ctx, 1u);
        reworkd_sim_main_poll();
        assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u);
    }
    reworkd_sim_advance_4ms(&ctx, 1u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) != 0u);
    assert(strcmp(ctx.last_7seg, "d 16") == 0);
    memcpy(ctx.last_7seg, "zzzz", 5u);
    for (guard = 0u; guard < 300u; ++guard) { /* > 256 ticks in total: no re-peek, no wrap artefact */
        reworkd_sim_advance_4ms(&ctx, 1u);
        reworkd_sim_main_poll();
    }
    assert(strcmp(ctx.last_7seg, "zzzz") == 0);
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) != 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((s->mk2_draft[5] & REWORKD_ARP_DIV_MASK) == (uint8_t)VB_ARP_DIV_1_16);
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u);

    /* Hold-peek where the 8-bit counter wraps mid-hold: pad pressed at tick 200. */
    s = mk2_boot(&ctx, 1u);
    mk2_open_menu(&ctx);
    ctx.sim_time_4ms = 200u;
    assert(reworkd_sim_touch_ui(0x0008u) == 1u);
    reworkd_sim_advance_4ms(&ctx, 74u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 1u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) != 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
}

static void test_mk2_bar_end_short_pattern_wrap_stop_fallback_and_prev_step_ff(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;

    /* Short pattern: seq_step 2 -> 3 -> 0. Applies ONLY at the 3 -> 0 wrap. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 2u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    mk2_press_release(2u, 1u, 0u);
    assert(s->mk2_prev_step == 2u);
    ctx.seq_step = 3u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->mk2_prev_step == 3u);
    reworkd_sim_clock_tick(); /* same step again: still no wrap */
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(s->mk2_prev_step == 0u);

    /* seq_step is masked to 4 bits: 0x13 is step 3 (no spurious wrap from 0x10 | n). */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    mk2_press_release(2u, 1u, 0u);
    ctx.seq_step = 0x1Fu;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(s->mk2_prev_step == 0x0Fu);
    ctx.seq_step = 0x10u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);

    /* prev_step == 0xFF (uninitialised) never commits on the first clock tick, then arms. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 0u;
    s->mk2_flags2 = REWORKD_MK2_F2_PEND_BAR_APPLY;
    s->mk2_prev_step = 0xFFu;
    memcpy(s->mk2_draft, s->mk2_undo_snap, 16u);
    s->mk2_draft[2] = (uint8_t)VB_VOICE_OCTAVE;
    s->mk2_draft[0] = 0x4Du;
    s->mk2_draft[1] = 0x32u;
    s->mk2_draft[5] = (uint8_t)VB_ARP_DIV_1_16;
    s->mk2_draft[6] = 50u;
    s->mk2_draft[12] = 0x5Cu;
    s->mk2_draft[14] = 0x15u;
    s->mk2_draft[15] = mk2_xor15(s->mk2_draft);
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(s->mk2_prev_step == 0u);
    ctx.seq_step = 7u;
    reworkd_sim_clock_tick();
    ctx.seq_step = 1u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_OCTAVE);

    /* Stop fallback: transport stops with ZERO clock ticks; main_poll alone commits. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    mk2_press_release(2u, 1u, 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    reworkd_sim_main_poll();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON); /* still playing */
    ctx.seq_playing = 0u;
    reworkd_sim_main_poll();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);

    /* ... and a clock tick with the transport stopped commits as well (clock path). */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    mk2_press_release(2u, 1u, 0u);
    ctx.seq_playing = 0u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);

    /* REC with save + fallback slot: pending_slot invalid (0xFF) falls back to the active slot. */
    s = mk2_boot(&ctx, 0u);
    ctx.active_mem_slot = 4u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    s->mk2_flags2 = (uint8_t)(REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE);
    s->mk2_pending_slot = 0xFFu;
    reworkd_sim_clock_tick();
    assert(ctx.ram_patterns[4][0xE0u] == 0x4Du && ctx.ram_patterns[4][0xE2u] == (uint8_t)VB_VOICE_POLY3);
    assert(memcmp(&ctx.ram_patterns[4][0xE0u], &ctx.active_pattern[0xE0u], 16u) == 0);
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u);
    assert(s->mk2_pending_slot == 0xFFu);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
}

static void test_mk2_play_rec_stopped_vs_running_and_func_held_balance(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint32_t btn_before;
    uint32_t touch_before;

    /* PLAY while stopped: immediate commit, no flash, menu closed, stock never sees the button. */
    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    btn_before = ctx.stock_button_count;
    ctx.flash_commit_count = 0u;
    assert(reworkd_sim_button(2u, 1u) == 1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert(strcmp(ctx.last_7seg, "LIVE") == 0);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);
    reworkd_sim_main_poll();
    assert(ctx.flash_commit_count == 0u);
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) == 0u);
    assert(ctx.stock_button_count == btn_before);

    /* REC while running: nothing written before the bar wrap, flash deferred until stop. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    ctx.active_mem_slot = 6u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    assert(reworkd_sim_button(3u, 1u) == 1u);
    assert(strcmp(ctx.last_7seg, "S M7") == 0);
    assert(ctx.active_pattern[0xE0u] != 0x4Du);
    reworkd_sim_main_poll();
    assert(ctx.flash_commit_count == 0u);

    /* GAP-03 (b): FUNC + pad (FUNC_PASS sends stock press 7,1) then REC then FUNC up: exactly one
     * press and one release reach the stock => count is balanced (+2). */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    btn_before = ctx.stock_button_count;
    touch_before = ctx.stock_touch_count;
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0400u) == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) != 0u);
    assert(ctx.stock_button_count == btn_before + 1u);
    assert(reworkd_sim_touch_ui(0x0400u) == 1u); /* TCH-02: 2nd event with PASS already active */
    assert(ctx.stock_button_count == btn_before + 1u);
    assert(ctx.stock_touch_count == touch_before + 2u);
    assert(reworkd_sim_button(3u, 1u) == 1u);    /* REC down exits */
    assert(reworkd_mk2_is_open() == 0u);
    assert(strcmp(ctx.last_7seg, "S M1") == 0);
    (void)reworkd_sim_button(7u, 0u);
    assert(ctx.stock_button_count == btn_before + 2u);
    assert((ctx.stock_button_count - btn_before) % 2u == 0u);
}

static void test_mk2_hold_func_pad_passthrough_and_inverted_combo_order(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t draft_snap[16];
    uint32_t btn_before;
    uint32_t touch_before;

    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    memcpy(draft_snap, s->mk2_draft, 16u);

    /* touch==0 with FUNC held and no PASS yet: swallowed, no stock traffic, no cycle. */
    btn_before = ctx.stock_button_count;
    touch_before = ctx.stock_touch_count;
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) == 0u);
    assert(ctx.stock_button_count == btn_before);
    assert(ctx.stock_touch_count == touch_before);
    /* First touch arms PASS (press once) and forwards; following events keep forwarding. */
    assert(reworkd_sim_touch_ui(0x0400u) == 1u);
    assert(reworkd_sim_touch_ui(0x0C00u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(ctx.stock_button_count == btn_before + 1u);
    assert(ctx.stock_touch_count == touch_before + 3u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
    assert(reworkd_sim_button(7u, 0u) == 1u);       /* releases stock FUNC, stays open */
    assert(ctx.stock_button_count == btn_before + 2u);
    assert(reworkd_mk2_is_open() == 1u);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_FUNC_PASS | REWORKD_MK2_F2_FUNC_MENU_HELD)) == 0u);
    assert(ctx.func_led_blink == 1u);

    /* Inverted order (pad down BEFORE FUNC): FUNC press resets the held pad => no cycle on release. */
    assert(reworkd_sim_touch_ui(0x0008u) == 1u);
    assert(s->mk2_held_pad == 3u);
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
    assert(reworkd_sim_button(7u, 0u) == 1u); /* clean FUNC release => Undo + exit */
    assert(strcmp(ctx.last_7seg, "Undo") == 0);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u); /* all-clear: refresh the touch shadow + lockout */

    /* Same inversion with MEMORY: pad down first, MEMORY next, pad up: no cycle, MEMORY up => rLd. */
    mk2_open_menu(&ctx);
    memcpy(draft_snap, s->mk2_draft, 16u);
    assert(reworkd_sim_touch_ui(0x0008u) == 1u);
    assert(s->mk2_held_pad == 3u);
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_MEM_COMBO) == 0u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(strcmp(ctx.last_7seg, "rLd ") == 0);
}

static void test_mk2_touch_masks_and_button_range(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t snap;
    uint8_t draft_snap[16];
    uint32_t btn;
    uint32_t pressed;
    uint32_t before;
    static const uint32_t extra_btns[3] = { 0x100u, 0x107u, 0xFFFFFFFFu };

    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    memcpy(draft_snap, s->mk2_draft, 16u);

    /* touch_mask 0xFFFF / multi-bit from idle: not a single new pad => nothing happens. */
    memcpy(&snap, s, sizeof(snap));
    assert(reworkd_sim_touch_ui(0xFFFFu) == 1u);
    assert(s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_touch_ui(0x0003u) == 1u);
    assert(reworkd_sim_touch_ui(0x8001u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(memcmp(&snap, s, sizeof(snap)) == 0);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);

    /* Pad 16 alone (0x8000) is a legal single pad but inert: draft untouched, "----". */
    assert(reworkd_sim_touch_ui(0x8000u) == 1u);
    assert(s->mk2_held_pad == 15u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(strcmp(ctx.last_7seg, "----") == 0);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);

    /* Out-of-range buttons inside the menu are swallowed with zero effect. */
    memcpy(&snap, s, sizeof(snap));
    before = ctx.stock_button_count;
    for (btn = 4u; btn < 256u; ++btn) {
        if (btn == 7u) {
            continue;
        }
        for (pressed = 0u; pressed < 3u; ++pressed) {
            assert(reworkd_sim_button(btn, pressed) == 1u);
        }
    }
    for (btn = 0u; btn < 3u; ++btn) {
        for (pressed = 0u; pressed < 3u; ++pressed) {
            assert(reworkd_sim_button(extra_btns[btn], pressed) == 1u);
        }
    }
    assert(ctx.stock_button_count == before);
    assert(memcmp(&snap, s, sizeof(snap)) == 0);
    assert(reworkd_mk2_is_open() == 1u);

    /* Same buttons with the menu CLOSED pass straight to the stock (returns 0, +1 each). */
    mk2_press_release(7u, 1u, 1u);                       /* Undo + exit */
    assert(reworkd_mk2_is_open() == 0u);
    ctx.flash_commit_count = 0u;
    before = ctx.stock_button_count;
    for (btn = 4u; btn < 256u; ++btn) {
        if (btn == 7u) {
            continue;
        }
        assert(reworkd_sim_button(btn, 1u) == 0u);
        assert(reworkd_sim_button(btn, 0u) == 0u);
    }
    assert(ctx.stock_button_count == before + 2u * 251u);
    for (btn = 0u; btn < 3u; ++btn) {
        assert(reworkd_sim_button(extra_btns[btn], 1u) == 0u);
    }
    assert(ctx.stock_button_count == before + 2u * 251u + 3u);
    assert(reworkd_mk2_is_open() == 0u);

    /* A non-FUNC button pressed while FUNC is held (ui_mode == 0x13) clears FUNC_HELD and blocks arming. */
    reworkd_sim_advance_4ms(&ctx, 100u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(ctx.ui_mode == 0x13u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_sim_button(5u, 1u) == 0u);
    assert((s->mk2_flags & (REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)) == 0u);
    assert(reworkd_sim_button(5u, 0u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);

    /* ui_mode != 0 clears all arming bits and never opens the menu. */
    ctx.ui_mode = 0x27u;
    s->mk2_flags = (uint8_t)(REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_COMBO | REWORKD_MK2_FUNC_HELD);
    assert(reworkd_sim_button(0u, 1u) == 0u);
    assert((s->mk2_flags & (REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_COMBO | REWORKD_MK2_FUNC_HELD)) == 0u);
}

static void test_mk2_magic_guard_makes_everything_a_noop(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    reworkd_sram_t snap;
    uint8_t src[256];
    uint8_t dst[256];
    uint8_t slot[256];
    uint16_t i;

    s = mk2_boot(&ctx, 1u);
    s->mk2_flags = REWORKD_MK2_MENU_OPEN | REWORKD_MK2_FUNC_ARMED;
    s->mk2_flags2 = REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_MEM_HELD;
    assert(reworkd_mk2_is_open() == 1u);
    s->magic = 0x0000u;
    memcpy(&snap, s, sizeof(snap));

    /* Core non-entry Mk2 helpers + mem hooks MUST stay no-ops when magic != 0x5257. */
    assert(reworkd_mk2_is_open() == 0u);
    reworkd_mk2_on_clock_tick();
    reworkd_mk2_menu_tick();
    assert(memcmp(&snap, s, sizeof(snap)) == 0);

    for (i = 0u; i < 256u; ++i) {
        src[i] = (uint8_t)(255u - i);
        slot[i] = 0u;
    }
    slot[0xE0u] = 0x4Du;
    slot[0xE1u] = 0x32u;
    slot[0xE2u] = (uint8_t)VB_VOICE_POLY3;
    slot[0xEFu] = mk2_xor15(&slot[0xE0u]);
    memset(dst, 0, sizeof(dst));
    reworkd_c_mem_save_hook(dst, src, REWORKD_PATTERN_SIZE_BYTES);
    assert(src[0xE0u] == (uint8_t)(255u - 0xE0u));
    assert(memcmp(dst, src, 256u) == 0);
    reworkd_c_mem_load_hook(dst, slot, REWORKD_PATTERN_SIZE_BYTES);
    assert(memcmp(dst, slot, 256u) == 0);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert(ctx.flash_commit_count == 0u);
    assert(ctx.all_notes_off_count == 0u);

    /* 0x5257 is the only magic that enables those guards (every single-bit flip is rejected). */
    {
        uint8_t bit;
        for (bit = 0u; bit < 16u; ++bit) {
            s->magic = (uint16_t)(REWORKD_SRAM_MAGIC ^ (uint16_t)(1u << bit));
            assert(reworkd_mk2_is_open() == 0u);
            reworkd_mk2_on_clock_tick();
            reworkd_mk2_menu_tick();
            reworkd_c_mem_load_hook(dst, slot, REWORKD_PATTERN_SIZE_BYTES);
            assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
        }
    }
    s->magic = REWORKD_SRAM_MAGIC;
    assert(reworkd_mk2_is_open() == 1u);

    /* Cold-boot lazy init: button and touch UI entries initialize magic == 0x5257 immediately. */
    memset(s, 0, sizeof(*s));
    ctx.ui_mode = 0x00u;
    ctx.sim_time_4ms = 0u;
    assert(s->magic == 0x0000u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(s->magic == REWORKD_SRAM_MAGIC);
    assert(ctx.ui_mode == 0x13u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    reworkd_sim_advance_4ms(&ctx, 15u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "Mh2 ") == 0);

    memset(s, 0, sizeof(*s));
    ctx.ui_mode = 0x00u;
    assert(s->magic == 0x0000u);
    assert(reworkd_sim_touch_ui(0x0001u) == 0u);
    assert(s->magic == REWORKD_SRAM_MAGIC);
    assert(reworkd_sim_touch_ui(0x0000u) == 0u);

    /* Platform context unbound (no active pattern / bank): SAVE commit degrades gracefully. */
    s = mk2_boot(&ctx, 1u);
    s->mk2_flags = REWORKD_MK2_MENU_OPEN;
    s->mk2_flags2 = (uint8_t)(REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE);
    s->mk2_pending_slot = 3u;
    reworkd_sim_bind(NULL);
    reworkd_mk2_on_clock_tick();
    reworkd_sim_bind(&ctx);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
    assert(s->mk2_pending_slot == 0xFFu);
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u);
    assert(ctx.active_pattern[0xE0u] != 0x4Du);
}

static void test_mk2_ui_events_outside_menu_arp_poly_lockout_and_transport(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint32_t touch_before;

    /* A: Arp ON, ui_mode 0: handled by the arp ingest, never forwarded to stock; same mask swallowed. */
    s = mk2_boot(&ctx, 1u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(s->arp_count == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u);
    assert(ctx.stock_touch_count == 0u);
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(s->arp_count == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(s->arp_count == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) == 0u);

    /* B: ui_mode != 0 (e.g. STEP REC): arp does not intercept; lockout while touching, cleared on 0. */
    ctx.ui_mode = 0x05u;
    touch_before = ctx.stock_touch_count;
    assert(reworkd_sim_touch_ui(0x0002u) == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(ctx.stock_touch_count == touch_before + 1u);
    assert(reworkd_sim_touch_ui(0x0006u) == 0u); /* lockout already set + ui_mode != 0 */
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);
    assert(ctx.stock_touch_count == touch_before + 3u);

    /* C: ui_mode 0 with LOCKOUT|ACTIVE stale flags: swallow until all-clear, then keyboard returns. */
    ctx.ui_mode = 0x00u;
    s->glob_pending |= (uint8_t)(REWORKD_PEND_TOUCH_LOCKOUT | REWORKD_PEND_TOUCH_ACTIVE);
    touch_before = ctx.stock_touch_count;
    assert(reworkd_sim_touch_ui(0x0004u) == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    assert(s->arp_count == 0u);
    assert(ctx.prev_touch_mask == 0x0004u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);
    assert(ctx.stock_touch_count == touch_before);

    /* D: arp off + Unison: the stock owns the keyboard (forwarded, returns 0). */
    s = mk2_boot(&ctx, 1u);
    assert(reworkd_sim_touch_ui(0x0001u) == 0u);
    assert(ctx.stock_touch_count == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    /* E: Poly3 (arp off): the ingest plays the paraphonic voices instead of the stock. */
    s = mk2_boot(&ctx, 1u);
    s->voice_mode = (uint8_t)VB_VOICE_POLY3;
    assert(reworkd_sim_touch_ui(0x0011u) == 1u);
    assert(s->vco_notes[0] != REWORKD_NOTE_NONE && s->vco_notes[1] != REWORKD_NOTE_NONE);
    assert(ctx.stock_touch_count == 0u);
    /* A panel button (STEP MODE=1) pressed while holding releases the notes and locks out. */
    assert(reworkd_sim_button(1u, 1u) == 0u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE && s->vco_notes[1] == REWORKD_NOTE_NONE);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);

    /* F: PLAY press with the transport stopped flushes a latched arp hold. */
    s = mk2_boot(&ctx, 1u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_arp_toggle_latch_ui();
    reworkd_arp_note_on(60u, 100u);
    reworkd_arp_note_off(60u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    assert(s->arp_count == 1u);
    ctx.seq_rec_armed = 1u;
    assert(reworkd_sim_button(2u, 1u) == 0u); /* still playing: nothing flushed */
    assert(s->arp_count == 1u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    assert(ctx.seq_rec_armed == 1u);
    ctx.seq_playing = 0u;
    assert(reworkd_sim_button(2u, 1u) == 0u);
    assert(s->arp_count == 0u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) == 0u);
    assert(ctx.seq_rec_armed == 1u);

    /* G: REC button passes cleanly to stock without touching arp latch state. */
    s = mk2_boot(&ctx, 1u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_arp_toggle_latch_ui();
    reworkd_arp_note_on(60u, 100u);
    reworkd_arp_note_off(60u);
    assert(s->arp_count == 1u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    ctx.seq_rec_armed = 1u;
    ctx.stock_button_count = 0u;
    assert(reworkd_sim_button(3u, 1u) == 0u);
    assert(ctx.stock_button_count == 1u);
    assert(s->arp_count == 1u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
    assert(ctx.seq_rec_armed == 1u);
    ctx.seq_rec_armed = 0u;
    assert(reworkd_sim_button(3u, 1u) == 0u);
    assert(ctx.stock_button_count == 2u);
    assert(s->arp_count == 1u);
    assert((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u);
}

static void test_mk2_selective_voice_flush_only_on_structural_change(void) {
    static const uint8_t non_structural[11] = { 1u, 2u, 3u, 4u, 5u, 6u, 10u, 11u, 12u, 13u, 14u };
    static const uint8_t structural[4] = { 0u, 7u, 8u, 9u }; /* arp en, voice mode, chord, EG trig */
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t before[16];
    uint8_t after[16];
    uint8_t i;

    for (i = 0u; i < 11u; ++i) {
        s = mk2_boot(&ctx, 0u);
        s->voice_mode = (uint8_t)VB_VOICE_POLY3;
        assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
        assert(s->vco_notes[0] == 60u);
        ctx.all_notes_off_count = 0u;
        mk2_open_menu(&ctx);
        reworkd_mem_pack_bytes(before);
        mk2_edit(non_structural[i]);
        assert(memcmp(before, s->mk2_draft, 16u) != 0);
        mk2_press_release(2u, 1u, 0u); /* PLAY, stopped => commit now */
        reworkd_mem_pack_bytes(after);
        assert(memcmp(after, s->mk2_draft, 16u) == 0); /* the edit really reached the live engine */
        assert(ctx.all_notes_off_count == 0u);
        assert(s->vco_notes[0] == 60u); /* the held note keeps sounding */
    }
    for (i = 0u; i < 4u; ++i) {
        s = mk2_boot(&ctx, 0u);
        s->voice_mode = (uint8_t)VB_VOICE_POLY3;
        assert(reworkd_sim_midi_note_on(0u, 60u, 100u) == 1u);
        ctx.all_notes_off_count = 0u;
        mk2_open_menu(&ctx);
        mk2_edit(structural[i]);
        mk2_press_release(2u, 1u, 0u);
        assert(ctx.all_notes_off_count == 1u);
        assert(s->vco_notes[0] == REWORKD_NOTE_NONE);
    }
}

static void test_mk2_defensive_corrupt_state_guards(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t defaults[16];
    uint8_t draft_snap[16];

    mk2_seed_defaults_literal(defaults);

    /* Import (MEMORY + Pad 14) while the platform bank is unreachable (NULL slot pointer): the draft
     * falls back to the glob defaults instead of dereferencing NULL. */
    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    mk2_tap_pad(&ctx, 7u, "PLy3");
    assert(reworkd_sim_button(0u, 1u) == 1u);
    reworkd_sim_bind(NULL);
    assert(reworkd_sim_touch_ui(0x2000u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    reworkd_sim_bind(&ctx);
    assert(memcmp(s->mk2_draft, defaults, 16u) == 0);
    assert(reworkd_mk2_is_open() == 1u);

    /* Corrupt flags: LIVE_DIRTY with LIVE_APPLY off (unreachable through the UI) expires WITHOUT queueing. */
    s = mk2_boot(&ctx, 1u);
    mk2_open_menu(&ctx);
    s->mk2_flags2 = REWORKD_MK2_F2_LIVE_DIRTY;
    s->mk2_live_t16ms = (uint8_t)(ctx.sim_ticks_4ms >> 2u);
    mk2_adv16(&ctx, 93u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    mk2_adv16(&ctx, 1u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_LIVE_DIRTY | REWORKD_MK2_F2_PEND_BAR_APPLY)) == 0u);

    /* Corrupt held pad index (16..254): inert, no cycle, no crash, draft untouched. */
    s = mk2_boot(&ctx, 0u);
    mk2_open_menu(&ctx);
    memcpy(draft_snap, s->mk2_draft, 16u);
    s->mk2_held_pad = 0x20u;
    assert(reworkd_sim_touch_ui(0x0001u) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(s->mk2_held_pad == 0x20u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
    s->mk2_held_pad = 16u;
    assert(reworkd_sim_touch_ui(0x0002u) == 1u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
}

/* DEF-MK2-01 (production defect, kept failing on purpose): inside the menu FUNC-down is swallowed
 * (stock never sees the press). If PLAY/REC is pressed while FUNC is still held, the menu exits and
 * FUNC_MENU_HELD is cleared WITHOUT arming a swallow for the pending FUNC release, so the later
 * FUNC-up falls through to the stock => the stock sees a FUNC release it never saw pressed
 * (and, when inside the 110-tick window of tap #1, that orphan release also arms a new double tap).
 * Expected stock traffic for the gesture FUNC down -> PLAY down -> FUNC up: 0 calls. */
static void test_mk2_defect_func_held_then_play_or_rec_orphans_stock_release(void) {
    static const uint32_t exits[2] = { 2u, 3u };
    uint8_t i;
    for (i = 0u; i < 2u; ++i) {
        reworkd_sim_ctx_t ctx;
        reworkd_sram_t *s = mk2_boot(&ctx, 1u);
        uint32_t btn_before;
        uint32_t orphan_calls;
        ctx.seq_step = 5u;
        mk2_open_menu(&ctx);
        mk2_edit(7u);
        btn_before = ctx.stock_button_count;
        assert(reworkd_sim_button(7u, 1u) == 1u);          /* FUNC down inside the menu: swallowed */
        assert(reworkd_sim_button(exits[i], 1u) == 1u);    /* PLAY/REC down: exits the menu */
        assert(reworkd_mk2_is_open() == 0u);
        if ((s->mk2_flags & REWORKD_MK2_SWALLOW_FUNC_REL) == 0u) {
            fprintf(stderr, "  DEF-MK2-01: btn %u exit left no swallow armed for the held FUNC release\n",
                    (unsigned)exits[i]);
        }
        assert((s->mk2_flags & REWORKD_MK2_SWALLOW_FUNC_REL) != 0u);
        (void)reworkd_sim_button(7u, 0u);                  /* FUNC up */
        orphan_calls = ctx.stock_button_count - btn_before;
        if (orphan_calls != 0u) {
            fprintf(stderr, "  DEF-MK2-01: btn %u exit -> %u orphan stock FUNC-release call(s), expected 0\n",
                    (unsigned)exits[i], (unsigned)orphan_calls);
        }
        assert(orphan_calls == 0u);
        assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u); /* the orphan release must not arm a double tap */
    }
}

/* ------------------------------------------------------------------------- */
/* Ola 2D: tests that kill the 10 Mk2 mutation survivors (G02-08/09, G03-05, */
/* G05-05/05b/08/09, G09-07, G10-07). Exercises the REAL firmware host-sim.  */
/* ------------------------------------------------------------------------- */

/* G02-08: menu_tick must re-seed mk2_prev_step when the Live-Apply debounce queues the bar-end apply. */
static void test_mk2_w2d_g02_08_debounce_expiry_reseeds_prev_step(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;

    /* Open at step 0, step moves to 15 INSIDE the menu with no clock tick, debounce expires. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 0u;
    mk2_open_menu(&ctx);
    assert(s->mk2_prev_step == 0u);
    mk2_press_release(1u, 1u, 1u); /* STEP MODE on */
    mk2_edit(7u);                   /* UnIS -> PLy3 */
    ctx.seq_step = 15u;
    mk2_adv16(&ctx, 94u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    assert(s->mk2_prev_step == 15u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    /* Wrap 15 -> 1 with a single clock tick (no tick at step 15 in between) must commit. */
    ctx.seq_step = 1u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(s->mk2_prev_step == 1u);

    /* Inverse: open at 15, step is 2 when the debounce expires, 2 -> 3 is NOT a wrap. */
    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 15u;
    mk2_open_menu(&ctx);
    assert(s->mk2_prev_step == 15u);
    mk2_press_release(1u, 1u, 1u);
    mk2_edit(7u);
    ctx.seq_step = 2u;
    mk2_adv16(&ctx, 94u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->mk2_prev_step == 2u);
    ctx.seq_step = 3u;
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert(s->mk2_prev_step == 3u);
    ctx.seq_step = 0u; /* the real wrap finally commits */
    reworkd_sim_clock_tick();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
}

/* G02-09: leaving through PLAY/REC while playing must re-seed mk2_prev_step with the CURRENT step. */
static void test_mk2_w2d_g02_09_play_rec_exit_reseeds_prev_step(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t is_rec;

    for (is_rec = 0u; is_rec < 2u; ++is_rec) {
        uint32_t exit_btn = (is_rec != 0u) ? 3u : 2u;

        /* Open at 0, advance to 15 inside the menu, exit; 15 -> 1 wraps immediately. */
        s = mk2_boot(&ctx, 1u);
        ctx.seq_step = 0u;
        mk2_open_menu(&ctx);
        assert(s->mk2_prev_step == 0u);
        mk2_edit(7u);
        ctx.seq_step = 15u;
        mk2_press_release(exit_btn, 1u, 0u);
        assert(reworkd_mk2_is_open() == 0u);
        assert(s->mk2_prev_step == 15u);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
        ctx.seq_step = 1u;
        reworkd_sim_clock_tick();
        assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);

        /* Inverse: open at 15, exit at 2, 2 -> 3 must NOT commit. */
        s = mk2_boot(&ctx, 1u);
        ctx.seq_step = 15u;
        mk2_open_menu(&ctx);
        mk2_edit(7u);
        ctx.seq_step = 2u;
        mk2_press_release(exit_btn, 1u, 0u);
        assert(s->mk2_prev_step == 2u);
        ctx.seq_step = 3u;
        reworkd_sim_clock_tick();
        assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
        ctx.seq_step = 0u;
        reworkd_sim_clock_tick();
        assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    }
}

/* G03-05: reopen must save into the slot captured at REC time, not the (changed) active slot. */
static void test_mk2_w2d_g03_05_reopen_saves_into_captured_pending_slot(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t slot5_before[256];
    uint8_t slot2_notes_before[0xE0u];

    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    ctx.active_mem_slot = 2u;
    mk2_open_menu(&ctx);
    mk2_edit(7u);
    mk2_press_release(3u, 1u, 0u); /* REC while playing: queued apply + save */
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->mk2_pending_slot == 2u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_SAVE) != 0u);

    ctx.active_mem_slot = 5u; /* user changes memory slot before the bar end */
    memcpy(slot5_before, ctx.ram_patterns[5], 256u);
    memcpy(slot2_notes_before, ctx.ram_patterns[2], 0xE0u);
    reworkd_sim_advance_4ms(&ctx, 100u);
    mk2_open_via_double_tap(&ctx, 15u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(s->mk2_pending_slot == 0xFFu);
    assert((s->mk2_flags2 & (REWORKD_MK2_F2_PEND_BAR_APPLY | REWORKD_MK2_F2_PEND_BAR_SAVE)) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert(ctx.ram_patterns[2][0xE0u] == 0x4Du && ctx.ram_patterns[2][0xE1u] == 0x32u);
    assert(ctx.ram_patterns[2][0xE2u] == (uint8_t)VB_VOICE_POLY3);
    assert(mk2_xor15(&ctx.ram_patterns[2][0xE0u]) == ctx.ram_patterns[2][0xEFu]);
    assert(memcmp(ctx.ram_patterns[2], slot2_notes_before, 0xE0u) == 0);
    assert(memcmp(ctx.ram_patterns[5], slot5_before, 256u) == 0);
    assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u);
}

/* G09-07: Pad 16 (index 15) is inert: it must never mark Live-Apply dirty nor withdraw a queued apply. */
static void test_mk2_w2d_g09_07_pad16_never_marks_live_dirty(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t draft_snap[16];

    s = mk2_boot(&ctx, 1u);
    ctx.seq_step = 5u;
    mk2_open_menu(&ctx);
    mk2_press_release(1u, 1u, 1u); /* STEP MODE on */
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u);
    memcpy(draft_snap, s->mk2_draft, 16u);
    mk2_edit(15u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    assert(memcmp(s->mk2_draft, draft_snap, 16u) == 0);
    assert(strcmp(ctx.last_7seg, "----") == 0);

    /* Queue a real apply, then touch Pad 16: the queued apply must survive untouched. */
    mk2_edit(7u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) != 0u);
    mk2_adv16(&ctx, 94u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    mk2_edit(15u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    assert((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u);
    ctx.seq_step = 0u;
    reworkd_sim_clock_tick(); /* 5 -> 0 wrap: the queued apply still commits */
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
}

/* G10-07: another button or a key touch between two FUNC taps cancels the double-tap arming. */
static void test_mk2_w2d_g10_07_other_input_cancels_func_armed(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t via_touch;

    for (via_touch = 0u; via_touch < 2u; ++via_touch) {
        s = mk2_boot(&ctx, 0u);
        reworkd_sim_advance_4ms(&ctx, 100u);
        assert(reworkd_sim_button(7u, 1u) == 0u);
        assert(reworkd_sim_button(7u, 0u) == 0u);
        assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
        reworkd_sim_advance_4ms(&ctx, 10u); /* well inside the 110-tick window */
        if (via_touch != 0u) {
            (void)reworkd_sim_touch_ui(0x0001u);
            assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
            (void)reworkd_sim_touch_ui(0x0000u);
        } else {
            assert(reworkd_sim_button(5u, 1u) == 0u);
            assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
            assert(reworkd_sim_button(5u, 0u) == 0u);
        }
        reworkd_sim_advance_4ms(&ctx, 10u);
        assert(reworkd_sim_button(7u, 1u) == 0u); /* NOT a double tap */
        assert(reworkd_mk2_is_open() == 0u);
        assert(reworkd_sim_button(7u, 0u) == 0u);
        assert(reworkd_mk2_is_open() == 0u);
    }
}

/* G05-05/05b/08/09: FUNC-hold pad passthrough: exact stock button sequence + panel restore on release. */
static void test_mk2_w2d_g05_passthrough_exact_stock_buttons_and_panel_restore(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t live;

    for (live = 0u; live < 2u; ++live) {
        s = mk2_boot(&ctx, 1u);
        mk2_open_menu(&ctx);
        if (live != 0u) {
            mk2_press_release(1u, 1u, 1u); /* STEP MODE on */
        }
        mk2_edit(7u); /* UnIS -> PLy3: led mask == bit 7 */
        assert(reworkd_mk2_led_mask() == 0x0080u);

        reworkd_sim_clear_stock_btn_log(&ctx);
        assert(ctx.stock_btn_log_n == 0u);
        assert(reworkd_sim_button(7u, 1u) == 1u);
        assert(ctx.stock_btn_log_n == 0u); /* FUNC press is held back from the stock */
        assert(reworkd_sim_touch_ui(0x0400u) == 1u);
        assert(ctx.stock_btn_log_n == 1u);
        assert(ctx.stock_btn_log[0] == (uint8_t)((7u << 1) | 1u)); /* stock FUNC press on the first pad */
        assert(reworkd_sim_touch_ui(0x0C00u) == 1u);
        assert(reworkd_sim_touch_ui(0x0000u) == 1u);
        assert(ctx.stock_btn_log_n == 1u);
        assert((s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) != 0u);

        /* Stock traffic dirties the panel while FUNC is passed through. */
        ctx.func_led_blink = 0u;
        ctx.step_mode_led = (live != 0u) ? 0u : 1u;
        ctx.step_leds_mask = 0xFFFFu;
        assert(reworkd_sim_button(7u, 0u) == 1u);

        assert(ctx.stock_btn_log_n == 2u);
        assert(ctx.stock_btn_log[0] == 15u);
        assert(ctx.stock_btn_log[1] == 14u); /* stock FUNC release */
        assert(reworkd_mk2_is_open() == 1u);
        assert((s->mk2_flags2 & (REWORKD_MK2_F2_FUNC_PASS | REWORKD_MK2_F2_FUNC_MENU_HELD)) == 0u);
        assert(ctx.func_led_blink == 1u);
        assert(ctx.step_mode_led == live);
        assert(ctx.step_leds_mask == 0x0080u);
        assert(ctx.step_leds_mask == reworkd_mk2_led_mask());
    }
}

/* Wave 2A: Real-silicon ui_mode == 0x13 FUNC handling, non-FUNC modes, and cold-boot lazy init. */
static void test_mk2_real_silicon_func_ui_mode_and_cold_boot(void) {
    static const uint8_t blocked_modes[3] = { 0x14u, 0x26u, 0x27u };
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint8_t i;

    /* 1. FUNC press (0x80) drives ui_mode 0x00 -> 0x13; FUNC release with FUNC_HELD==1 while
     *    ui_mode==0x13 sets FUNC_ARMED and stock restores 0x00; Tap #2 opens the menu. */
    s = mk2_boot(&ctx, 0u);
    assert(ctx.ui_mode == 0x00u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(ctx.ui_mode == 0x13u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    reworkd_sim_advance_4ms(&ctx, 20u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "Mh2 ") == 0);

    /* 2. FUNC release while ui_mode == 0x13 with FUNC_HELD == 0 MUST NOT arm double-tap. */
    s = mk2_boot(&ctx, 0u);
    ctx.ui_mode = 0x13u;
    s->mk2_flags = 0u;
    s->mk2_func_t4ms = ctx.sim_time_4ms;
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);

    /* 3. FUNC press/release while ui_mode is 0x14 / 0x26 / 0x27 MUST NOT set FUNC_HELD or arm. */
    for (i = 0u; i < 3u; ++i) {
        s = mk2_boot(&ctx, 0u);
        ctx.ui_mode = blocked_modes[i];
        s->mk2_flags = REWORKD_MK2_FUNC_ARMED;
        assert(reworkd_sim_button(7u, 0x80u) == 0u);
        assert((s->mk2_flags & (REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)) == 0u);
        assert(ctx.ui_mode == blocked_modes[i]);
        assert(reworkd_sim_button(7u, 0u) == 0u);
        assert((s->mk2_flags & (REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)) == 0u);
        assert(reworkd_mk2_is_open() == 0u);
    }

    /* 4. FUNC held (ui_mode == 0x13) + PLAY (btn_idx == 2) + FUNC release MUST NOT arm. */
    s = mk2_boot(&ctx, 0u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(ctx.ui_mode == 0x13u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_sim_button(2u, 1u) == 0u);
    assert((s->mk2_flags & (REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)) == 0u);
    assert(reworkd_sim_button(2u, 0u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);

    /* 5. Cold-boot (s->magic == 0) double-tap FUNC (0x80) and touch lazy init without prior CC. */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    memset(s, 0, sizeof(*s));
    ctx.ui_mode = 0x00u;
    assert(s->magic == 0x0000u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(s->magic == REWORKD_SRAM_MAGIC);
    assert(ctx.ui_mode == 0x13u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.ui_mode == 0x00u);
    reworkd_sim_advance_4ms(&ctx, 15u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "Mh2 ") == 0);

    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    memset(s, 0, sizeof(*s));
    ctx.ui_mode = 0x00u;
    assert(reworkd_sim_touch_ui(0x0001u) == 0u);
    assert(s->magic == REWORKD_SRAM_MAGIC);

    /* 6. G11-04: FUNC press (0x80) while ui_mode == 0x13 inside 110u window with FUNC_ARMED|FUNC_HELD
     *    or FUNC_HELD alone must wipe arming bits, preserve mk2_func_t4ms, and never open. */
    s = mk2_boot(&ctx, 0u);
    ctx.ui_mode = 0x13u;
    ctx.sim_time_4ms = 40u;
    s->mk2_func_t4ms = 40u;
    s->mk2_flags = (uint8_t)(REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_COMBO | REWORKD_MK2_FUNC_HELD);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->mk2_flags == 0u);
    assert(s->mk2_func_t4ms == 40u);

    s = mk2_boot(&ctx, 0u);
    ctx.ui_mode = 0x13u;
    ctx.sim_time_4ms = 60u;
    s->mk2_func_t4ms = 60u;
    s->mk2_flags = REWORKD_MK2_FUNC_HELD;
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->mk2_flags == 0u);
    assert(s->mk2_func_t4ms == 60u);
}

int main(void) {
    test_sram_layout_and_init();
    test_stress_zero_stuck_notes_and_voice_modes();
    test_multi_3ch_independent_and_wrap();
    test_arpeggiator_full_engine();
    test_livesp16_modulation_and_v201_parity();
    test_midi_clamp7_and_sysex_qa_guard();
    test_latch_on_play_arp_rec_16_and_bughunt_guards();
    test_mk2_menu_and_per_memory_save();
    test_mk2_menu_pro_live_flows();
    test_mk2_reopen_commits_pending_play_and_rec();
    test_mk2_reopen_without_pending_and_with_active_touch();
    test_mk2_memory_pad1_8_disabled_and_rld_from_live();
    test_mk2_import_pads_9_16_valid_invalid_and_corrupt();
    test_mk2_undo_literal_after_live_apply_import_and_step_mode_off();
    test_mk2_live_debounce_restart_and_8bit_wrap();
    test_mk2_func_window_and_pad_hold_8bit_timers();
    test_mk2_bar_end_short_pattern_wrap_stop_fallback_and_prev_step_ff();
    test_mk2_play_rec_stopped_vs_running_and_func_held_balance();
    test_mk2_hold_func_pad_passthrough_and_inverted_combo_order();
    test_mk2_touch_masks_and_button_range();
    test_mk2_magic_guard_makes_everything_a_noop();
    test_mk2_ui_events_outside_menu_arp_poly_lockout_and_transport();
    test_mk2_selective_voice_flush_only_on_structural_change();
    test_mk2_defensive_corrupt_state_guards();
    test_mk2_defect_func_held_then_play_or_rec_orphans_stock_release();
    test_mk2_w2d_g02_08_debounce_expiry_reseeds_prev_step();
    test_mk2_w2d_g02_09_play_rec_exit_reseeds_prev_step();
    test_mk2_w2d_g03_05_reopen_saves_into_captured_pending_slot();
    test_mk2_w2d_g09_07_pad16_never_marks_live_dirty();
    test_mk2_w2d_g10_07_other_input_cancels_func_armed();
    test_mk2_w2d_g05_passthrough_exact_stock_buttons_and_panel_restore();
    test_mk2_real_silicon_func_ui_mode_and_cold_boot();
    if (g_failures != 0) {
        fprintf(stderr, "REWORKD firmware C11 host emulation suite FAILED (%d failures)\n", g_failures);
        return 1;
    }
    printf("REWORKD firmware C11 host emulation suite PASSED (32/32 suites)\n");
    return 0;
}
