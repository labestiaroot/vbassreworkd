# Mk2 Menu Pro — Spec-to-Test Matrix 1:1 (Ola 2B)

Capas: **L1** unit (`test_mk2_menu_unit.c`) · **L2** integración host-sim (`test_reworkd_host.c`) · **L2b** fuzz determinista (`test_mk2_menu_fuzz.c`, 5000 secuencias) · **L3** binario Thumb-2 real en Unicorn (`test_cortex_m3_unicorn.py`: `T-EMU-09`, `T-EMU-10`).
Abreviaturas L2: `reopen`=`test_mk2_reopen_commits_pending_play_and_rec`, `reopen_touch`=`test_mk2_reopen_without_pending_and_with_active_touch`, `mem`=`test_mk2_memory_pad1_8_disabled_and_rld_from_live`, `import`=`test_mk2_import_pads_9_16_valid_invalid_and_corrupt`, `undo`=`test_mk2_undo_literal_after_live_apply_import_and_step_mode_off`, `debounce`=`test_mk2_live_debounce_restart_and_8bit_wrap`, `timers`=`test_mk2_func_window_and_pad_hold_8bit_timers`, `bar`=`test_mk2_bar_end_short_pattern_wrap_stop_fallback_and_prev_step_ff`, `playrec`=`test_mk2_play_rec_stopped_vs_running_and_func_held_balance`, `holdfunc`=`test_mk2_hold_func_pad_passthrough_and_inverted_combo_order`, `ranges`=`test_mk2_touch_masks_and_button_range`, `magic`=`test_mk2_magic_guard_makes_everything_a_noop`, `outside`=`test_mk2_ui_events_outside_menu_arp_poly_lockout_and_transport`, `flush`=`test_mk2_selective_voice_flush_only_on_structural_change`, `defensive`=`test_mk2_defensive_corrupt_state_guards`, `DEF01`=`test_mk2_defect_func_held_then_play_or_rec_orphans_stock_release`, `real_func`=`test_mk2_real_silicon_func_ui_mode_and_cold_boot`, `legacy1/2`=`test_mk2_menu_and_per_memory_save` / `test_mk2_menu_pro_live_flows`.
Abreviaturas L1: `rt`=pack_unpack_exact_round_trip, `san`=unpack_sanitization_clamps, `rej`=unpack_rejects_corruption, `fl`=unpack_flush_is_selective, `pads`=all_16_pads_full_cycle, `eval`=pad_eval_boundaries, `slot`=slot_helpers_and_hook_guards, `hb`=handle_button_direct_arguments.

| ID | Transición / rama | Test(s) | Capa |
| :-- | :-- | :-- | :-- |
| BTN-01 | release FUNC con SWALLOW | legacy1, reopen, T-EMU-09 | L2, L3 |
| BTN-02 | release FUNC con FUNC_PASS (stock 7,0) | legacy2, holdfunc, T-EMU-09 4a | L2, L3 |
| BTN-03 | FUNC limpio = Undo literal + salir | legacy1/2, undo, reopen_touch, holdfunc, T-EMU-10 `undo_literal_*` | L2, L3 |
| BTN-04 | release FUNC sin press en menú | mem (cola) | L2 |
| BTN-05 | release MEM tras combo | mem, T-EMU-10 `memory_pad1_8_disabled` | L2, L3 |
| BTN-06 | tap MEM → `rLd ` desde snapshot vivo | mem, legacy1/2, T-EMU-10 `rld_from_live_snapshot`, T-EMU-09 Way 1 | L2, L3 |
| BTN-07 | release btn 0 sin MEM_HELD / 1 / 2 / 3 / ≥4 | mem, ranges | L2 |
| BTN-08 | press MEM/FUNC en menú | mem, holdfunc | L2 |
| BTN-09 | STEP MODE on/off (+LIVE_DIRTY, +pend ya encolado) | undo, debounce, legacy2, T-EMU-10 | L2, L3 |
| BTN-10 | PLAY parado / corriendo | playrec, bar, reopen, T-EMU-10 | L2, L3 |
| BTN-11 | REC parado / corriendo | playrec, reopen, legacy1, T-EMU-10 | L2, L3 |
| BTN-12 | btn ≥4 (0..255, 0x100, 0xFFFFFFFF) en menú | ranges, fuzz | L2, L2b |
| BTN-13 | ui_mode≠0 | ranges, hb, legacy1 | L1, L2 |
| BTN-14 | botón no-FUNC fuera de menú, combo con FUNC_HELD | ranges, hb | L1, L2 |
| BTN-15 | reabrir con PEND_BAR_APPLY/SAVE (play/rec × playing/stopped) | reopen, T-EMU-10 `reopen_pending_*` (4) | L2, L3 |
| BTN-16 | abrir con touch activo / `touch_mask≠0` | reopen_touch, hb | L1, L2 |
| BTN-17 | doble tap abre menú (`pressed=0x80`) | legacy1, timers, real_func, T-EMU-09, T-EMU-10 | L1, L2, L3 |
| BTN-18/19 | ventana 110/111 ticks (440 ms), wrap 8 bit, hold largo (>110) | timers, hb, fuzz | L1, L2, L2b |
| BTN-20 | FUNC press (`ui_mode` 0x00→0x13) + release con `ui_mode==0x13` y `FUNC_HELD==1` → `FUNC_ARMED`, Tap #2 abre | real_func, hb, T-EMU-09 | L1, L2, L3 |
| BTN-21 | release FUNC con `ui_mode==0x13` y `FUNC_HELD==0` NO arma | real_func, hb | L1, L2 |
| BTN-22 | FUNC press/release con `ui_mode` 0x14/0x26/0x27 NO arma ni fija `FUNC_HELD` | real_func, hb | L1, L2 |
| BTN-23 | FUNC held (`ui_mode==0x13`) + PLAY (`btn=2`) / Pad (`0x0400`) + FUNC release NO arma | real_func, hb, T-EMU-10 `func_pad_outside_menu_no_arm` | L1, L2, L3 |
| BTN-24 (G11-04) | press FUNC (`0x80`) con `ui_mode==0x13` y `FUNC_ARMED|FUNC_HELD` (o solo `FUNC_HELD`) dentro de `110u`: limpia flags, preserva `mk2_func_t4ms`, NO abre, retorna `0` | real_func, hb | L1, L2 |
| COLD-01/02 | arranque en frío (`magic==0`) inicializa lazy en `sim_button(7,0x80)` y `sim_touch_ui`, manteniendo guardas en `is_open`/`tick`/`mem_hook` | magic, real_func, T-EMU-10 `cold_boot_double_tap_func` | L2, L3 |
| TCH-01/02 | FUNC_PASS, 2º evento con PASS, touch=0 sin PASS | holdfunc, playrec, T-EMU-10 `func_pass_then_rec_*` | L2, L3 |
| TCH-03/04 | single_new: multitouch, 0xFFFF, prev≠0 | ranges, mem, legacy1 | L2, L2b |
| TCH-05 | MEM + pad 1..8 deshabilitado | mem, legacy2, T-EMU-09 Way 2, T-EMU-10 | L2, L3 |
| TCH-06 | MEM + pad 9..16 import | import, mem, T-EMU-10 `import_*` | L2, L3 |
| TCH-07..10 | hold, ciclo, peek, dedo mantenido, orden invertido | legacy1, holdfunc, timers, defensive (`held_pad` corrupto) | L2 |
| TCK-01 | menu_tick magic≠RW | magic | L2 |
| TCK-02 | expiración ARMED (≤110 no, >110 sí; 440 ms) | timers | L2 |
| TCK-03 | peek 74/75, 1 sola vez, >256 ticks, wrap | timers | L2 |
| TCK-04 | debounce 93/94, reinicio, wrap `t16ms`, LIVE_DIRTY sin LIVE_APPLY | debounce, defensive, T-EMU-10 | L2, L3 |
| TCK-05 | parada sin clock ticks | bar | L2 |
| CLK-01..03 | magic, parado, wrap 3→0, prev_step=0xFF, `seq_step&0x0F` | magic, bar | L2 |
| CMT-01..03 | commit sin/con save, slot fallback 0xFF, ctx no enlazado | reopen, bar, magic | L2 |
| PCK/UNP-01..05 | pack/unpack exacto, clamps, rechazos, flush selectivo | rt, san, rej, fl | L1 |
| CYC/EVL-01..04 | ciclo 16 pads, wrap, idx≥count, DRIFT dr==0, umbrales presets | pads, eval | L1 |
| SUP-01..03 | slot inválido/NULL, hooks, eval_buf cerrado, `format_pad_val`, `handle_touch`, eventos fuera de menú | slot, pads, outside, defensive | L1, L2 |
| FUZZ | invariantes tras cada evento (magic, bytes congelados, draft XOR, rangos, flags, escrituras de patrón/flash, liveness) | `test_mk2_menu_fuzz.c` | L2b |
| DEF-MK2-01 | PLAY/REC con FUNC retenido: release huérfano al stock | DEF01, T-EMU-10 `func_held_then_play/rec_no_orphan_release` | L2, L3 (**FALLA a propósito**) |

| W2D-G02-08 | menu_tick re-siembra mk2_prev_step al encolar PEND_BAR_APPLY (wrap 15->1 sin tick; inverso 15->2->3 no commitea) | w2d_g02_08 (	est_mk2_w2d_g02_08_debounce_expiry_reseeds_prev_step) | L2 |
| W2D-G02-09 | PLAY/REC reproduciendo re-siembra mk2_prev_step (15->1 commitea; inverso 15->2->3 no) | w2d_g02_09 (	est_mk2_w2d_g02_09_play_rec_exit_reseeds_prev_step) | L2 |
| W2D-G03-05 | reabrir con REC pendiente guarda en am_patterns[2] (slot capturado), no en el activo 5; pending_slot==0xFF | w2d_g03_05 (	est_mk2_w2d_g03_05_reopen_saves_into_captured_pending_slot) | L2 |
| W2D-G09-06 | pad_eval frontera exacta idx==count (voice 7, arp mode 5, div 6, wave 5, sync 6) => idx 0 + LED; y count-1 legal | eval (	est_pad_eval_boundaries_and_defensive_branches) | L1 |
| W2D-G09-07 | Pad 16 nunca marca LIVE_DIRTY ni retira PEND_BAR_APPLY con STEP MODE on | w2d_g09_07 (	est_mk2_w2d_g09_07_pad16_never_marks_live_dirty) | L2 |
| W2D-G10-07 | otro boton (press) o toque de tecla entre taps de FUNC limpia FUNC_ARMED; 2do FUNC no abre; release de otro boton NO desarma | w2d_g10_07 (	est_mk2_w2d_g10_07_other_input_cancels_func_armed), hb (	est_handle_button_direct_arguments) | L1, L2 |
| W2D-G05-05/05b | passthrough: secuencia EXACTA stock [(7,1),(7,0)] via stock_btn_log (stock_btn_log_n==2) | w2d_g05 (	est_mk2_w2d_g05_passthrough_exact_stock_buttons_and_panel_restore) | L2 |
| W2D-G05-08/09 | release FUNC en passthrough restaura unc_led_blink==1, step_mode_led==LIVE_APPLY, step_leds_mask==led_mask tras ensuciarlos | w2d_g05 (idem) | L2 |

## Mutantes Ola 2D (M-IDs, scratch/mutation-mk2/run_mutants.ps1)
| M-ID | Mutante | Test que lo mata |
| :-- | :-- | :-- |
| M-G02-08 | menu_tick no re-siembra prev_step | w2d_g02_08 |
| M-G02-09 | PLAY/REC no re-siembra prev_step | w2d_g02_09 |
| M-G03-05 | pending_slot=0xFF antes de commit al reabrir | w2d_g03_05 |
| M-G05-05 | stock (7,0) en vez de (7,1) al iniciar passthrough | w2d_g05 |
| M-G05-05b | stock (7,1) en vez de (7,0) al soltar FUNC | w2d_g05 |
| M-G05-08 | no restaura arm_panel_leds | w2d_g05 |
| M-G05-09 | no restaura step LEDs | w2d_g05 |
| M-G09-06 | pad_eval >= -> > | eval (L1) |
| M-G09-07 | Pad 16 <15 -> <=15 | w2d_g09_07 |
| M-G10-07 | note_combo no limpia FUNC_ARMED | w2d_g10_07, hb (L1) |
| M-G11-04 | omite `pressed == 0u &&` en guarda `ui_mode == 0x13u` (`reworkd_mk2_menu.c:698`) | real_func (L2), hb (L1) |
Equivalentes (sin cambio): G05-10, G09-09.
## Ramas defensivas imposibles (única excepción a «sin SIN COBERTURA»)
Cobertura medida de `reworkd_mk2_menu.c`: 518/518 líneas (100.00%), 329/332 ramas tomadas (99.10%).
- `L348` rama 3 (`kind` ∉ {PRESET, DRIFT} en `cycle_pad`): `cycle_pad` retorna antes con `pad>=15` (única pad RESERVED).
- `L413` rama 1 (`slot_ptr==NULL` con `active_pat!=NULL`): ambos punteros salen del mismo contexto de plataforma.
- `L790` rama 2 (`reworkd_touch_arp_ingest()==0` con `ui_mode==0` y arp/poly activo): la precondición del call-site es idéntica a la del ingest.

## Pendiente fuera de `tests/` (para el Orquestador)
`docs/00-inception/SPEC-TO-TEST-MATRIX.md` y `USER-WORKFLOW-MATRIX.md` viven fuera de `tests/`: añadir filas Mk2 (esta matriz), mutantes `M-13..M-16` (reopen pending, MEMORY+1..8, flush selectivo, debounce) y quitar las suites `tests/e2e/panel-*.test.js` inexistentes o crearlas.
