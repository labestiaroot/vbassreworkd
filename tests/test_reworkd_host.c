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
    assert(reworkd_sim_touch_update(0x0001u) == 1u);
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
        int8_t samp;
        reworkd_sim_midi_cc(0u, REWORKD_CC_LFO2_WAVE, wave_cc[i]);
        assert((s->lfo_cfg & REWORKD_LFO_WAVE_MASK) == i);
        samp = reworkd_lfo2_sample_bipolar();
        assert(samp >= -127 && samp <= 127);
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

    /* 3. Arp-Rec-16 (Auto-start + 16-step auto-disarm + flush) */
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
    assert(ctx.seq_playing == 1u);
    assert(ctx.seq_play_start_count == 1u);
    assert(ctx.seq_rec_armed == 1u);
    assert((s->glob_pending & REWORKD_PEND_ARP_REC_ACTIVE) != 0u);
    assert(((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) >> REWORKD_ARP_REC_STEPS_SHIFT) == 1u);

    for (tick = 0u; tick < 84u; ++tick) {
        reworkd_arp_ppqn_tick();
    }
    assert(ctx.seq_rec_armed == 1u);
    assert(ctx.seq_rec_stop_count == 0u);
    assert(((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) >> REWORKD_ARP_REC_STEPS_SHIFT) == 15u);

    for (tick = 0u; tick < 6u; ++tick) {
        reworkd_arp_ppqn_tick();
    }
    assert(ctx.seq_rec_armed == 0u);
    assert(ctx.seq_rec_stop_count == 1u);
    assert((s->glob_pending & REWORKD_PEND_ARP_REC_ACTIVE) == 0u);
    assert((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) == 0u);
    assert(s->arp_count == 0u);

    /* Early manual disarm at step 5 clears REWORKD_PEND_ARP_REC_ACTIVE + step counter */
    reworkd_sim_init(&ctx, 0u);
    s = reworkd_sim_get_sram();
    ctx.seq_playing = 0u;
    ctx.seq_rec_armed = 1u;
    ctx.touch_octave = 2u;
    ctx.ui_mode = 0x00u;
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_ENABLE, 127u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_MODE, 0u);
    reworkd_sim_midi_cc(0u, REWORKD_CC_ARP_DIV, 64u);
    assert(reworkd_sim_touch_update(0x0001u) == 1u);
    for (tick = 0u; tick < 24u; ++tick) {
        reworkd_arp_ppqn_tick();
    }
    assert(((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) >> REWORKD_ARP_REC_STEPS_SHIFT) == 5u);
    ctx.seq_rec_armed = 0u;
    reworkd_arp_ppqn_tick();
    assert((s->glob_pending & REWORKD_PEND_ARP_REC_ACTIVE) == 0u);
    assert((s->arp_dir_oct & REWORKD_ARP_REC_STEPS_MASK) == 0u);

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
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(ctx, gap_4ms);
    assert(reworkd_sim_button(7u, 1u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
}

static void mk2_tap_pad(reworkd_sim_ctx_t *ctx, uint8_t pad_0_15, const char *expected_label) {
    uint16_t mask = (uint16_t)(1u << pad_0_15);
    assert(reworkd_sim_touch_ui(mask) == 1u);
    reworkd_sim_advance_4ms(ctx, 10u);
    reworkd_sim_main_poll();
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    if (expected_label != NULL) {
        assert(strcmp(ctx->last_7seg, expected_label) == 0);
    }
}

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

    /* Single FUNC tap passes to stock and does not open menu */
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);
    assert(ctx.stock_button_count == 2u);

    /* Expired window (> 88 ticks / 352 ms) via main_poll resets arming */
    reworkd_sim_advance_4ms(&ctx, 89u);
    reworkd_sim_main_poll();
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);

    /* Expired window (> 88 ticks) without main_poll also must not open */
    reworkd_sim_advance_4ms(&ctx, 89u);
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);

    /* Let tap-1 arming from line above expire before testing FUNC + Pad 11 combo */
    reworkd_sim_advance_4ms(&ctx, 89u);
    reworkd_sim_main_poll();

    /* FUNC + Pad 11 held combo clears arming and blocks double-tap entry */
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_touch_ui(0x0400u) == 0u);
    assert(reworkd_sim_touch_ui(0x0000u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(ctx.func_led_blink == 0u);

    /* Non-play ui_mode != 0x00 blocks double-tap entry */
    ctx.ui_mode = 0x05u;
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);

    /* Exact 88-tick double-tap in ui_mode == 0x00 opens Mk2 menu and swallows tap #2 */
    ctx.ui_mode = 0x00u;
    ctx.stock_button_count = 0u;
    assert(reworkd_sim_button(7u, 1u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    assert(ctx.stock_button_count == 2u);
    reworkd_sim_advance_4ms(&ctx, 88u);
    assert(reworkd_sim_button(7u, 1u) == 1u);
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
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_UNISON);
    assert((s->mk2_draft[4] & REWORKD_ARP_CFG_ENABLE) == 0u);
    assert(s->mk2_draft[11] == 0u);
    assert(ctx.step_leds_mask == 0u);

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
    mk2_tap_pad(&ctx, 7u, "PLy3");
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
    mk2_tap_pad(&ctx, 7u, "oct ");
    assert(reworkd_sim_button(3u, 1u) == 1u);
    assert(reworkd_sim_button(3u, 0u) == 0u);
    assert(strcmp(ctx.last_7seg, "S M3") == 0);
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

    /* Way 1: Clean release of MEMORY -> reload draft from active slot ("rLd "), stays open */
    mk2_tap_pad(&ctx, 7u, "PLy3");
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_POLY3);
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
    assert(strcmp(ctx.last_7seg, "rLd ") == 0);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_UNISON);

    /* Way 2: HOLD MEMORY + Pad 4 -> full load slot 3 ("M 4 "), syncs mk2_draft, stays open */
    prev_mem_loads = ctx.mem_load_count;
    assert(reworkd_sim_button(0u, 1u) == 1u);
    assert(reworkd_sim_touch_ui(0x0008u) == 1u); /* Pad 4 -> slot 3 */
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(ctx.mem_load_count == prev_mem_loads + 1u);
    assert(ctx.active_mem_slot == 3u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_POLY3);
    assert((s->mk2_draft[4] & REWORKD_ARP_CFG_ENABLE) != 0u);
    assert(strcmp(ctx.last_7seg, "M 4 ") == 0);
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
    assert(ctx.active_mem_slot == 3u);
    assert(strcmp(ctx.last_7seg, "I M5") == 0);
    assert(s->mk2_draft[2] == (uint8_t)VB_VOICE_CHORD);
    assert(((s->mk2_draft[3] & REWORKD_VC_CHORD_MASK) >> REWORKD_VC_CHORD_SHIFT) == 4u);
    assert(memcmp(ctx.active_pattern, pat_notes_snap, 0xE0u) == 0);
    assert(memcmp(&ctx.active_pattern[0xF0u], pat_tail_snap, 16u) == 0);
    assert(reworkd_mk2_is_open() == 1u);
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
    if (g_failures != 0) {
        fprintf(stderr, "REWORKD firmware C11 host emulation suite FAILED (%d failures)\n", g_failures);
        return 1;
    }
    printf("REWORKD firmware C11 host emulation suite PASSED (9/9 suites)\n");
    return 0;
}
