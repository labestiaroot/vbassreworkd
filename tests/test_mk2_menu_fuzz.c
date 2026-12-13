/*
 * Ola 2B - L2b deterministic fuzz / property suite for the Mk2 Menu Pro state machine.
 *
 * >= 5000 seeded event sequences (xorshift64*, fixed seed) drive the REAL host-sim firmware with
 * arbitrary buttons (0..255, 0x100, 0xFFFFFFFF), touch masks (single, multi, 0xFFFF, repeated), time
 * jumps (incl. 8-bit wrap boundaries), clock ticks, main polls, transport / ui_mode / REC toggles and
 * corrupt / foreign slots in the RAM bank. After EVERY event the invariants below are checked.
 * A second identical run must reproduce the exact same digest (determinism) and coverage counters
 * must prove the deep paths (open, import, undo, play/rec exit, peek, flush, flash save) were hit.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reworkd_host_sim.h"
#include "volca_bass_hal/vb_hal.h"

#define FUZZ_SEQUENCES 5000u
#define FUZZ_MIN_EVENTS 8u
#define FUZZ_EXTRA_EVENTS 33u
#define FUZZ_SEED 0x9E3779B97F4A7C15ull

static int g_failures = 0;
static uint32_t g_checks = 0u;
static uint32_t g_cur_seq = 0u;
static uint32_t g_cur_ev = 0u;
static uint32_t g_cur_kind = 0u;

#define fz_assert(cond)                                                                          \
    do {                                                                                         \
        g_checks += 1u;                                                                          \
        if (!(cond)) {                                                                           \
            if (g_failures < 25) {                                                               \
                fprintf(stderr, "FAIL %s:%d: %s (seq %u event %u kind %u)\n", __FILE__, __LINE__, \
                        #cond, (unsigned)g_cur_seq, (unsigned)g_cur_ev, (unsigned)g_cur_kind);   \
            }                                                                                    \
            g_failures += 1;                                                                     \
        }                                                                                        \
    } while (0)

static uint64_t g_rng = FUZZ_SEED;

static uint32_t rnd(void) {
    uint64_t x = g_rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng = x;
    return (uint32_t)((x * 0x2545F4914F6CDD1Dull) >> 32);
}

static uint32_t rnd_below(uint32_t n) {
    return rnd() % n;
}

static uint8_t xor15(const uint8_t b[16]) {
    uint8_t x = 0u;
    uint8_t i;
    for (i = 0u; i < 15u; ++i) {
        x ^= b[i];
    }
    return x;
}

typedef struct fuzz_cov {
    uint32_t opens;
    uint32_t undo;
    uint32_t live_exit;
    uint32_t rec_exit;
    uint32_t imports;
    uint32_t rld;
    uint32_t inert;
    uint32_t step_on;
    uint32_t step_off;
    uint32_t flushes;
    uint32_t flash_saves;
    uint32_t flash_commits;
    uint32_t peeks;
    uint32_t pad_labels;
    uint32_t pending_seen;
    uint32_t lockouts;
} fuzz_cov_t;

static uint64_t fnv(uint64_t h, const uint8_t *p, uint32_t n) {
    uint32_t i;
    for (i = 0u; i < n; ++i) {
        h ^= p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

static void seed_slot(reworkd_sim_ctx_t *ctx, uint8_t k) {
    uint8_t *p = ctx->ram_patterns[k];
    uint32_t i;
    uint32_t kind;
    for (i = 0u; i < 256u; ++i) {
        p[i] = (uint8_t)rnd();
    }
    kind = rnd_below(4u);
    if (kind == 0u || kind == 3u) {
        p[0xE0u] = 0x4Du;
        p[0xE1u] = 0x32u;
        p[0xEFu] = xor15(&p[0xE0u]);
        if (kind == 3u) {
            p[0xEFu] = (uint8_t)(p[0xEFu] ^ (uint8_t)(1u << rnd_below(8u)));
        }
    } else if (kind == 2u) {
        for (i = 0xE0u; i < 0xF0u; ++i) {
            p[i] = 0u;
        }
        p[0xE0u] = 'S';
        p[0xE1u] = 'E';
    }
}

static void seed_world(reworkd_sim_ctx_t *ctx) {
    reworkd_sram_t *s;
    uint32_t i;
    uint8_t k;

    reworkd_sim_init(ctx, 0u);
    ctx->ui_mode = 0x00u;
    ctx->seq_playing = (uint8_t)(rnd() & 1u);
    ctx->seq_step = (uint8_t)(rnd() & 0x0Fu);
    ctx->active_mem_slot = (uint8_t)(rnd() & 7u);
    ctx->sim_time_4ms = (uint8_t)rnd();
    ctx->sim_ticks_4ms = (uint32_t)(rnd() & 0xFFFFu);
    for (k = 0u; k < 8u; ++k) {
        seed_slot(ctx, k);
    }
    for (i = 0u; i < 256u; ++i) {
        ctx->active_pattern[i] = (uint8_t)rnd();
    }
    for (i = 0xE0u; i < 0xF0u; ++i) {
        ctx->active_pattern[i] = 0u;
    }
    s = reworkd_sim_get_sram();
    s->voice_mode = (uint8_t)rnd_below(7u);
    s->voice_cursor = (uint8_t)(rnd() & 0x3Fu);
    s->arp_cfg = (uint8_t)(rnd() & 0x7Fu);
    s->arp_gate = (uint8_t)(5u + rnd_below(96u));
    s->seq_swing = (uint8_t)rnd_below(128u);
    s->lfo_cfg = (uint8_t)((rnd_below(5u)) | (rnd_below(6u) << 3) | (rnd() & 0xC0u));
    s->lfo_cutoff_depth = (uint8_t)rnd_below(128u);
    s->lfo_amp_depth = (uint8_t)rnd_below(128u);
    reworkd_ext_set_drift(s, (uint8_t)rnd_below(128u));
    s->vel_cfg = (uint8_t)rnd();
    s->vco_wave_mask = (uint8_t)(rnd() & 0x07u);
    s->vco_mute_mask = (uint8_t)(rnd() & 0x07u);
    s->vco_oct_packed = (int8_t)0x15;
}

static uint16_t pick_mask(uint16_t last) {
    uint32_t r = rnd_below(10u);
    if (r == 0u) {
        return 0x0000u;
    }
    if (r <= 4u) {
        return (uint16_t)(1u << rnd_below(16u));
    }
    if (r == 5u) {
        return (uint16_t)rnd();
    }
    if (r == 6u) {
        return 0xFFFFu;
    }
    if (r == 7u) {
        return last;
    }
    if (r == 8u) {
        return (uint16_t)(last | (uint16_t)(1u << rnd_below(16u)));
    }
    return (uint16_t)(last & (uint16_t)rnd());
}

static uint32_t pick_button(void) {
    uint32_t r = rnd_below(100u);
    if (r < 85u) {
        static const uint8_t common[5] = { 0u, 1u, 2u, 3u, 7u };
        return common[rnd_below(5u)];
    }
    if (r < 95u) {
        return rnd_below(256u);
    }
    if (r < 98u) {
        return 0x100u + rnd_below(8u);
    }
    return 0xFFFFFFFFu - rnd_below(4u);
}

static uint8_t pick_advance(void) {
    static const uint8_t special[10] = { 1u, 5u, 15u, 74u, 75u, 110u, 111u, 120u, 200u, 255u };
    if (rnd_below(3u) == 0u) {
        return (uint8_t)rnd();
    }
    return special[rnd_below(10u)];
}

static void check_invariants(reworkd_sim_ctx_t *ctx, const reworkd_sram_t *before, const uint8_t before_pat[256],
                             const uint8_t before_bank[8][256], uint32_t commits_before, uint8_t was_main_poll,
                             fuzz_cov_t *cov, const char prev_disp[5]) {
    reworkd_sram_t *s = reworkd_sim_get_sram();
    static const uint16_t frozen_off[] = { 0x34u, 0x35u, 0x36u, 0x37u, 0x38u, 0x39u, 0x3Au, 0x3Bu,
                                           0x41u, 0x42u, 0x43u, 0x45u, 0x46u };
    const uint8_t *now_raw = (const uint8_t *)s;
    const uint8_t *old_raw = (const uint8_t *)before;
    uint32_t i;
    uint8_t slot_changed = 0u;
    uint8_t pat_e0_changed = 0u;
    uint8_t open;

    /* I1: header magic can never be damaged by any UI event. */
    fz_assert(s->magic == REWORKD_SRAM_MAGIC);
    open = (uint8_t)((s->mk2_flags & REWORKD_MK2_MENU_OPEN) != 0u ? 1u : 0u);
    fz_assert(reworkd_mk2_is_open() == open);

    /* I2: bytes that no menu/UI event may ever touch (ADSRs, mod wheel, CC74/71, step cfg). */
    for (i = 0u; i < (uint32_t)(sizeof(frozen_off) / sizeof(frozen_off[0])); ++i) {
        fz_assert(now_raw[frozen_off[i]] == old_raw[frozen_off[i]]);
    }

    /* I3: staged draft + undo snapshot are always sealed 'M','2' + XOR while the menu is open. */
    if (open != 0u) {
        fz_assert(s->mk2_draft[0] == 0x4Du && s->mk2_draft[1] == 0x32u);
        fz_assert(s->mk2_draft[15] == xor15(s->mk2_draft));
        fz_assert(s->mk2_undo_snap[0] == 0x4Du && s->mk2_undo_snap[1] == 0x32u);
        fz_assert(s->mk2_undo_snap[15] == xor15(s->mk2_undo_snap));
    }

    /* I4: sanitised live fields stay inside their legal ranges whatever the slots contained. */
    fz_assert(s->voice_mode <= (uint8_t)VB_VOICE_MULTI_3CH);
    fz_assert((uint8_t)(s->arp_div & REWORKD_ARP_DIV_MASK) <= (uint8_t)VB_ARP_DIV_1_32);
    fz_assert(s->arp_gate >= 5u && s->arp_gate <= 100u);
    fz_assert(s->seq_swing <= 127u);
    fz_assert((uint8_t)(s->lfo_cfg & REWORKD_LFO_WAVE_MASK) <= 4u);
    fz_assert((uint8_t)((s->lfo_cfg & REWORKD_LFO_SYNC_MASK) >> REWORKD_LFO_SYNC_SHIFT) <= 5u);
    fz_assert(s->lfo_cutoff_depth <= 127u);
    fz_assert(s->lfo_amp_depth <= 127u);
    fz_assert(reworkd_ext_get_drift(s) <= 127u);

    /* I5: flag coherence. Menu closed => no held/pass/combo/dirty/peek leftovers, no held pad. */
    if (open == 0u) {
        fz_assert((s->mk2_flags2 & (REWORKD_MK2_F2_MEM_HELD | REWORKD_MK2_F2_MEM_COMBO |
                                    REWORKD_MK2_F2_FUNC_PASS | REWORKD_MK2_F2_FUNC_MENU_HELD |
                                    REWORKD_MK2_F2_LIVE_DIRTY)) == 0u);
        fz_assert((s->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u);
        fz_assert(s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    }
    fz_assert(s->mk2_held_pad < 16u || s->mk2_held_pad == REWORKD_MK2_PAD_NONE);
    fz_assert(s->mk2_pending_slot < 8u || s->mk2_pending_slot == 0xFFu);
    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_SAVE) != 0u) {
        fz_assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u);
    }
    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {
        cov->pending_seen += 1u;
    }
    /* Liveness: after a main-loop poll with the transport stopped nothing may stay queued. */
    if (was_main_poll != 0u && ctx->seq_playing == 0u) {
        fz_assert((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) == 0u);
    }

    /* I6: pattern notes / velocity tail / other slots are never written; 0xE0..0xEF only on a saving commit. */
    for (i = 0u; i < 256u; ++i) {
        if (i >= 0xE0u && i < 0xF0u) {
            if (ctx->active_pattern[i] != before_pat[i]) {
                pat_e0_changed = 1u;
            }
        } else {
            fz_assert(ctx->active_pattern[i] == before_pat[i]);
        }
    }
    for (i = 0u; i < 8u; ++i) {
        uint32_t j;
        uint8_t this_changed = 0u;
        for (j = 0u; j < 256u; ++j) {
            if (ctx->ram_patterns[i][j] != before_bank[i][j]) {
                this_changed = 1u;
                fz_assert(j >= 0xE0u && j < 0xF0u);
            }
        }
        if (this_changed != 0u) {
            slot_changed = (uint8_t)(slot_changed + 1u);
            fz_assert(ctx->ram_patterns[i][0xE0u] == 0x4Du && ctx->ram_patterns[i][0xE1u] == 0x32u);
            fz_assert(ctx->ram_patterns[i][0xEFu] == xor15(&ctx->ram_patterns[i][0xE0u]));
            fz_assert(memcmp(&ctx->ram_patterns[i][0xE0u], &ctx->active_pattern[0xE0u], 16u) == 0);
        }
    }
    fz_assert(slot_changed <= 1u);
    if (pat_e0_changed != 0u || slot_changed != 0u) {
        fz_assert((s->glob_pending & REWORKD_PEND_FLASH_SAVE) != 0u || ctx->flash_commit_count > commits_before);
        fz_assert(ctx->active_pattern[0xE0u] == 0x4Du && ctx->active_pattern[0xE1u] == 0x32u);
        fz_assert(ctx->active_pattern[0xEFu] == xor15(&ctx->active_pattern[0xE0u]));
        cov->flash_saves += 1u;
    }

    /* I7: flash commits come only from a main poll, at most one per poll, and never from the machine. */
    fz_assert(ctx->flash_commit_count >= commits_before);
    fz_assert(ctx->flash_commit_count - commits_before <= 1u);
    if (ctx->flash_commit_count != commits_before) {
        fz_assert(was_main_poll != 0u);
        cov->flash_commits += 1u;
    }
    /* The stock load hook no longer exists in the firmware: nothing may ever count a stock memory load. */
    fz_assert(ctx->mem_load_count == 0u);

    /* I8: display always holds either the initial blank or 4 printable ASCII characters. */
    {
        uint8_t blank = 1u;
        for (i = 0u; i < 4u; ++i) {
            if (ctx->last_7seg[i] != '\0') {
                blank = 0u;
            }
        }
        if (blank == 0u) {
            for (i = 0u; i < 4u; ++i) {
                fz_assert(ctx->last_7seg[i] >= 0x20 && ctx->last_7seg[i] <= 0x7E);
            }
            fz_assert(ctx->last_7seg[4] == '\0');
        }
    }

    /* Coverage counters (display transitions). */
    if (memcmp(prev_disp, ctx->last_7seg, 5u) != 0 || (before->mk2_flags & REWORKD_MK2_MENU_OPEN) != open) {
        const char *d = ctx->last_7seg;
        if (strcmp(d, "Mh2 ") == 0) {
            cov->opens += 1u;
        } else if (strcmp(d, "Undo") == 0) {
            cov->undo += 1u;
        } else if (strcmp(d, "LIVE") == 0) {
            cov->live_exit += 1u;
        } else if (strncmp(d, "S M", 3u) == 0) {
            cov->rec_exit += 1u;
        } else if (strncmp(d, "I M", 3u) == 0) {
            cov->imports += 1u;
        } else if (strcmp(d, "rLd ") == 0) {
            cov->rld += 1u;
        } else if (strcmp(d, "----") == 0) {
            cov->inert += 1u;
        } else if (strcmp(d, "LIon") == 0) {
            cov->step_on += 1u;
        } else if (strcmp(d, "LIoF") == 0) {
            cov->step_off += 1u;
        } else {
            cov->pad_labels += 1u;
        }
    }
    if (ctx->all_notes_off_count != 0u) {
        cov->flushes += 1u;
        ctx->all_notes_off_count = 0u;
    }
    if ((before->mk2_flags & REWORKD_MK2_PAD_PEEKED) == 0u && (s->mk2_flags & REWORKD_MK2_PAD_PEEKED) != 0u) {
        cov->peeks += 1u;
    }
    if ((before->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) == 0u &&
        (s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u) {
        cov->lockouts += 1u;
    }
}

static uint64_t run_fuzz(fuzz_cov_t *cov, uint32_t *events_out) {
    reworkd_sim_ctx_t *ctx = (reworkd_sim_ctx_t *)malloc(sizeof(*ctx));
    uint64_t digest = 0xCBF29CE484222325ull;
    uint32_t seq;
    uint32_t total_events = 0u;

    g_rng = FUZZ_SEED;
    memset(cov, 0, sizeof(*cov));
    if (ctx == NULL) {
        return 0u;
    }
    for (seq = 0u; seq < FUZZ_SEQUENCES; ++seq) {
        uint32_t n_events = FUZZ_MIN_EVENTS + rnd_below(FUZZ_EXTRA_EVENTS);
        uint32_t e;
        uint16_t last_mask = 0u;
        g_cur_seq = seq;
        seed_world(ctx);

        for (e = 0u; e < n_events; ++e) {
            reworkd_sram_t *s = reworkd_sim_get_sram();
            reworkd_sram_t before;
            uint8_t before_pat[256];
            uint8_t before_bank[8][256];
            char prev_disp[5];
            uint32_t commits_before = ctx->flash_commit_count;
            uint8_t was_main_poll = 0u;
            uint32_t kind = rnd_below(108u);

            memcpy(&before, s, sizeof(before));
            memcpy(before_pat, ctx->active_pattern, 256u);
            memcpy(before_bank, ctx->ram_patterns, sizeof(before_bank));
            memcpy(prev_disp, ctx->last_7seg, 5u);
            g_cur_ev = e;
            g_cur_kind = kind;

            if (kind < 12u) { /* double-tap FUNC macro (opens the menu when the window matches) */
                static const uint8_t gaps[6] = { 5u, 15u, 60u, 109u, 110u, 111u };
                uint8_t gap = (rnd_below(3u) == 0u) ? (uint8_t)(1u + rnd_below(140u)) : gaps[rnd_below(6u)];
                uint32_t press_bit = (rnd_below(2u) == 0u) ? 0x80u : 1u;
                reworkd_sim_advance_4ms(ctx, (uint8_t)(rnd_below(2u) == 0u ? 100u : 0u));
                (void)reworkd_sim_button(7u, press_bit);
                (void)reworkd_sim_button(7u, 0u);
                reworkd_sim_advance_4ms(ctx, gap);
                (void)reworkd_sim_button(7u, press_bit);
                (void)reworkd_sim_button(7u, 0u);
            } else if (kind < 36u) { /* arbitrary panel button */
                (void)reworkd_sim_button(pick_button(), rnd_below(4u) == 0u ? rnd() : (rnd() & 1u));
            } else if (kind < 60u) { /* arbitrary touch mask */
                uint16_t m = pick_mask(last_mask);
                (void)reworkd_sim_touch_ui(m);
                last_mask = m;
            } else if (kind < 70u) { /* time jump */
                reworkd_sim_advance_4ms(ctx, pick_advance());
            } else if (kind < 82u) { /* main loop poll */
                was_main_poll = 1u;
                reworkd_sim_main_poll();
            } else if (kind < 90u) { /* clock tick with a (possibly short-pattern) step counter */
                static const uint8_t steps[6] = { 0u, 1u, 3u, 5u, 15u, 0x1Fu };
                ctx->seq_step = (rnd_below(2u) == 0u) ? steps[rnd_below(6u)] : (uint8_t)rnd();
                if (rnd_below(4u) == 0u) {
                    reworkd_sim_clock_tick();
                } else {
                    reworkd_mk2_on_clock_tick();
                }
            } else if (kind < 94u) { /* transport toggle */
                ctx->seq_playing = (uint8_t)(ctx->seq_playing == 0u ? 1u : 0u);
            } else if (kind < 96u) { /* ui_mode change */
                static const uint8_t modes[3] = { 0x00u, 0x05u, 0x27u };
                ctx->ui_mode = modes[rnd_below(3u)];
            } else if (kind < 98u) { /* REC arm toggle */
                ctx->seq_rec_armed = (uint8_t)(ctx->seq_rec_armed == 0u ? 1u : 0u);
            } else if (kind >= 100u) { /* HOLD MEMORY + pad (1..16) then release MEMORY: imports / disabled combo / rLd */
                uint8_t pad = (uint8_t)rnd_below(16u);
                (void)reworkd_sim_button(0u, 1u);
                if (rnd_below(5u) != 0u) {
                    (void)reworkd_sim_touch_ui((uint16_t)(1u << pad));
                    (void)reworkd_sim_touch_ui(0x0000u);
                }
                (void)reworkd_sim_button(0u, 0u);
            } else { /* long idle: crosses the 94 x 16 ms Live Apply window and the 8-bit counters */
                reworkd_sim_advance_4ms(ctx, 255u);
                reworkd_sim_advance_4ms(ctx, 255u);
                reworkd_sim_advance_4ms(ctx, 255u);
                reworkd_sim_advance_4ms(ctx, 255u);
            }

            check_invariants(ctx, &before, before_pat, (const uint8_t (*)[256])before_bank, commits_before,
                             was_main_poll, cov, prev_disp);

            digest = fnv(digest, (const uint8_t *)reworkd_sim_get_sram(), (uint32_t)sizeof(reworkd_sram_t));
            digest = fnv(digest, (const uint8_t *)ctx->last_7seg, 5u);
            digest = fnv(digest, (const uint8_t *)&ctx->flash_commit_count, 4u);
            digest = fnv(digest, ctx->active_pattern, 256u);
            total_events += 1u;
        }
    }
    free(ctx);
    *events_out = total_events;
    return digest;
}

int main(void) {
    fuzz_cov_t a;
    fuzz_cov_t b;
    uint32_t ev_a = 0u;
    uint32_t ev_b = 0u;
    uint64_t d_a;
    uint64_t d_b;
    uint32_t failures_first;

    d_a = run_fuzz(&a, &ev_a);
    failures_first = (uint32_t)g_failures;
    d_b = run_fuzz(&b, &ev_b);

    /* Determinism: the second pass replays the exact same universe. */
    g_cur_seq = 0u;
    g_cur_ev = 0u;
    g_cur_kind = 0u;
    fz_assert(d_a == d_b);
    fz_assert(ev_a == ev_b);
    fz_assert(memcmp(&a, &b, sizeof(a)) == 0);
    fz_assert(FUZZ_SEQUENCES >= 5000u);
    fz_assert(ev_a >= FUZZ_SEQUENCES * FUZZ_MIN_EVENTS);

    /* Coverage proof: the fuzz really exercised the deep paths (not just no-ops). */
    fz_assert(a.opens >= 300u);
    fz_assert(a.undo >= 50u);
    fz_assert(a.live_exit >= 50u);
    fz_assert(a.rec_exit >= 50u);
    fz_assert(a.imports >= 50u);
    fz_assert(a.rld >= 20u);
    fz_assert(a.inert >= 20u);
    fz_assert(a.step_on >= 20u);
    fz_assert(a.step_off >= 10u);
    fz_assert(a.flushes >= 20u);
    fz_assert(a.flash_saves >= 20u);
    fz_assert(a.flash_commits >= 10u);
    fz_assert(a.peeks >= 20u);
    fz_assert(a.pad_labels >= 200u);
    fz_assert(a.pending_seen >= 100u);
    fz_assert(a.lockouts >= 20u);

    if (g_failures != 0) {
        fprintf(stderr, "MK2 L2b fuzz suite FAILED (%d failures, first pass %u, %u checks)\n", g_failures,
                (unsigned)failures_first, (unsigned)g_checks);
        return 1;
    }
    printf("MK2 L2b fuzz suite PASSED (%u sequences, %u events, %u checks, digest %016llx, opens=%u undo=%u "
           "live=%u rec=%u imports=%u rld=%u flushes=%u saves=%u commits=%u peeks=%u)\n",
           (unsigned)FUZZ_SEQUENCES, (unsigned)ev_a, (unsigned)g_checks, (unsigned long long)d_a, (unsigned)a.opens,
           (unsigned)a.undo, (unsigned)a.live_exit, (unsigned)a.rec_exit, (unsigned)a.imports, (unsigned)a.rld,
           (unsigned)a.flushes, (unsigned)a.flash_saves, (unsigned)a.flash_commits, (unsigned)a.peeks);
    return 0;
}
