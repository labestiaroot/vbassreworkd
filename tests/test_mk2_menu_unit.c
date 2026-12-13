/*
 * Ola 2B - L1 (unit) pyramid layer for the Mk2 Menu Pro persistence + pad evaluation helpers.
 *
 * Exercises the REAL firmware (libreworkd_host.a, -DREWORKD_TARGET_HOST=1) through its public
 * helper surface: reworkd_mem_pack_bytes / reworkd_mem_unpack_bytes / reworkd_mem_unpack_slot /
 * reworkd_mem_apply_glob_defaults / save+load hooks / reworkd_mk2_format_pad_val /
 * reworkd_mk2_led_mask / reworkd_mk2_handle_touch / reworkd_mk2_handle_button.
 * The static cycle_pad / pad_eval are reached through that surface (tap-to-cycle on the draft).
 * All expected values are INDEPENDENT literals from the Mk2 spec (never imported from the SUT).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reworkd_host_sim.h"
#include "volca_bass_hal/vb_hal.h"

static int g_failures = 0;
static uint32_t g_checks = 0u;

#define assert(cond)                                                            \
    do {                                                                        \
        g_checks += 1u;                                                         \
        if (!(cond)) {                                                          \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            g_failures += 1;                                                    \
        }                                                                       \
    } while (0)

static uint8_t xor15(const uint8_t b[16]) {
    uint8_t x = 0u;
    uint8_t i;
    for (i = 0u; i < 15u; ++i) {
        x ^= b[i];
    }
    return x;
}

static void seal(uint8_t b[16]) {
    b[15] = xor15(b);
}

static reworkd_sram_t *boot(reworkd_sim_ctx_t *ctx) {
    reworkd_sim_init(ctx, 0u);
    ctx->ui_mode = 0x00u;
    ctx->seq_playing = 0u;
    return reworkd_sim_get_sram();
}

static void open_menu(reworkd_sim_ctx_t *ctx) {
    reworkd_sim_advance_4ms(ctx, 100u);
    assert(reworkd_sim_button(7u, 0x80u) == 0u);
    assert(reworkd_sim_button(7u, 0u) == 0u);
    reworkd_sim_advance_4ms(ctx, 15u);
    assert(reworkd_sim_button(7u, 0x80u) == 1u);
    assert(reworkd_sim_button(7u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);
}

static void base_buffer(uint8_t b[16]) {
    memset(b, 0, 16u);
    b[0] = 0x4Du;
    b[1] = 0x32u;
    b[2] = (uint8_t)VB_VOICE_POLY3;
    b[5] = (uint8_t)VB_ARP_DIV_1_16;
    b[6] = 50u;
    b[12] = 0x5Cu;
    b[14] = 0x15u;
    seal(b);
}

/* ------------------------------------------------------------------------- */
/* pack / unpack                                                             */
/* ------------------------------------------------------------------------- */

static void test_pack_unpack_exact_round_trip(void) {
    static const uint8_t expected[16] = {
        0x4Du, 0x32u, 0x05u, 0x34u, 0xC5u, 0x03u, 0x4Du, 0x63u,
        0xE3u, 0x64u, 0x21u, 0x2Du, 0xA7u, 0xDBu, 0x2Au, 0x7Bu
    };
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);
    uint8_t buf[16];
    uint8_t again[16];
    uint32_t keep_ext;

    s->voice_mode = 5u;
    s->voice_cursor = 0x36u; /* cursor 2 | chord 5 | trig multi */
    s->arp_cfg = 0xC5u;
    s->arp_div = 0xD3u;      /* swing_odd | latched | state 2 | div 3 */
    s->arp_gate = 77u;
    s->seq_swing = 99u;
    s->lfo_cfg = 0xE3u;      /* drift_en | dual_env | sync 4 | wave 3 */
    s->lfo_cutoff_depth = 100u;
    s->lfo_amp_depth = 33u;
    reworkd_ext_set_drift(s, 45u);
    s->ext_status |= REWORKD_EXT_VEL_EN_BIT;
    s->vel_cfg = 0xA7u;
    s->vco_wave_mask = 0x0Bu;
    s->vco_mute_mask = 0x05u;
    s->vco_oct_packed = (int8_t)0x2A;

    memset(buf, 0xEE, sizeof(buf));
    reworkd_mem_pack_bytes(buf);
    assert(memcmp(buf, expected, 16u) == 0);
    assert(buf[15] == xor15(buf));

    /* Scramble every serialised field, keep unrelated ext_status bits to prove they survive. */
    reworkd_ext_set_held(s, 3u);
    reworkd_ext_set_level(s, 70u);
    s->ext_status |= REWORKD_EXT_CC_ECHO_BIT;
    keep_ext = s->ext_status & (REWORKD_EXT_LEVEL_MASK | REWORKD_EXT_CC_ECHO_BIT);
    s->voice_mode = 0u;
    s->voice_cursor = 0x03u;
    s->arp_cfg = 0x00u;
    s->arp_div = 0xF4u;
    s->arp_gate = 10u;
    s->seq_swing = 1u;
    s->lfo_cfg = 0x00u;
    s->lfo_cutoff_depth = 1u;
    s->lfo_amp_depth = 2u;
    reworkd_ext_set_drift(s, 1u);
    s->ext_status &= ~REWORKD_EXT_VEL_EN_BIT;
    s->vel_cfg = 0x00u;
    s->vco_wave_mask = 0x00u;
    s->vco_mute_mask = 0x00u;
    s->vco_oct_packed = 0;
    s->vco_notes[0] = 64u;

    ctx.all_notes_off_count = 0u;
    assert(reworkd_mem_unpack_bytes(buf) == 1u);
    assert(s->voice_mode == 5u);
    assert(s->voice_cursor == 0x37u);   /* cursor bits (0b11) are NOT part of the block */
    assert(s->arp_cfg == 0xC5u);
    assert((s->arp_div & REWORKD_ARP_DIV_MASK) == 3u); /* div replaced (flush legitimately resets arp state bits) */
    assert(s->arp_gate == 77u);
    assert(s->seq_swing == 99u);
    assert(s->lfo_cfg == 0xE3u);
    assert(s->lfo_cutoff_depth == 100u);
    assert(s->lfo_amp_depth == 33u);
    assert(reworkd_ext_get_drift(s) == 45u);
    assert((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u);
    assert((s->ext_status & (REWORKD_EXT_LEVEL_MASK | REWORKD_EXT_CC_ECHO_BIT)) == keep_ext);
    assert(s->vel_cfg == 0xA7u);
    assert(s->vco_wave_mask == 0x0Bu);
    assert(s->vco_mute_mask == 0x05u);
    assert(s->vco_oct_packed == (int8_t)0x2A);
    assert(ctx.wave_mask == 0x03u);     /* override bit 3 => set_vco_waves(mask & 7) */
    assert(ctx.all_notes_off_count == 1u);
    assert(s->vco_notes[0] == REWORKD_NOTE_NONE);

    reworkd_mem_pack_bytes(again);
    assert(memcmp(again, expected, 16u) == 0);

    /* No structural change => no flush => arp state/hold/swing_odd bits of arp_div are preserved. */
    s->arp_div = 0xF4u;
    s->arp_gate = 10u;
    ctx.all_notes_off_count = 0u;
    assert(reworkd_mem_unpack_bytes(buf) == 1u);
    assert(ctx.all_notes_off_count == 0u);
    assert(s->arp_div == 0xF3u);
    assert(s->arp_gate == 77u);

    /* VEL_EN = 0 clears only that bit. */
    buf[13] = (uint8_t)(buf[13] & 0x7Fu);
    seal(buf);
    assert(reworkd_mem_unpack_bytes(buf) == 1u);
    assert((s->ext_status & REWORKD_EXT_VEL_EN_BIT) == 0u);
    assert((s->ext_status & (REWORKD_EXT_LEVEL_MASK | REWORKD_EXT_CC_ECHO_BIT)) == keep_ext);
    reworkd_mem_pack_bytes(again);
    assert(again[13] == 0x5Bu);

    /* NULL output pointer is ignored (no write, no crash). */
    reworkd_mem_pack_bytes(NULL);
}

static void unpack_one(uint8_t idx, uint8_t val, reworkd_sram_t **out_s, reworkd_sim_ctx_t *ctx) {
    uint8_t b[16];
    base_buffer(b);
    b[idx] = val;
    seal(b);
    *out_s = boot(ctx);
    assert(reworkd_mem_unpack_bytes(b) == 1u);
}

static void test_unpack_sanitization_clamps(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s;
    uint16_t v;
    /* voice_mode: 0..6 legal, >6 => Unison */
    static const uint8_t voice_in[5]  = { 0u, 5u, 6u, 7u, 255u };
    static const uint8_t voice_out[5] = { 0u, 5u, 6u, 0u, 0u };
    /* arp div byte: low 3 bits, >= 6 => 1/16 (3) */
    static const uint8_t div_in[6]  = { 0u, 5u, 6u, 7u, 0xFEu, 0xFDu };
    static const uint8_t div_out[6] = { 0u, 5u, 3u, 3u, 3u, 5u };
    /* gate: 5..100 */
    static const uint8_t gate_in[8]  = { 0u, 4u, 5u, 6u, 99u, 100u, 101u, 255u };
    static const uint8_t gate_out[8] = { 5u, 5u, 5u, 6u, 99u, 100u, 100u, 100u };
    /* lfo_cfg raw => sanitized (wave >= 5 cleared, sync >= 6 cleared, dual/drift preserved) */
    static const uint8_t lfo_in[10]  = { 0x04u, 0x05u, 0x07u, 0x45u, 0x28u, 0x30u, 0x38u, 0xFFu, 0xC4u, 0xACu };
    static const uint8_t lfo_out[10] = { 0x04u, 0x00u, 0x00u, 0x40u, 0x28u, 0x00u, 0x00u, 0xC0u, 0xC4u, 0xACu };

    for (v = 0u; v < 5u; ++v) {
        unpack_one(2u, voice_in[v], &s, &ctx);
        assert(s->voice_mode == voice_out[v]);
    }
    for (v = 0u; v < 6u; ++v) {
        unpack_one(5u, div_in[v], &s, &ctx);
        assert((s->arp_div & REWORKD_ARP_DIV_MASK) == div_out[v]);
    }
    for (v = 0u; v < 8u; ++v) {
        unpack_one(6u, gate_in[v], &s, &ctx);
        assert(s->arp_gate == gate_out[v]);
    }
    for (v = 0u; v < 10u; ++v) {
        unpack_one(8u, lfo_in[v], &s, &ctx);
        assert(s->lfo_cfg == lfo_out[v]);
    }
    /* 7-bit depth fields (swing, cutoff, amp, drift): clamp at 127, exact below. */
    for (v = 0u; v < 4u; ++v) {
        static const uint8_t d_in[4]  = { 0u, 127u, 128u, 255u };
        static const uint8_t d_out[4] = { 0u, 127u, 127u, 127u };
        unpack_one(7u, d_in[v], &s, &ctx);
        assert(s->seq_swing == d_out[v]);
        unpack_one(9u, d_in[v], &s, &ctx);
        assert(s->lfo_cutoff_depth == d_out[v]);
        unpack_one(10u, d_in[v], &s, &ctx);
        assert(s->lfo_amp_depth == d_out[v]);
        unpack_one(11u, d_in[v], &s, &ctx);
        assert(reworkd_ext_get_drift(s) == d_out[v]);
    }
    /* vco_wave_mask 0x0F: stored as 0x0F, hardware gets (mask & 7) == 7; 0x07 never calls the HAL. */
    unpack_one(13u, 0x0Fu, &s, &ctx);
    assert(s->vco_wave_mask == 0x0Fu);
    assert(ctx.wave_mask == 0x07u);
    {
        uint8_t b[16];
        base_buffer(b);
        b[13] = 0x07u;
        seal(b);
        s = boot(&ctx);
        ctx.wave_mask = 0xAAu;
        assert(reworkd_mem_unpack_bytes(b) == 1u);
        assert(s->vco_wave_mask == 0x07u);
        assert(ctx.wave_mask == 0xAAu);
    }
    /* mute mask uses bits 4..6 only; bit 7 is VEL_EN. */
    unpack_one(13u, 0xF0u, &s, &ctx);
    assert(s->vco_mute_mask == 0x07u);
    assert((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u);
    assert(s->vco_wave_mask == 0x00u);
}

static void test_unpack_rejects_corruption_without_side_effects(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);
    reworkd_sram_t snap;
    uint8_t good[16];
    uint8_t bad[16];
    uint8_t i;
    uint8_t bit;

    base_buffer(good);
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH;
    s->vco_notes[1] = 61u;
    ctx.wave_mask = 0x5Au;
    ctx.all_notes_off_count = 0u;
    memcpy(&snap, s, sizeof(snap));

    assert(reworkd_mem_unpack_bytes(NULL) == 0u);
    memcpy(bad, good, 16u);
    bad[0] = 0x58u; /* 'X' */
    seal(bad);
    assert(reworkd_mem_unpack_bytes(bad) == 0u);
    memcpy(bad, good, 16u);
    bad[1] = 0x58u; /* 'M','X' */
    seal(bad);
    assert(reworkd_mem_unpack_bytes(bad) == 0u);
    memcpy(bad, good, 16u);
    bad[1] = 0x33u; /* 'M','3' */
    seal(bad);
    assert(reworkd_mem_unpack_bytes(bad) == 0u);
    memcpy(bad, good, 16u);
    bad[0] = 0x6Du; /* lowercase 'm' */
    seal(bad);
    assert(reworkd_mem_unpack_bytes(bad) == 0u);

    /* Every single-bit flip in bytes 0..15 (header, payload, checksum) is rejected. */
    for (i = 0u; i < 16u; ++i) {
        for (bit = 0u; bit < 8u; ++bit) {
            memcpy(bad, good, 16u);
            bad[i] = (uint8_t)(bad[i] ^ (uint8_t)(1u << bit));
            assert(reworkd_mem_unpack_bytes(bad) == 0u);
        }
    }
    assert(memcmp(&snap, s, sizeof(snap)) == 0);
    assert(ctx.wave_mask == 0x5Au);
    assert(ctx.all_notes_off_count == 0u);
    assert(s->vco_notes[1] == 61u);

    /* The good buffer, by contrast, is accepted and DOES mutate. */
    assert(reworkd_mem_unpack_bytes(good) == 1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
}

static void test_unpack_flush_is_selective(void) {
    struct flush_case {
        uint8_t idx;
        uint8_t xor_mask;
        uint8_t expect_flush;
        const char *why;
    };
    static const struct flush_case cases[] = {
        { 2u,  0x01u, 1u, "voice_mode" },
        { 3u,  0x04u, 1u, "chord_type lsb" },
        { 3u,  0x10u, 1u, "chord_type msb" },
        { 3u,  0x20u, 1u, "eg trig multi" },
        { 3u,  0x01u, 0u, "voice cursor bits are not serialised" },
        { 4u,  0x01u, 1u, "arp enable" },
        { 4u,  0x02u, 0u, "arp mode" },
        { 4u,  0x10u, 0u, "arp octaves" },
        { 4u,  0x40u, 0u, "arp latch" },
        { 4u,  0x80u, 0u, "arp tx echo" },
        { 5u,  0x01u, 0u, "arp div" },
        { 5u,  0x80u, 0u, "arp div ignored high bit" },
        { 6u,  0x0Au, 0u, "arp gate" },
        { 7u,  0x0Au, 0u, "seq swing" },
        { 8u,  0x01u, 0u, "lfo wave" },
        { 8u,  0x08u, 0u, "lfo sync" },
        { 8u,  0x40u, 0u, "lfo dual env" },
        { 8u,  0x80u, 0u, "lfo drift enable" },
        { 9u,  0x05u, 0u, "lfo cutoff depth" },
        { 10u, 0x05u, 0u, "lfo amp depth" },
        { 11u, 0x05u, 0u, "drift" },
        { 12u, 0x03u, 0u, "vel cfg" },
        { 13u, 0x01u, 1u, "vco wave mask bit 0" },
        { 13u, 0x08u, 1u, "vco wave override bit" },
        { 13u, 0x10u, 1u, "vco mute bit" },
        { 13u, 0x40u, 1u, "vco mute msb" },
        { 13u, 0x80u, 0u, "velocity enable" },
        { 14u, 0x04u, 1u, "vco octave" },
        { 14u, 0x00u, 0u, "identity (no change at all)" }
    };
    uint32_t i;

    for (i = 0u; i < (uint32_t)(sizeof(cases) / sizeof(cases[0])); ++i) {
        reworkd_sim_ctx_t ctx;
        reworkd_sram_t *s = boot(&ctx);
        uint8_t b[16];
        uint8_t m[16];

        base_buffer(b);
        assert(reworkd_mem_unpack_bytes(b) == 1u); /* live == baseline */
        s->vco_notes[0] = 60u;
        ctx.all_notes_off_count = 0u;

        memcpy(m, b, 16u);
        m[cases[i].idx] = (uint8_t)(m[cases[i].idx] ^ cases[i].xor_mask);
        seal(m);
        assert(reworkd_mem_unpack_bytes(m) == 1u);
        if (ctx.all_notes_off_count != cases[i].expect_flush ||
            s->vco_notes[0] != (cases[i].expect_flush != 0u ? REWORKD_NOTE_NONE : 60u)) {
            fprintf(stderr, "  flush case '%s' (byte %u ^ 0x%02X): flush_count=%u vco0=%u\n", cases[i].why,
                    (unsigned)cases[i].idx, (unsigned)cases[i].xor_mask,
                    (unsigned)ctx.all_notes_off_count, (unsigned)s->vco_notes[0]);
        }
        assert(ctx.all_notes_off_count == cases[i].expect_flush);
        assert(s->vco_notes[0] == (cases[i].expect_flush != 0u ? REWORKD_NOTE_NONE : 60u));
    }
}

/* ------------------------------------------------------------------------- */
/* Pad cycle / eval / format (through the public surface)                    */
/* ------------------------------------------------------------------------- */

static void tap(uint8_t pad) {
    assert(reworkd_sim_touch_ui((uint16_t)(1u << pad)) == 1u);
    assert(reworkd_sim_touch_ui(0x0000u) == 1u);
}

static void test_all_16_pads_full_cycle_labels_leds_and_wrap(void) {
    static const char *const seq0[]  = { "ArPo", "ArP1" };
    static const char *const seq1[]  = { "UP  ", "dn  ", "Ud  ", "ordr", "rnd " };
    static const char *const seq2[]  = { "oc 1", "oc 2", "oc 3", "oc 4" };
    static const char *const seq3[]  = { "d 16", "d16t", "d 32", "d  4", "d  8", "d 8t" };
    static const char *const seq4[]  = { "Ltc0", "Ltc1" };
    static const char *const seq5[]  = { "Gt50", "Gt75", "Gt95", "Gt25" };
    static const char *const seq6[]  = { "S 50", "S 55", "S 60", "S 66", "S 72" };
    static const char *const seq7[]  = { "UnIS", "PLy3", "oct ", "5th ", "Chrd", "CycL", "3Ch " };
    static const char *const seq8[]  = { "MAJ ", "MIn ", "SuS2", "SuS4", "MAJ7", "MIn7", "doM7", "dIM " };
    static const char *const seq9[]  = { "SngL", "MLtI" };
    static const char *const seq10[] = { "trI ", "SAdn", "SAUP", "Sqr ", "S-H " };
    static const char *const seq11[] = { "FrEE", "1- 4", "1- 8", "1-8t", "1-16", "1-32" };
    static const char *const seq12[] = { "Ld 0", "Ld32", "Ld64", "Ld96", "Ld12" };
    static const char *const seq13[] = { "dEn0", "dEn1" };
    static const char *const seq14[] = { "drF0", "drF1", "drF2", "drF3" };
    static const char *const *const seqs[15] = {
        seq0, seq1, seq2, seq3, seq4, seq5, seq6, seq7, seq8, seq9, seq10, seq11, seq12, seq13, seq14
    };
    static const uint8_t counts[15]  = { 2u, 5u, 4u, 6u, 2u, 4u, 5u, 7u, 8u, 2u, 5u, 6u, 5u, 2u, 4u };
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);
    reworkd_sram_t live_snap;
    uint8_t initial[16];
    uint8_t pad;
    uint8_t step;

    /* Menu closed: labels/LEDs evaluate the LIVE engine (packed on the fly). */
    for (pad = 0u; pad < 15u; ++pad) {
        assert(strcmp(reworkd_mk2_format_pad_val(pad), seqs[pad][0]) == 0);
    }
    assert(reworkd_mk2_led_mask() == 0u);
    assert(strcmp(reworkd_mk2_format_pad_val(15u), "----") == 0);
    assert(strcmp(reworkd_mk2_format_pad_val(16u), "----") == 0);
    assert(strcmp(reworkd_mk2_format_pad_val(255u), "----") == 0);
    s->voice_mode = (uint8_t)VB_VOICE_OCTAVE;
    s->arp_cfg |= REWORKD_ARP_CFG_ENABLE;
    s->arp_gate = 95u;
    reworkd_ext_set_drift(s, 60u);
    s->lfo_cfg |= REWORKD_LFO_DRIFT_EN_BIT;
    assert(strcmp(reworkd_mk2_format_pad_val(7u), "oct ") == 0);
    assert(strcmp(reworkd_mk2_format_pad_val(0u), "ArP1") == 0);
    assert(strcmp(reworkd_mk2_format_pad_val(5u), "Gt95") == 0);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF2") == 0);
    assert(reworkd_mk2_led_mask() == (uint16_t)((1u << 7) | (1u << 0) | (1u << 5) | (1u << 14)));

    /* Menu open on defaults: draft drives labels/LEDs; every pad cycles its full ring and wraps. */
    s = boot(&ctx);
    open_menu(&ctx);
    memcpy(initial, s->mk2_draft, 16u);
    memcpy(&live_snap, s, sizeof(live_snap));
    for (pad = 0u; pad < 15u; ++pad) {
        for (step = 0u; step < counts[pad]; ++step) {
            uint16_t led_bit = (uint16_t)(1u << pad);
            uint8_t want_led = (step != 0u) ? 1u : 0u; /* every ring starts at the default state */
            if (strcmp(reworkd_mk2_format_pad_val(pad), seqs[pad][step]) != 0) {
                fprintf(stderr, "  pad %u step %u: got \"%s\" want \"%s\"\n", (unsigned)pad + 1u,
                        (unsigned)step, reworkd_mk2_format_pad_val(pad), seqs[pad][step]);
            }
            assert(strcmp(reworkd_mk2_format_pad_val(pad), seqs[pad][step]) == 0);
            assert(((reworkd_mk2_led_mask() & led_bit) != 0u) == (want_led != 0u));
            tap(pad);
            assert(s->mk2_draft[0] == 0x4Du && s->mk2_draft[1] == 0x32u);
            assert(s->mk2_draft[15] == xor15(s->mk2_draft));
        }
        /* Full ring => back at the start, draft bytes identical to the opening draft. */
        assert(strcmp(reworkd_mk2_format_pad_val(pad), seqs[pad][0]) == 0);
        assert(memcmp(s->mk2_draft, initial, 16u) == 0);
        /* No pad tap ever touches the live engine. */
        assert(memcmp(&live_snap.voice_mode, &s->voice_mode, 0x4Cu - 0x02u) == 0);
    }

    /* Pad 16 (index 15) is inert: "----", no LED, draft untouched. */
    tap(15u);
    assert(strcmp(reworkd_mk2_format_pad_val(15u), "----") == 0);
    assert((reworkd_mk2_led_mask() & 0x8000u) == 0u);
    assert(memcmp(s->mk2_draft, initial, 16u) == 0);

    /* Direct handle_touch wrapper: same machine, explicit prev mask. */
    assert(reworkd_mk2_handle_touch(0x0002u, 0x0000u) == 1u);
    assert(s->mk2_held_pad == 1u);
    assert(reworkd_mk2_handle_touch(0x0000u, 0x0002u) == 1u);
    assert(strcmp(reworkd_mk2_format_pad_val(1u), "dn  ") == 0);
}

static void poke_draft(reworkd_sram_t *s, uint8_t idx, uint8_t val) {
    s->mk2_draft[idx] = val;
    s->mk2_draft[15] = xor15(s->mk2_draft);
}

static void test_pad_eval_boundaries_and_defensive_branches(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);
    uint16_t v;

    open_menu(&ctx);

    /* FIELD idx >= count falls back to index 0 (corrupt draft / foreign import). */
    poke_draft(s, 2u, 9u);                /* voice_mode 9 >= 7 */
    assert(strcmp(reworkd_mk2_format_pad_val(7u), "UnIS") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 7)) == 0u);
    poke_draft(s, 2u, 0u);
    poke_draft(s, 4u, 0x0Eu);             /* arp mode field = 7 >= 5 */
    assert(strcmp(reworkd_mk2_format_pad_val(1u), "UP  ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 1)) == 0u);
    poke_draft(s, 4u, 0x00u);
    poke_draft(s, 5u, 7u);                /* arp div 7 >= 6 => idx 0 ("d  4") which is NOT the default idx 3 */
    assert(strcmp(reworkd_mk2_format_pad_val(3u), "d  4") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 3)) != 0u);
    poke_draft(s, 5u, 3u);
    poke_draft(s, 8u, 0x07u);             /* lfo wave 7 >= 5 */
    assert(strcmp(reworkd_mk2_format_pad_val(10u), "trI ") == 0);
    poke_draft(s, 8u, 0x38u);             /* lfo sync 7 >= 6 */
    assert(strcmp(reworkd_mk2_format_pad_val(11u), "FrEE") == 0);
    poke_draft(s, 8u, 0x00u);

    /* EXACT boundary idx == count (G09-06): also wraps to index 0, never reads past the ring. */
    poke_draft(s, 2u, 7u);                /* voice_mode 7 == count 7 */
    assert(strcmp(reworkd_mk2_format_pad_val(7u), "UnIS") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 7)) == 0u);
    poke_draft(s, 2u, 6u);                /* last legal voice_mode 6 stays "3Ch " and lit */
    assert(strcmp(reworkd_mk2_format_pad_val(7u), "3Ch ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 7)) != 0u);
    poke_draft(s, 2u, 0u);
    poke_draft(s, 4u, 0x0Au);             /* arp mode field = 5 == count 5 */
    assert(strcmp(reworkd_mk2_format_pad_val(1u), "UP  ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 1)) == 0u);
    poke_draft(s, 4u, 0x08u);             /* last legal arp mode 4 */
    assert(strcmp(reworkd_mk2_format_pad_val(1u), "rnd ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 1)) != 0u);
    poke_draft(s, 4u, 0x00u);
    poke_draft(s, 5u, 6u);                /* arp div 6 == count 6 =>idx 0 ("d  4"), lit (default idx is 3) */
    assert(strcmp(reworkd_mk2_format_pad_val(3u), "d  4") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 3)) != 0u);
    poke_draft(s, 5u, 3u);
    poke_draft(s, 8u, 0x05u);             /* lfo wave 5 == count 5 */
    assert(strcmp(reworkd_mk2_format_pad_val(10u), "trI ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 10)) == 0u);
    poke_draft(s, 8u, 0x04u);             /* last legal lfo wave 4 */
    assert(strcmp(reworkd_mk2_format_pad_val(10u), "S-H ") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 10)) != 0u);
    poke_draft(s, 8u, 0x30u);             /* lfo sync 6 == count 6 */
    assert(strcmp(reworkd_mk2_format_pad_val(11u), "FrEE") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 11)) == 0u);
    poke_draft(s, 8u, 0x28u);             /* last legal lfo sync 5 */
    assert(strcmp(reworkd_mk2_format_pad_val(11u), "1-32") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 11)) != 0u);
    poke_draft(s, 8u, 0x00u);

    /* DRIFT: enable bit with depth 0 shows off / LED dark; thresholds 44|45 and 88|89. */
    poke_draft(s, 8u, REWORKD_LFO_DRIFT_EN_BIT);
    poke_draft(s, 11u, 0u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF0") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 14)) == 0u);
    poke_draft(s, 11u, 1u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF1") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 14)) != 0u);
    poke_draft(s, 11u, 44u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF1") == 0);
    poke_draft(s, 11u, 45u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF2") == 0);
    poke_draft(s, 11u, 88u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF2") == 0);
    poke_draft(s, 11u, 89u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF3") == 0);
    poke_draft(s, 11u, 127u);
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF3") == 0);
    poke_draft(s, 8u, 0x00u);             /* depth present but drift disabled => off */
    assert(strcmp(reworkd_mk2_format_pad_val(14u), "drF0") == 0);
    assert((reworkd_mk2_led_mask() & (1u << 14)) == 0u);
    poke_draft(s, 11u, 0u);

    /* PRESET nearest-value mid-points: gate {25,50,75,95} -> 37|38, 62|63, 85|86. */
    for (v = 0u; v < 256u; ++v) {
        const char *want = (v <= 37u) ? "Gt25" : (v <= 62u) ? "Gt50" : (v <= 85u) ? "Gt75" : "Gt95";
        poke_draft(s, 6u, (uint8_t)v);
        assert(strcmp(reworkd_mk2_format_pad_val(5u), want) == 0);
        assert(((reworkd_mk2_led_mask() >> 5) & 1u) == ((v != 50u) ? 1u : 0u));
    }
    poke_draft(s, 6u, 50u);
    /* swing {0,25,51,82,112} -> 12|13, 38|39, 66|67, 97|98. */
    for (v = 0u; v < 256u; ++v) {
        const char *want = (v <= 12u) ? "S 50" : (v <= 38u) ? "S 55" : (v <= 66u) ? "S 60"
                         : (v <= 97u) ? "S 66" : "S 72";
        poke_draft(s, 7u, (uint8_t)v);
        assert(strcmp(reworkd_mk2_format_pad_val(6u), want) == 0);
        assert(((reworkd_mk2_led_mask() >> 6) & 1u) == ((v != 0u) ? 1u : 0u));
    }
    poke_draft(s, 7u, 0u);
    /* lfo cutoff depth {0,32,64,96,127} -> 15|16, 47|48, 79|80, 111|112 (values > 127 stay on Ld12). */
    for (v = 0u; v < 256u; ++v) {
        const char *want = (v <= 16u) ? "Ld 0" : (v <= 48u) ? "Ld32" : (v <= 80u) ? "Ld64"
                         : (v <= 111u) ? "Ld96" : "Ld12";
        poke_draft(s, 9u, (uint8_t)v);
        assert(strcmp(reworkd_mk2_format_pad_val(12u), want) == 0);
        assert(((reworkd_mk2_led_mask() >> 12) & 1u) == ((v != 0u) ? 1u : 0u));
    }
}

/* ------------------------------------------------------------------------- */
/* Slot / hook helpers                                                       */
/* ------------------------------------------------------------------------- */

static void test_slot_helpers_and_hook_guards(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);
    uint8_t slot[256];
    uint8_t src[256];
    uint8_t dst[256];
    uint8_t blk[16];
    uint16_t i;

    /* unpack_slot: NULL => glob defaults + 0; valid => 1 and applies; corrupt => defaults + 0. */
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH;
    assert(reworkd_mem_unpack_slot(NULL) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);
    memset(slot, 0, sizeof(slot));
    base_buffer(blk);
    memcpy(&slot[0xE0u], blk, 16u);
    assert(reworkd_mem_unpack_slot(slot) == 1u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    slot[0xE5u] ^= 0x01u;
    assert(reworkd_mem_unpack_slot(slot) == 0u);
    assert(s->voice_mode == (uint8_t)VB_VOICE_UNISON);

    /* apply_glob_defaults with non-zero reworkd glob bits (0x59: arp, poly3, dual env, drift). */
    ctx.glob_flags = 0x5961u;
    reworkd_mem_apply_glob_defaults();
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
    assert((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u);
    assert((s->lfo_cfg & (REWORKD_LFO_DUAL_ENV_BIT | REWORKD_LFO_DRIFT_EN_BIT)) ==
           (REWORKD_LFO_DUAL_ENV_BIT | REWORKD_LFO_DRIFT_EN_BIT));
    assert(reworkd_ext_get_drift(s) == 32u);
    assert(ctx.wave_mask == 0u);

    /* The same defaults literal arrives in the draft when importing an invalid slot (pad 14 => M6). */
    open_menu(&ctx);
    memset(ctx.ram_patterns[5], 0, 256u);
    ctx.ram_patterns[5][0xE0u] = 'S';
    ctx.ram_patterns[5][0xE1u] = 'E';
    assert(reworkd_sim_button(0u, 1u) == 1u);
    tap(13u);
    assert(reworkd_sim_button(0u, 0u) == 1u);
    assert(strcmp(ctx.last_7seg, "I M6") == 0);
    {
        static const uint8_t lit[16] = {
            0x4Du, 0x32u, 0x01u, 0x00u, 0x01u, 0x03u, 0x32u, 0x00u,
            0xC0u, 0x00u, 0x00u, 0x20u, 0x5Cu, 0x00u, 0x15u, 0xE7u
        };
        assert(memcmp(s->mk2_draft, lit, 16u) == 0);
    }

    /* save hook: only a full 256 B pattern with a valid magic gets its 0xE0..0xEF block rewritten. */
    s = boot(&ctx);
    s->voice_mode = (uint8_t)VB_VOICE_CHORD;
    for (i = 0u; i < 256u; ++i) {
        src[i] = (uint8_t)i;
    }
    memset(dst, 0, sizeof(dst));
    reworkd_c_mem_save_hook(dst, src, 255u);
    assert(memcmp(dst, src, 255u) == 0 && dst[255] == 0u);
    assert(src[0xE0u] == 0xE0u);                         /* not packed: wrong length */
    reworkd_c_mem_save_hook(dst, src, REWORKD_PATTERN_SIZE_BYTES);
    assert(src[0xE0u] == 0x4Du && src[0xE1u] == 0x32u && src[0xE2u] == (uint8_t)VB_VOICE_CHORD);
    assert(memcmp(dst, src, 256u) == 0);
    assert(dst[0xEFu] == xor15(&dst[0xE0u]));
    for (i = 0u; i < 0xE0u; ++i) {
        assert(src[i] == (uint8_t)i);                    /* notes never touched */
    }
    for (i = 0xF0u; i < 256u; ++i) {
        assert(src[i] == (uint8_t)i);                    /* velocity / tail never touched */
    }
    for (i = 0u; i < 256u; ++i) {
        src[i] = (uint8_t)(255u - i);
    }
    s->magic = 0u;
    memset(dst, 0, sizeof(dst));
    reworkd_c_mem_save_hook(dst, src, REWORKD_PATTERN_SIZE_BYTES);
    assert(src[0xE0u] == (uint8_t)(255u - 0xE0u));       /* magic guard: no pack */
    assert(memcmp(dst, src, 256u) == 0);                 /* ... but the copy still happens */
    s->magic = REWORKD_SRAM_MAGIC;
    memset(dst, 0x77, sizeof(dst));
    reworkd_c_mem_save_hook(dst, NULL, REWORKD_PATTERN_SIZE_BYTES); /* NULL src: no crash, dst intact */
    assert(dst[0] == 0x77u && dst[255] == 0x77u);
    reworkd_c_mem_save_hook(NULL, src, REWORKD_PATTERN_SIZE_BYTES); /* NULL dst: still packs src */
    assert(src[0xE0u] == 0x4Du);

    /* load hook: full copy always; unpack only for 256 B and valid magic. */
    memset(slot, 0, sizeof(slot));
    base_buffer(blk);
    memcpy(&slot[0xE0u], blk, 16u);
    memset(dst, 0, sizeof(dst));
    s->voice_mode = (uint8_t)VB_VOICE_FIFTH;
    reworkd_c_mem_load_hook(dst, slot, 255u);
    assert(memcmp(dst, slot, 255u) == 0);
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);    /* wrong length: no unpack */
    s->magic = 0u;
    reworkd_c_mem_load_hook(dst, slot, REWORKD_PATTERN_SIZE_BYTES);
    assert(memcmp(dst, slot, 256u) == 0);
    assert(s->voice_mode == (uint8_t)VB_VOICE_FIFTH);    /* bad magic: no unpack */
    s->magic = REWORKD_SRAM_MAGIC;
    reworkd_c_mem_load_hook(dst, slot, REWORKD_PATTERN_SIZE_BYTES);
    assert(s->voice_mode == (uint8_t)VB_VOICE_POLY3);
}

/* ------------------------------------------------------------------------- */
/* handle_button direct (explicit ui_mode / touch_mask arguments)            */
/* ------------------------------------------------------------------------- */

static void test_handle_button_direct_arguments(void) {
    reworkd_sim_ctx_t ctx;
    reworkd_sram_t *s = boot(&ctx);

    /* ui_mode != 0: never opens, clears the arming trio, passes through (returns 0). */
    s->mk2_flags = (uint8_t)(REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_COMBO | REWORKD_MK2_FUNC_HELD);
    assert(reworkd_mk2_handle_button(7u, 1u, 0x01u, 0u) == 0u);
    assert(s->mk2_flags == 0u);

    /* ui_mode 0, non-FUNC press while FUNC held => COMBO; non-FUNC release is a pure pass. */
    assert(reworkd_mk2_handle_button(7u, 1u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_mk2_handle_button(2u, 1u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_COMBO) != 0u);
    assert(reworkd_mk2_handle_button(2u, 0u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & (REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_COMBO)) ==
           REWORKD_MK2_FUNC_COMBO);

    /* A press of ANOTHER button after a FUNC tap cancels the double-tap arming (G10-07). */
    s = boot(&ctx);
    reworkd_sim_advance_4ms(&ctx, 100u);
    assert(reworkd_mk2_handle_button(7u, 1u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_mk2_handle_button(5u, 1u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);
    assert(reworkd_mk2_handle_button(7u, 1u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    /* A mere RELEASE of another button keeps the arming: the 2nd FUNC press opens the menu. */
    s = boot(&ctx);
    reworkd_sim_advance_4ms(&ctx, 100u);
    assert(reworkd_mk2_handle_button(7u, 1u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x00u, 0u) == 0u);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_mk2_handle_button(5u, 0u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    assert(reworkd_mk2_handle_button(7u, 1u, 0x00u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);

    /* Exit with a finger still down (touch_mask != 0) sets the touch lockout. */
    s = boot(&ctx);
    open_menu(&ctx);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);
    assert(reworkd_mk2_handle_button(2u, 1u, 0x00u, 0x0010u) == 1u);
    assert(reworkd_mk2_is_open() == 0u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u);
    /* ... and without a finger it does not. */
    s = boot(&ctx);
    open_menu(&ctx);
    assert(reworkd_mk2_handle_button(3u, 1u, 0x00u, 0x0000u) == 1u);
    assert((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u);

    /* Real-silicon ui_mode == 0x13 FUNC release with FUNC_HELD == 1 arms; FUNC_HELD == 0 does NOT. */
    s = boot(&ctx);
    reworkd_sim_advance_4ms(&ctx, 100u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x13u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    reworkd_sim_advance_4ms(&ctx, 110u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x00u, 0u) == 1u);
    assert(reworkd_mk2_is_open() == 1u);

    /* Expired at 111 ticks on direct press path. */
    s = boot(&ctx);
    reworkd_sim_advance_4ms(&ctx, 100u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x13u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) != 0u);
    reworkd_sim_advance_4ms(&ctx, 111u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x00u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);

    /* Release in ui_mode == 0x13 with FUNC_HELD == 0 must NOT arm. */
    s = boot(&ctx);
    s->mk2_func_t4ms = ctx.sim_time_4ms;
    assert(reworkd_mk2_handle_button(7u, 0u, 0x13u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);

    /* ui_mode == 0x14 / 0x26 / 0x27 blocks FUNC_HELD and clears arming. */
    {
        static const uint8_t modes[3] = { 0x14u, 0x26u, 0x27u };
        uint8_t m;
        for (m = 0u; m < 3u; ++m) {
            s = boot(&ctx);
            s->mk2_flags = REWORKD_MK2_FUNC_ARMED;
            assert(reworkd_mk2_handle_button(7u, 0x80u, modes[m], 0u) == 0u);
            assert(s->mk2_flags == 0u);
            assert(reworkd_mk2_handle_button(7u, 0u, modes[m], 0u) == 0u);
            assert(s->mk2_flags == 0u);
        }
    }

    /* FUNC held (ui_mode == 0x13) + PLAY (btn 2) + FUNC release must NOT arm. */
    s = boot(&ctx);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x00u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u);
    assert(reworkd_mk2_handle_button(2u, 1u, 0x13u, 0u) == 0u);
    assert((s->mk2_flags & (REWORKD_MK2_FUNC_HELD | REWORKD_MK2_FUNC_ARMED)) == 0u);
    assert(reworkd_mk2_handle_button(7u, 0u, 0x13u, 0u) == 0u);
    assert((s->mk2_flags & REWORKD_MK2_FUNC_ARMED) == 0u);

    /* G11-04: FUNC press (pressed != 0) while ui_mode == 0x13 and FUNC_ARMED|FUNC_HELD inside 110u
     * window must NOT open the menu or update mk2_func_t4ms; it clears arming bits and returns 0. */
    s = boot(&ctx);
    ctx.sim_time_4ms = 40u;
    s->mk2_func_t4ms = 40u;
    s->mk2_flags = (uint8_t)(REWORKD_MK2_FUNC_ARMED | REWORKD_MK2_FUNC_COMBO | REWORKD_MK2_FUNC_HELD);
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x13u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->mk2_flags == 0u);
    assert(s->mk2_func_t4ms == 40u);

    /* G11-04 (FUNC_HELD only, FUNC_ARMED == 0): FUNC press in ui_mode == 0x13 clears HELD & preserves t4ms. */
    s = boot(&ctx);
    ctx.sim_time_4ms = 60u;
    s->mk2_func_t4ms = 60u;
    s->mk2_flags = REWORKD_MK2_FUNC_HELD;
    reworkd_sim_advance_4ms(&ctx, 10u);
    assert(reworkd_mk2_handle_button(7u, 0x80u, 0x13u, 0u) == 0u);
    assert(reworkd_mk2_is_open() == 0u);
    assert(s->mk2_flags == 0u);
    assert(s->mk2_func_t4ms == 60u);
}

int main(void) {
    test_pack_unpack_exact_round_trip();
    test_unpack_sanitization_clamps();
    test_unpack_rejects_corruption_without_side_effects();
    test_unpack_flush_is_selective();
    test_all_16_pads_full_cycle_labels_leds_and_wrap();
    test_pad_eval_boundaries_and_defensive_branches();
    test_slot_helpers_and_hook_guards();
    test_handle_button_direct_arguments();
    if (g_failures != 0) {
        fprintf(stderr, "MK2 L1 unit suite FAILED (%d failures / %u checks)\n", g_failures, (unsigned)g_checks);
        return 1;
    }
    printf("MK2 L1 unit suite PASSED (8/8 suites, %u checks)\n", (unsigned)g_checks);
    return 0;
}
