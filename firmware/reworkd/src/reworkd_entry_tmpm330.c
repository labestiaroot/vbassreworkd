#include "reworkd_hooks.h"
#include "volca_bass_hal/vb_hal_flash.h"

/* ------------------------------------------------------------------------- */
/* Stock Firmware Function Pointers (v1.02 Thumb-2 addresses, | 1 for Thumb) */
/* ------------------------------------------------------------------------- */

typedef void     (*fn_v_u32_t)(uint32_t);
typedef void     (*fn_v_u32_u32_t)(uint32_t, uint32_t);
typedef void     (*fn_v_u32_u32_u32_t)(uint32_t, uint32_t, uint32_t);
typedef void     (*fn_v_p_u32_u32_t)(const void *, uint32_t, uint32_t);
typedef uint32_t (*fn_u32_v_t)(void);
typedef uint32_t (*fn_u32_u32_u32_u32_t)(uint32_t, uint32_t, uint32_t);
typedef void     (*fn_v_v_t)(void);
typedef void     (*fn_v_u16_u8_t)(uint16_t, uint8_t);

#define STOCK_FN(addr, type) ((type)((addr) | 1u))

#define STOCK_FUN_00000670   STOCK_FN(0x00000670u, fn_v_u32_u32_t)
#define STOCK_FUN_000009C4   STOCK_FN(0x000009C4u, fn_u32_v_t)
#define STOCK_FUN_00000E2E   STOCK_FN(0x00000E2Eu, fn_v_u32_u32_u32_t)
#define STOCK_FUN_00001054   STOCK_FN(0x00001054u, fn_v_p_u32_u32_t)
#define STOCK_FUN_00001BCC   STOCK_FN(0x00001BCCu, fn_v_u32_t)
#define STOCK_FUN_000024EC   STOCK_FN(0x000024ECu, fn_v_v_t)
#define STOCK_FUN_00002FB4   STOCK_FN(0x00002FB4u, fn_v_v_t)
#define STOCK_FUN_000030E8   STOCK_FN(0x000030E8u, fn_v_v_t)
#define STOCK_FUN_000032D0   STOCK_FN(0x000032D0u, fn_v_v_t)
#define STOCK_FUN_00003F8C   STOCK_FN(0x00003F8Cu, fn_v_v_t)
#define STOCK_FUN_00004314   STOCK_FN(0x00004314u, fn_v_u32_u32_t)
#define STOCK_FUN_000044D8   STOCK_FN(0x000044D8u, fn_v_u32_t)
#define STOCK_FUN_00004728   STOCK_FN(0x00004728u, fn_v_v_t)
#define STOCK_FUN_00004D10   STOCK_FN(0x00004D10u, fn_u32_u32_u32_u32_t)
#define STOCK_FUN_000053F8   STOCK_FN(0x000053F8u, fn_v_u32_t)
#define STOCK_FUN_00005594   STOCK_FN(0x00005594u, fn_v_v_t)
#define STOCK_FUN_00006230   STOCK_FN(0x00006230u, fn_v_v_t)
#define STOCK_FUN_00007080   STOCK_FN(0x00007080u, fn_v_u32_t)
#define STOCK_FUN_00007230   STOCK_FN(0x00007230u, fn_v_v_t)
#define STOCK_FUN_000074A8   STOCK_FN(0x000074A8u, fn_u32_v_t)
#define STOCK_FUN_000074B4   STOCK_FN(0x000074B4u, fn_v_u32_t)
#define STOCK_FUN_00007534   STOCK_FN(0x00007534u, fn_v_u32_t)
#define STOCK_FUN_00007AC8   STOCK_FN(0x00007AC8u, fn_v_u32_u32_t)
#define STOCK_FUN_00007D58   STOCK_FN(0x00007D58u, fn_v_u16_u8_t)

#define REWORKD_TEXT_SEC __attribute__((section(".reworkd.init_glob")))

/* ------------------------------------------------------------------------- */
/* TMPM330 Hardware Platform Bridge Implementation                           */
/* ------------------------------------------------------------------------- */

REWORKD_TEXT_SEC void reworkd_plat_midi_tx_byte(uint8_t byte) {
    STOCK_FUN_00001BCC((uint32_t)byte);
}

REWORKD_TEXT_SEC void reworkd_plat_midi_tx_note_on(uint8_t ch, uint8_t note, uint8_t vel) {
    volatile uint8_t *tx_guard = (volatile uint8_t *)REWORKD_RAM_MIDI_TX_EN_ADDR;
    volatile uint8_t *uart_tx_en = (volatile uint8_t *)(REWORKD_RAM_UART_PARSER_ADDR + 0x26u);
    if (*tx_guard != 0u && *uart_tx_en != 0u) {
        STOCK_FUN_00001BCC((uint32_t)(0x90u | (ch & 0x0Fu)));
        STOCK_FUN_00001BCC((uint32_t)(note & 0x7Fu));
        STOCK_FUN_00001BCC((uint32_t)(vel & 0x7Fu));
    }
}

REWORKD_TEXT_SEC void reworkd_plat_midi_tx_note_off(uint8_t ch, uint8_t note) {
    volatile uint8_t *tx_guard = (volatile uint8_t *)REWORKD_RAM_MIDI_TX_EN_ADDR;
    volatile uint8_t *uart_tx_en = (volatile uint8_t *)(REWORKD_RAM_UART_PARSER_ADDR + 0x26u);
    if (*tx_guard != 0u && *uart_tx_en != 0u) {
        STOCK_FUN_00001BCC((uint32_t)(0x80u | (ch & 0x0Fu)));
        STOCK_FUN_00001BCC((uint32_t)(note & 0x7Fu));
        STOCK_FUN_00001BCC(0u);
    }
}

REWORKD_TEXT_SEC uint8_t reworkd_plat_get_base_channel(void) {
    return (uint8_t)(STOCK_FUN_000009C4() & 0x0Fu);
}

REWORKD_TEXT_SEC uint8_t reworkd_plat_get_touch_octave(void) {
    volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
    return synth[0x85u];
}

REWORKD_TEXT_SEC uint16_t reworkd_plat_glob_read_flags(void) {
    return (uint16_t)STOCK_FUN_000074A8();
}

REWORKD_TEXT_SEC void reworkd_plat_glob_write_flags(uint16_t flags) {
    STOCK_FUN_000074B4((uint32_t)flags);
}

REWORKD_TEXT_SEC void reworkd_plat_flash_commit_all(void) {
    STOCK_FUN_00007534(0u);
}

REWORKD_TEXT_SEC void reworkd_plat_display_7seg4(const char *str4) {
    STOCK_FUN_00001054(str4, 0u, 4u);
}

REWORKD_TEXT_SEC void reworkd_plat_reset_apo(void) {
    STOCK_FUN_00007230();
}

REWORKD_TEXT_SEC void reworkd_plat_all_notes_off(void) {
    STOCK_FUN_00005594();
}

REWORKD_TEXT_SEC void reworkd_plat_set_vco_waves(uint8_t wave_mask_3b) {
    STOCK_FUN_00007080((uint32_t)(wave_mask_3b & 0x07u));
}

REWORKD_TEXT_SEC void reworkd_plat_trigger_vco_note_q8(uint8_t vco_idx, uint16_t note_q8,
                                                       uint8_t mode_flags) {
    volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
    uint8_t saved_group = synth[0x0Fu];

    if (vco_idx < 3u) {
        synth[0x0Fu] = (uint8_t)(saved_group | (uint8_t)(1u << (vco_idx & 0x07u)));
        if (synth[0x64u] != 0u) {
            synth[(uint32_t)vco_idx * 0x14u + 0x22u] &= 0xF0u;
        }
    }
    (void)STOCK_FUN_00004D10((uint32_t)vco_idx, (uint32_t)note_q8, (uint32_t)mode_flags);
    synth[0x0Fu] = saved_group;
}

REWORKD_TEXT_SEC void reworkd_plat_eg_note_on(uint8_t vco_mask, uint8_t velocity) {
    if (velocity == 0u) {
        volatile uint8_t *eg = (volatile uint8_t *)REWORKD_RAM_EG_STATE_ADDR;
        uint8_t mask = (uint8_t)(vco_mask & 0x07u);
        if (eg[0x3Du] != 0u) {
            eg[0x3Du] = (uint8_t)(eg[0x3Du] | mask);
            return;
        }
        {
            uint8_t new_bits = (uint8_t)(mask & (uint8_t)(~eg[0x06u]));
            if (new_bits != 0u) {
                uint8_t i;
                eg[0x06u] = (uint8_t)(eg[0x06u] | new_bits);
                STOCK_FUN_00003F8C();
                for (i = 0u; i < 3u; ++i) {
                    if ((new_bits & (1u << i)) != 0u) {
                        STOCK_FUN_00000E2E(2u, (uint32_t)(8u + i), 1u);
                    }
                }
            }
        }
        return;
    }
    STOCK_FUN_00004314((uint32_t)vco_mask, (uint32_t)velocity);
}

REWORKD_TEXT_SEC void reworkd_plat_eg_note_off(uint8_t vco_mask) {
    volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
    uint8_t i;

    for (i = 0u; i < 3u; ++i) {
        if (((vco_mask & 0x07u) & (1u << i)) != 0u) {
            synth[(uint32_t)i * 0x14u + 0x22u] &= 0xF0u;
        }
    }
    STOCK_FUN_000044D8((uint32_t)vco_mask);
}

REWORKD_TEXT_SEC void reworkd_plat_load_pattern(uint8_t program_idx_0_15) {
    const uint8_t *src;
    volatile uint8_t *dst = (volatile uint8_t *)REWORKD_RAM_ACTIVE_PAT_ADDR;
    uint32_t i;

    if (program_idx_0_15 < 8u) {
        src = (const uint8_t *)(REWORKD_RAM_PATTERN_BANK_ADDR +
                                ((uint32_t)program_idx_0_15 * REWORKD_PATTERN_SIZE_BYTES));
    } else if (program_idx_0_15 < 16u) {
        src = (const uint8_t *)(REWORKD_ROM_FACTORY_PAT_ADDR +
                                ((uint32_t)(program_idx_0_15 - 8u) * REWORKD_PATTERN_SIZE_BYTES));
    } else {
        return;
    }

    for (i = 0u; i < REWORKD_PATTERN_SIZE_BYTES; ++i) {
        dst[i] = src[i];
    }
}

REWORKD_TEXT_SEC void reworkd_plat_set_active_step_mask(uint16_t group_clear_mask, uint16_t group_set_bits) {
    /* Update active_step bitmask across all 3 parts in active pattern (0x20001AB4 + p*0x40 + 0x10) */
    uint8_t p;
    for (p = 0u; p < 3u; ++p) {
        volatile uint16_t *step_ptr = (volatile uint16_t *)(REWORKD_RAM_ACTIVE_PAT_ADDR +
                                                            ((uint32_t)p * 0x40u) + 0x10u);
        uint16_t cur = *step_ptr;
        cur = (uint16_t)((cur & (uint16_t)(~group_clear_mask)) |
                         (group_set_bits & group_clear_mask));
        *step_ptr = cur;
    }
}

REWORKD_TEXT_SEC void reworkd_plat_write_step_vel(uint8_t step_idx, uint8_t vel) {
    vb_pattern_slot_t *slot = (vb_pattern_slot_t *)REWORKD_RAM_ACTIVE_PAT_ADDR;
    (void)vb_flash_pattern_set_step_vel(slot, step_idx, vel);
}

REWORKD_TEXT_SEC uint8_t reworkd_plat_read_step_vel(uint8_t step_idx) {
    const vb_pattern_slot_t *slot = (const vb_pattern_slot_t *)REWORKD_RAM_ACTIVE_PAT_ADDR;
    return vb_flash_pattern_get_step_vel(slot, step_idx);
}

REWORKD_TEXT_SEC void reworkd_plat_set_dsp_cutoff_raw(uint32_t pwm_word) {
    volatile uint32_t *vcf_pwm = (volatile uint32_t *)(REWORKD_RAM_DSP_STATE_ADDR + 0x70u);
    *vcf_pwm = pwm_word;
}

REWORKD_TEXT_SEC void reworkd_plat_set_dsp_vca_mod(int32_t amp_offset) {
    volatile int32_t *vca_mod = (volatile int32_t *)(REWORKD_RAM_DSP_STATE_ADDR + 0x58u);
    if (amp_offset != 0) {
        *vca_mod = (*vca_mod) + amp_offset;
    }
}

REWORKD_TEXT_SEC uint8_t reworkd_plat_is_playing(void) {
    volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
    return (synth[0x64u] != 0u) ? 1u : 0u;
}

REWORKD_TEXT_SEC uint8_t reworkd_plat_is_rec_armed(void) {
    volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
    return (synth[0x60u] != 0u) ? 1u : 0u;
}

REWORKD_TEXT_SEC void reworkd_plat_seq_transport(uint8_t cmd) {
    if (cmd == 1u) {
        STOCK_FUN_00002FB4();
    } else if (cmd == 2u) {
        volatile uint8_t *synth = (volatile uint8_t *)REWORKD_RAM_SYNTH_STATE_ADDR;
        if (synth[0x60u] != 0u) {
            STOCK_FUN_00006230();
        }
    }
}

/* ------------------------------------------------------------------------- */
/* C Helpers Invoked by Naked Thumb-2 Entry Stubs                            */
/* ------------------------------------------------------------------------- */

REWORKD_TEXT_SEC void reworkd_c_glob_ui_dispatch(uint32_t step, uint32_t bit_val) {
    if (step < 8u) {
        STOCK_FUN_00000670(step, bit_val);
    } else {
        reworkd_glob_ext_ui_entry((uint8_t)step, (uint8_t)bit_val);
    }
}

REWORKD_TEXT_SEC void reworkd_c_midi_start_hook(void) {
    STOCK_FUN_000032D0();
    reworkd_arp_reset_on_start();
}

REWORKD_TEXT_SEC void reworkd_c_midi_stop_hook(void) {
    STOCK_FUN_000030E8();
    reworkd_arp_stop();
}

REWORKD_TEXT_SEC void reworkd_c_clock_tick_hook(void) {
    volatile uint8_t *subtick_ptr = (volatile uint8_t *)(REWORKD_RAM_CLOCK_ENGINE_ADDR + 0x0Eu);
    uint8_t prev_sub = *subtick_ptr;
    uint8_t next_sub;

    STOCK_FUN_000024EC();
    next_sub = *subtick_ptr;
    if (prev_sub == 1u || next_sub >= prev_sub) {
        reworkd_arp_ppqn_tick();
        reworkd_lfo2_ppqn_tick();
    }
}

REWORKD_TEXT_SEC void reworkd_c_main_tick_hook(void) {
    STOCK_FUN_00004728();
    reworkd_service_deferred_flash();
}

REWORKD_TEXT_SEC void reworkd_c_touch_hook(uint16_t touch_mask, uint8_t extra) {
    reworkd_sram_t *s = reworkd_sram_ptr();

    if (s->magic == REWORKD_SRAM_MAGIC &&
        ((s->arp_cfg & REWORKD_ARP_CFG_ENABLE) != 0u ||
         (s->voice_mode != (uint8_t)VB_VOICE_UNISON &&
          s->voice_mode != (uint8_t)VB_VOICE_MULTI_3CH))) {
        volatile uint8_t *ui_mode_ptr = (volatile uint8_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x0Fu);
        volatile uint16_t *touch_shadow = (volatile uint16_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x14u);
        uint8_t ui_mode = *ui_mode_ptr;
        uint16_t prev_mask = *touch_shadow;

        if (ui_mode == 0x00u) {
            if ((s->glob_pending & REWORKD_PEND_TOUCH_LOCKOUT) != 0u) {
                s->glob_pending &= (uint8_t)(~(REWORKD_PEND_TOUCH_LOCKOUT | REWORKD_PEND_TOUCH_ACTIVE));
                *touch_shadow = touch_mask;
                return;
            }
            if (touch_mask == prev_mask) {
                return;
            }
            if (reworkd_touch_arp_ingest(touch_mask, prev_mask, ui_mode) != 0u) {
                *touch_shadow = touch_mask;
                STOCK_FUN_000053F8((uint32_t)touch_mask);
                return;
            }
        } else {
            if ((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u) {
                (void)reworkd_touch_arp_ingest(0u, prev_mask, 0x00u);
                s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE);
            }
            if (touch_mask != 0u) {
                s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
            } else {
                s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_LOCKOUT);
            }
        }
    }

    STOCK_FUN_00007D58(touch_mask, extra);
}

REWORKD_TEXT_SEC void reworkd_c_button_hook(uint32_t btn_idx, uint32_t pressed) {
    reworkd_sram_t *s = reworkd_sram_ptr();
    if (s->magic == REWORKD_SRAM_MAGIC) {
        volatile uint16_t *panel_btns = (volatile uint16_t *)(REWORKD_RAM_PANEL_STATE_ADDR + 0xA6u);
        volatile uint8_t *ui_mode_ptr = (volatile uint8_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x0Fu);
        uint16_t btn_mask = *panel_btns;
        uint8_t ui_mode = *ui_mode_ptr;

        /* Combo: HOLD REC (btn3 = 0x08) + TAP PLAY (btn_idx == 2) without FUNC (0x80) in normal mode */
        if (btn_idx == 2u && pressed != 0u &&
            (btn_mask & 0x08u) != 0u && (btn_mask & 0x80u) == 0u &&
            ui_mode == 0x00u) {
            STOCK_FUN_00006230(); /* revert initial REC toggle */
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
            reworkd_arp_toggle_latch_ui();
            return;
        }

        /* BugHunt #1: pressing FUNC (7), MEMORY (0), or STEP MODE (1) releases active touch pads cleanly */
        if (pressed != 0u && (btn_idx == 7u || btn_idx == 0u || btn_idx == 1u)) {
            if ((s->glob_pending & REWORKD_PEND_TOUCH_ACTIVE) != 0u) {
                volatile uint16_t *touch_shadow = (volatile uint16_t *)(REWORKD_RAM_TOUCH_STATE_ADDR + 0x14u);
                uint16_t prev_mask = *touch_shadow;
                (void)reworkd_touch_arp_ingest(0u, prev_mask, 0x00u);
                s->glob_pending &= (uint8_t)(~REWORKD_PEND_TOUCH_ACTIVE);
                s->glob_pending |= REWORKD_PEND_TOUCH_LOCKOUT;
            }
        }
    }

    STOCK_FUN_00007AC8(btn_idx, pressed);

    if (s->magic == REWORKD_SRAM_MAGIC) {
        if (btn_idx == 2u && reworkd_plat_is_playing() == 0u) {
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
            if ((s->arp_div & REWORKD_ARP_LATCHED_HOLD_BIT) != 0u) {
                reworkd_arp_flush();
            }
        } else if (btn_idx == 3u && reworkd_plat_is_rec_armed() == 0u) {
            s->glob_pending &= (uint8_t)(~REWORKD_PEND_ARP_REC_ACTIVE);
            s->arp_dir_oct &= (uint8_t)(~REWORKD_ARP_REC_STEPS_MASK);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Naked Thumb-2 Trampolines + Fixed Jump Table @ 0x0000B800                 */
/* ------------------------------------------------------------------------- */

__attribute__((naked, section(".reworkd.entry")))
void reworkd_entry_table(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "b.w reworkd_stub_glob_ui\n"        /* +0x00: 0x0000B800 (slot 0: FUN_000007c8 @ 0x0868) */
        "b.w reworkd_stub_glob_commit\n"    /* +0x04: 0x0000B804 (slot 1: FUN_000007c8 @ 0x08ba) */
        "b.w reworkd_stub_midi_rx_ext\n"    /* +0x08: 0x0000B808 (slot 2: FUN_00001df8 @ 0x1fe0) */
        "b.w reworkd_stub_midi_start\n"     /* +0x0C: 0x0000B80C (slot 3: FUN_00001df8 @ 0x2248) */
        "b.w reworkd_stub_midi_stop\n"      /* +0x10: 0x0000B810 (slot 4: FUN_00001df8 @ 0x2268) */
        "b.w reworkd_stub_clock_tick\n"     /* +0x14: 0x0000B814 (slot 5: FUN_00002a90 @ 0x2d34) */
        "b.w reworkd_stub_main_tick\n"      /* +0x18: 0x0000B818 (slot 6: FUN_00002a90 @ 0x2e20) */
        "b.w reworkd_stub_cc_dispatch\n"    /* +0x1C: 0x0000B81C (slot 7: FUN_00003ae8 @ 0x3bb6) */
        "b.w reworkd_stub_midi_note_on\n"   /* +0x20: 0x0000B820 (slot 8: FUN_00003bfa @ 0x3bfa) */
        "b.w reworkd_stub_midi_note_off\n"  /* +0x24: 0x0000B824 (slot 9: FUN_00003c18 @ 0x3c18) */
        "b.w reworkd_stub_step_tx\n"        /* +0x28: 0x0000B828 (slot 10: FUN_00004f18 @ 0x51aa) */
        "b.w reworkd_stub_vco_assign\n"     /* +0x2C: 0x0000B82C (slot 11: FUN_00005374 @ 0x53b8) */
        "b.w reworkd_stub_eg_note_on\n"     /* +0x30: 0x0000B830 (slot 12: FUN_00005374 @ 0x53d4) */
        "b.w reworkd_stub_touch_key\n"      /* +0x34: 0x0000B834 (slot 13: FUN_000018d8 @ 0x1a50) */
        "b.w reworkd_stub_dsp_isr_fast\n"   /* +0x38: 0x0000B838 (slot 14: vec_22_a0ea @ 0xa2d8) */
        "b.w reworkd_stub_button\n"         /* +0x3C: 0x0000B83C (slot 15: FUN_00001aa8 @ 0x1aa8) */
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_glob_ui(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_glob_ui_dispatch\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_glob_commit(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_glob_commit_entry\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_midi_rx_ext(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, r4, r5, lr}\n"
        "cmp r5, #0xe0\n"
        "beq 1f\n"
        "ldrb.w r2, [r3, #0x2c]\n"
        "ldrb.w r3, [r3, #0x2d]\n"
        "mov r0, r4\n"
        "mov r1, r5\n"
        "bl reworkd_midi_rx_ext\n"
        "pop {r3, r4, r5, lr}\n"
        "ldr r3, =0x20000410\n"
        "ldr r0, =0x0000207b\n"
        "bx r0\n"
        "1:\n"
        "pop {r3, r4, r5, lr}\n"
        "ldr r3, =0x20000410\n"
        "ldr r0, =0x0000201f\n"
        "bx r0\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_midi_start(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_midi_start_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_midi_stop(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_midi_stop_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_clock_tick(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_clock_tick_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_main_tick(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_main_tick_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_cc_dispatch(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, r4, r5, lr}\n"
        "mov r2, r1\n"
        "mov r1, r5\n"
        "mov r0, r4\n"
        "bl reworkd_midi_cc_dispatch\n"
        "pop {r3, r4, r5, pc}\n"
    );
}

REWORKD_TEXT_SEC uint32_t reworkd_c_midi_note_on_entry(uint8_t rx_ch, uint8_t note, uint8_t vel) {
    uint8_t base_ch = reworkd_plat_get_base_channel();
    reworkd_init_lazy();
    if (reworkd_arp_is_enabled() != 0u && rx_ch == base_ch) {
        reworkd_plat_reset_apo();
        reworkd_arp_note_on(note, vel);
        return 1u;
    }
    return (uint32_t)reworkd_voice_note_on(rx_ch, note, vel);
}

REWORKD_TEXT_SEC uint32_t reworkd_c_midi_note_off_entry(uint8_t rx_ch, uint8_t note) {
    uint8_t base_ch = reworkd_plat_get_base_channel();
    reworkd_init_lazy();
    if (reworkd_arp_is_enabled() != 0u && rx_ch == base_ch) {
        reworkd_arp_note_off(note);
        return 1u;
    }
    return (uint32_t)reworkd_voice_note_off(rx_ch, note);
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_midi_note_on(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r4, r5, r6, lr}\n"
        "mov r4, r0\n"
        "mov r5, r1\n"
        "mov r6, r2\n"
        "bl reworkd_c_midi_note_on_entry\n"
        "cbnz r0, 1f\n"
        "mov r0, r4\n"
        "mov r1, r5\n"
        "mov r2, r6\n"
        "pop {r4, r5, r6, lr}\n"
        "push {r4, r5, r6, lr}\n"
        "mov r4, r0\n"
        "ldr r3, =0x00003bff\n"
        "bx r3\n"
        "1:\n"
        "pop {r4, r5, r6, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_midi_note_off(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, r4, r5, lr}\n"
        "mov r4, r0\n"
        "mov r5, r1\n"
        "bl reworkd_c_midi_note_off_entry\n"
        "cbnz r0, 1f\n"
        "mov r0, r4\n"
        "mov r1, r5\n"
        "pop {r3, r4, r5, lr}\n"
        "push {r3, r4, r5, lr}\n"
        "mov r4, r0\n"
        "ldr r3, =0x00003c1d\n"
        "bx r3\n"
        "1:\n"
        "pop {r3, r4, r5, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_step_tx(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "mov r1, r7\n"
        "bl reworkd_step_tx_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_vco_assign(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_vco_assign_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_eg_note_on(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, r4, r5, lr}\n"
        "mov r4, r0\n"
        "mov r5, r1\n"
        "mov r0, #0\n"
        "bl reworkd_dsp_on_note_on\n"
        "mov r0, r4\n"
        "mov r1, r5\n"
        "pop {r3, r4, r5, lr}\n"
        "ldr r3, =0x00004315\n"
        "bx r3\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_touch_key(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_touch_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_button(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "push {r3, lr}\n"
        "bl reworkd_c_button_hook\n"
        "pop {r3, pc}\n"
    );
}

__attribute__((naked)) REWORKD_TEXT_SEC void reworkd_stub_dsp_isr_fast(void) {
    __asm__ volatile(
        ".syntax unified\n"
        ".thumb\n"
        "adds r0, r0, r4\n"              /* Original stock insn 1 @ 0xA2D8 */
        "push {r1, r3}\n"                /* Save only r1, r3 (8 B, pure leaf) */
        "movw r12, #0x1BB4\n"            /* &g_reworkd_sram lo */
        "movt r12, #0x2000\n"            /* &g_reworkd_sram hi = 0x20001BB4 */
        "ldrh r1, [r12, #0x00]\n"        /* s->magic */
        "movw r3, #0x5257\n"             /* REWORKD_SRAM_MAGIC */
        "cmp r1, r3\n"
        "bne 9f\n"                       /* Uninitialized SRAM -> stock pass-through */
        "ldrb.w r1, [r12, #0x42]\n"      /* s->cutoff_cc74 (0x80 = pot-follow bypass) */
        "ldrb.w r3, [r12, #0x3E]\n"      /* s->lfo_cutoff_depth */
        "tst r1, #0x80\n"
        "beq 1f\n"                       /* CC 74 override active */
        "cbz r3, 9f\n"                   /* Bypass (default): CC74=0x80 && lfo_depth==0 -> instant exit */
        "1:\n"
        "cbz r3, 2f\n"
        "ldrb.w r1, [r12, #0x41]\n"      /* s->mod_wheel */
        "cbz r1, 10f\n"
        "mul r3, r3, r1\n"
        "lsrs r3, r3, #7\n"
        "10:\n"
        "ldrb.w r1, [r12, #0x40]\n"      /* s->lfo_phase_hi (0..255) */
        "subs r1, r1, #128\n"            /* bipolar -128..+127 */
        "mul r1, r1, r3\n"
        "add.w r0, r0, r1, lsl #7\n"
        "ldrb.w r1, [r12, #0x42]\n"      /* reload s->cutoff_cc74 */
        "2:\n"
        "tst r1, #0x80\n"
        "bne 3f\n"
        "and r1, r1, #0x7F\n"
        "subs r1, r1, #64\n"
        "add.w r0, r0, r1, lsl #16\n"
        "3:\n"
        "cmp r0, #0x00010000\n"
        "it lt\n"
        "movlt.w r0, #0x00010000\n"
        "movw r3, #0xFFFF\n"
        "movt r3, #0x00F8\n"
        "cmp r0, r3\n"
        "it gt\n"
        "movgt r0, r3\n"
        "9:\n"
        "pop {r1, r3}\n"
        "str r0, [r2, #0x0]\n"           /* Original stock insn 2 @ 0xA2DA */
        "bx lr\n"
    );
}
