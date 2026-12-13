import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');
const REWORKD_ROOT = path.join(REPO_ROOT, 'firmware', 'reworkd');
const HAL_ROOT = path.join(REPO_ROOT, 'firmware', 'hal');

function resolveCompiler() {
  if (process.env.CC) {
    return { exe: process.env.CC, prefix: [] };
  }
  if (process.env.ZIG_EXE && fs.existsSync(process.env.ZIG_EXE)) {
    return { exe: process.env.ZIG_EXE, prefix: ['cc'] };
  }
  const exeSuffix = process.platform === 'win32' ? '.exe' : '';
  const pathDirs = (process.env.PATH || '').split(path.delimiter).filter(Boolean);
  for (const dir of pathDirs) {
    const zigCand = path.join(dir, `zig${exeSuffix}`);
    if (fs.existsSync(zigCand)) return { exe: zigCand, prefix: ['cc'] };
  }
  for (const dir of pathDirs) {
    const gccCand = path.join(dir, `gcc${exeSuffix}`);
    if (fs.existsSync(gccCand)) return { exe: gccCand, prefix: [] };
  }
  throw new Error('Unable to locate zig or gcc compiler.');
}

function listCSources(dirPath) {
  return fs
    .readdirSync(dirPath, { withFileTypes: true })
    .filter((e) => e.isFile() && e.name.endsWith('.c'))
    .map((e) => path.join(dirPath, e.name))
    .sort();
}

function runCc(compiler, args) {
  return execFileSync(compiler.exe, [...compiler.prefix, ...args], {
    encoding: 'utf8',
    stdio: 'pipe',
    timeout: 20000
  });
}

function runSuiteBin(binPath) {
  try {
    const out = execFileSync(binPath, [], {
      encoding: 'utf8',
      stdio: 'pipe',
      timeout: 15000
    });
    return { ok: true, out };
  } catch (err) {
    return {
      ok: false,
      out: `${err.stdout || ''}\n${err.stderr || ''}`.trim()
    };
  }
}

function m(id, group, file, desc, find, replace) {
  return { id, group, file, desc, find, replace };
}

const EQUIVALENT_MUTANTS = [
  {
    id: 'G05-10',
    group: 'G05 FUNC',
    file: 'reworkd_mk2_menu.c',
    reason: 'mk2_pending_slot is always 0xFF when Undo executes inside an open menu session'
  },
  {
    id: 'G09-09',
    group: 'G09 Peek/cycle',
    file: 'reworkd_mk2_menu.c',
    reason: 'pads[15] is MK2_KIND_RESERVED and xor15 reseal is idempotent on sealed draft'
  }
];

const MUTANTS = [
  // G01: Debounce Live Apply
  m('G01-01', 'G01', 'reworkd_mk2_menu.c', 'Debounce 94 -> 93 ticks',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= REWORKD_MK2_LIVE_DELAY_16MS)',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= 93u)'),
  m('G01-02', 'G01', 'reworkd_mk2_menu.c', 'Debounce 94 -> 95 ticks',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= REWORKD_MK2_LIVE_DELAY_16MS)',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= 95u)'),
  m('G01-03', 'G01', 'reworkd_mk2_menu.c', 'Debounce >= -> >',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) >= REWORKD_MK2_LIVE_DELAY_16MS)',
    '(uint8_t)(reworkd_plat_now_16ms() - s->mk2_live_t16ms) > REWORKD_MK2_LIVE_DELAY_16MS)'),
  m('G01-04', 'G01', 'reworkd_mk2_menu.c', 'mark_live_dirty omits clearing PEND_BAR_APPLY',
    's->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |',
    's->mk2_flags2 = (uint8_t)(s->mk2_flags2 |'),
  m('G01-05', 'G01', 'reworkd_mk2_menu.c', 'mark_live_dirty omits updating mk2_live_t16ms',
    '        s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |\n                                  REWORKD_MK2_F2_LIVE_DIRTY);\n        s->mk2_live_t16ms = reworkd_plat_now_16ms();',
    '        s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |\n                                  REWORKD_MK2_F2_LIVE_DIRTY);'),
  m('G01-06', 'G01', 'reworkd_mk2_menu.c', 'mark_live_dirty does not restart mk2_live_t16ms if LIVE_DIRTY set',
    '    if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u) {\n        s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |\n                                  REWORKD_MK2_F2_LIVE_DIRTY);\n        s->mk2_live_t16ms = reworkd_plat_now_16ms();\n    }',
    '    if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u) {\n        if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_DIRTY) == 0u) {\n            s->mk2_live_t16ms = reworkd_plat_now_16ms();\n        }\n        s->mk2_flags2 = (uint8_t)((s->mk2_flags2 & (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_APPLY)) |\n                                  REWORKD_MK2_F2_LIVE_DIRTY);\n    }'),
  m('G01-07', 'G01', 'reworkd_mk2_menu.c', 'STEP MODE OFF omits clearing LIVE_DIRTY',
    '            if (on == 0u) {\n                s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_LIVE_DIRTY);\n            }',
    '            /* omitted clearing LIVE_DIRTY on STEP MODE off */'),
  m('G01-08', 'G01', 'reworkd_mk2_menu.c', 'menu_tick queues PEND_BAR_APPLY even when LIVE_APPLY == 0',
    '            if ((s->mk2_flags2 & REWORKD_MK2_F2_LIVE_APPLY) != 0u) {\n                s->mk2_flags2 |= REWORKD_MK2_F2_PEND_BAR_APPLY;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n            }',
    '            {\n                s->mk2_flags2 |= REWORKD_MK2_F2_PEND_BAR_APPLY;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n            }'),
  m('G01-09', 'G01', 'reworkd_mk2_menu.c', 'Import omits mark_live_dirty',
    '                    reworkd_mk2_load_draft_from_slot(s, imp_slot);\n                    reworkd_mk2_mark_live_dirty(s);',
    '                    reworkd_mk2_load_draft_from_slot(s, imp_slot);'),

  // G02: Bar-end
  m('G02-01', 'G02', 'reworkd_mk2_menu.c', 'on_clock_tick: cur_step < prev_step -> <=',
    '(s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step)) {',
    '(s->mk2_prev_step != 0xFFu && cur_step <= s->mk2_prev_step)) {'),
  m('G02-02', 'G02', 'reworkd_mk2_menu.c', 'on_clock_tick: cur_step < prev_step -> >',
    '(s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step)) {',
    '(s->mk2_prev_step != 0xFFu && cur_step > s->mk2_prev_step)) {'),
  m('G02-03', 'G02', 'reworkd_mk2_menu.c', 'on_clock_tick: remove is_playing() == 0u',
    '        if (reworkd_plat_is_playing() == 0u ||\n            (s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step)) {',
    '        if (s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step) {'),
  m('G02-04', 'G02', 'reworkd_mk2_menu.c', 'menu_tick: remove is_playing() == 0u',
    '    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u &&\n        reworkd_plat_is_playing() == 0u) {\n        reworkd_mk2_commit_draft(s);\n    }',
    '    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n        reworkd_mk2_commit_draft(s);\n    }'),
  m('G02-05', 'G02', 'reworkd_mk2_menu.c', 'menu_tick: omit stopped fallback',
    '    if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u &&\n        reworkd_plat_is_playing() == 0u) {\n        reworkd_mk2_commit_draft(s);\n    }',
    '    /* omitted menu_tick stop fallback */'),
  m('G02-06', 'G02', 'reworkd_mk2_menu.c', 'on_clock_tick: omit updating mk2_prev_step',
    '    s->mk2_prev_step = cur_step;\n}\n\nREWORKD_MK2_SEC void reworkd_mk2_menu_tick',
    '    (void)cur_step;\n}\n\nREWORKD_MK2_SEC void reworkd_mk2_menu_tick'),
  m('G02-07', 'G02', 'reworkd_mk2_menu.c', 'on_clock_tick: omit mk2_prev_step != 0xFF guard',
    '(s->mk2_prev_step != 0xFFu && cur_step < s->mk2_prev_step)) {',
    '(cur_step < s->mk2_prev_step)) {'),
  m('G02-08', 'G02', 'reworkd_mk2_menu.c', 'menu_tick: omit mk2_prev_step update when queueing PEND_BAR_APPLY',
    '                s->mk2_flags2 |= REWORKD_MK2_F2_PEND_BAR_APPLY;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();',
    '                s->mk2_flags2 |= REWORKD_MK2_F2_PEND_BAR_APPLY;'),
  m('G02-09', 'G02', 'reworkd_mk2_menu.c', 'PLAY/REC: omit mk2_prev_step update when exiting while playing',
    '            } else {\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n            }',
    '            }'),

  // G03: Reopen with pending commit
  m('G03-01', 'G03', 'reworkd_mk2_menu.c', 'Reopen: remove commit_draft before snapshot',
    '                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }',
    '                /* omitted commit_draft on reopen */'),
  m('G03-02', 'G03', 'reworkd_mk2_menu.c', 'Reopen: invert snapshot+copy_raw before commit_draft',
    '                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;\n                s->mk2_pending_slot = 0xFFu;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n                reworkd_mem_pack_bytes(s->mk2_undo_snap);\n                reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);',
    '                reworkd_mem_pack_bytes(s->mk2_undo_snap);\n                reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);\n                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;\n                s->mk2_pending_slot = 0xFFu;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();'),
  m('G03-03', 'G03', 'reworkd_mk2_menu.c', 'Reopen: pack undo_snap before commit_draft',
    '                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;\n                s->mk2_pending_slot = 0xFFu;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n                reworkd_mem_pack_bytes(s->mk2_undo_snap);\n                reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);',
    '                reworkd_mem_pack_bytes(s->mk2_undo_snap);\n                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;\n                s->mk2_pending_slot = 0xFFu;\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n                reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);'),
  m('G03-04', 'G03', 'reworkd_mk2_menu.c', 'Reopen: clear PEND_BAR_SAVE before commit_draft',
    '                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }',
    '                s->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_PEND_BAR_SAVE);\n                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }'),
  m('G03-05', 'G03', 'reworkd_mk2_menu.c', 'Reopen: reset mk2_pending_slot=0xFF before commit_draft',
    '                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;\n                s->mk2_pending_slot = 0xFFu;',
    '                s->mk2_pending_slot = 0xFFu;\n                if ((s->mk2_flags2 & REWORKD_MK2_F2_PEND_BAR_APPLY) != 0u) {\n                    reworkd_mk2_commit_draft(s);\n                }\n                s->mk2_flags = (uint8_t)(REWORKD_MK2_MENU_OPEN | REWORKD_MK2_SWALLOW_FUNC_REL);\n                s->mk2_flags2 &= REWORKD_MK2_F2_LIVE_APPLY;\n                s->mk2_held_pad = REWORKD_MK2_PAD_NONE;\n                s->mk2_hold_t4ms = now;'),

  // G04: MEMORY
  m('G04-01', 'G04', 'reworkd_mk2_menu.c', 'HOLD MEMORY + Pad1..8 mutates draft',
    '                if (k < 8u) {\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {',
    '                if (k < 8u) {\n                    reworkd_mk2_load_draft_from_slot(s, k);\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {'),
  m('G04-02', 'G04', 'reworkd_mk2_menu.c', 'HOLD MEMORY + Pad1..8 omits MEM_COMBO',
    '                s->mk2_flags2 |= REWORKD_MK2_F2_MEM_COMBO;\n                if (k < 8u) {\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {',
    '                if (k < 8u) {\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {\n                    s->mk2_flags2 |= REWORKD_MK2_F2_MEM_COMBO;'),
  m('G04-03', 'G04', 'reworkd_mk2_menu.c', 'HOLD MEMORY + Pad: k < 8u -> k <= 8u',
    '                if (k < 8u) {\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {',
    '                if (k <= 8u) {\n                    reworkd_mk2_show_pad(15u, 0u);\n                } else {'),
  m('G04-04', 'G04', 'reworkd_mk2_menu.c', 'rLd loads from active slot instead of mk2_undo_snap',
    '                    reworkd_plat_copy_raw(s->mk2_draft, s->mk2_undo_snap, 16u);',
    '                    reworkd_mk2_load_draft_from_slot(s, reworkd_plat_get_active_mem_slot());'),
  m('G04-05', 'G04', 'reworkd_mk2_menu.c', 'Import: imp_slot = k - 8u -> k - 7u',
    'uint8_t imp_slot = (uint8_t)(k - 8u);',
    'uint8_t imp_slot = (uint8_t)(k - 7u);'),
  m('G04-06', 'G04', 'reworkd_mk2_menu.c', 'Import: imp_slot = k - 8u -> k',
    'uint8_t imp_slot = (uint8_t)(k - 8u);',
    'uint8_t imp_slot = k;'),
  m('G04-07', 'G04', 'reworkd_mk2_menu.c', 'Import: skip magic M2 and XOR check',
    '    if (slot_ptr != NULL &&\n        slot_ptr[0xE0u] == 0x4Du &&\n        slot_ptr[0xE1u] == 0x32u &&\n        reworkd_mem_xor15(slot_ptr + 0xE0u) == slot_ptr[0xEFu]) {',
    '    if (slot_ptr != NULL) {'),
  m('G04-08', 'G04', 'reworkd_mk2_menu.c', 'Import: skip XOR check',
    '    if (slot_ptr != NULL &&\n        slot_ptr[0xE0u] == 0x4Du &&\n        slot_ptr[0xE1u] == 0x32u &&\n        reworkd_mem_xor15(slot_ptr + 0xE0u) == slot_ptr[0xEFu]) {',
    '    if (slot_ptr != NULL &&\n        slot_ptr[0xE0u] == 0x4Du &&\n        slot_ptr[0xE1u] == 0x32u) {'),
  m('G04-09', 'G04', 'reworkd_mk2_menu.c', 'Import: copy 15 bytes instead of 16',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 16u);',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 15u);'),
  m('G04-10', 'G04', 'reworkd_mk2_menu.c', 'Import: copy 17 bytes instead of 16',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 16u);',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 17u);'),
  m('G04-11', 'G04', 'reworkd_mk2_menu.c', 'Import: copy 32 bytes instead of 16',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 16u);',
    'reworkd_plat_copy_raw(s->mk2_draft, slot_ptr + 0xE0u, 32u);'),
  m('G04-12', 'G04', 'reworkd_mk2_menu.c', 'Import: omit MEM_COMBO on HOLD MEMORY + pad',
    '                s->mk2_flags2 |= REWORKD_MK2_F2_MEM_COMBO;\n                if (k < 8u) {',
    '                if (k < 8u) {'),

  // G05: FUNC
  m('G05-01', 'G05', 'reworkd_mk2_menu.c', 'Undo omits unpack(mk2_undo_snap)',
    '                    (void)reworkd_mem_unpack_bytes(s->mk2_undo_snap);',
    '                    /* omitted unpack(mk2_undo_snap) */'),
  m('G05-02', 'G05', 'reworkd_mk2_menu.c', 'Undo omits exiting menu',
    '                    reworkd_mk2_exit_msg(touch_mask, "Undo", REWORKD_MK2_F2_LIVE_APPLY);',
    '                    (void)touch_mask; reworkd_mk2_show("Undo");'),
  m('G05-03', 'G05', 'reworkd_mk2_menu.c', 'Passthrough omits clearing FUNC_PASS',
    's->mk2_flags2 &= (uint8_t)(~(REWORKD_MK2_F2_FUNC_MENU_HELD | REWORKD_MK2_F2_FUNC_PASS));',
    's->mk2_flags2 &= (uint8_t)(~REWORKD_MK2_F2_FUNC_MENU_HELD);'),
  m('G05-04', 'G05', 'reworkd_mk2_menu.c', 'exit_msg omits SWALLOW_FUNC_REL',
    '    s->mk2_flags = (uint8_t)((s->mk2_flags |\n                              ((s->mk2_flags2 & (uint8_t)~(s->mk2_flags2 << 1)) >> 4)) &\n                             REWORKD_MK2_SWALLOW_FUNC_REL);',
    '    s->mk2_flags = 0u;'),
  m('G05-05', 'G05', 'reworkd_mk2_menu.c', 'Passthrough sends stock (7,0) on enter',
    '        if (touch_mask != 0u && (s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) == 0u) {\n            s->mk2_flags2 |= REWORKD_MK2_F2_FUNC_PASS;\n            reworkd_plat_stock_button(7u, 1u);\n        }',
    '        if (touch_mask != 0u && (s->mk2_flags2 & REWORKD_MK2_F2_FUNC_PASS) == 0u) {\n            s->mk2_flags2 |= REWORKD_MK2_F2_FUNC_PASS;\n            reworkd_plat_stock_button(7u, 0u);\n        }'),
  m('G05-05b', 'G05', 'reworkd_mk2_menu.c', 'Passthrough sends stock (7,1) on FUNC release',
    '                    reworkd_plat_stock_button(7u, 0u);',
    '                    reworkd_plat_stock_button(7u, 1u);'),
  m('G05-06', 'G05', 'reworkd_mk2_menu.c', 'Passthrough omits stock_button(7,1)',
    '            reworkd_plat_stock_button(7u, 1u);',
    '            /* omitted stock(7,1) */'),
  m('G05-07', 'G05', 'reworkd_mk2_menu.c', 'Passthrough omits stock_button(7,0)',
    '                    reworkd_plat_stock_button(7u, 0u);',
    '                    /* omitted stock(7,0) */'),
  m('G05-08', 'G05', 'reworkd_mk2_menu.c', 'Passthrough omits arm_panel_leds',
    '                    reworkd_mk2_arm_panel_leds(s);',
    '                    /* omitted arm_panel_leds */'),
  m('G05-09', 'G05', 'reworkd_mk2_menu.c', 'Passthrough omits set_step_leds',
    '                    reworkd_plat_set_step_leds(reworkd_mk2_led_mask());',
    '                    /* omitted set_step_leds */'),

  // G06: PLAY / REC
  m('G06-01', 'G06', 'reworkd_mk2_menu.c', 'REC omits setting PEND_BAR_SAVE',
    '((is_rec != 0u) ? REWORKD_MK2_F2_PEND_BAR_SAVE : 0u));',
    '0u);'),
  m('G06-02', 'G06', 'reworkd_mk2_menu.c', 'REC targets wrong slot ((slot+1)&7)',
    '                s->mk2_pending_slot = slot;',
    '                s->mk2_pending_slot = (uint8_t)((slot + 1u) & 7u);'),
  m('G06-03', 'G06', 'reworkd_mk2_menu.c', 'PLAY/REC while stopped omits immediate commit',
    '            if (reworkd_plat_is_playing() == 0u) {\n                reworkd_mk2_commit_draft(s);\n            } else {\n                s->mk2_prev_step = reworkd_plat_get_seq_step();\n            }',
    '            s->mk2_prev_step = reworkd_plat_get_seq_step();'),
  m('G06-04', 'G06', 'reworkd_mk2_menu.c', 'commit_draft omits request_flash_save',
    '        reworkd_request_flash_save();',
    '        /* omitted request_flash_save */'),
  m('G06-05', 'G06', 'reworkd_mk2_menu.c', 'commit_draft omits resetting mk2_pending_slot = 0xFF',
    '        reworkd_request_flash_save();\n        s->mk2_pending_slot = 0xFFu;',
    '        reworkd_request_flash_save();'),
  m('G06-06', 'G06', 'reworkd_mk2_menu.c', 'PLAY while stopped omits immediate commit',
    '            if (reworkd_plat_is_playing() == 0u) {',
    '            if (is_rec != 0u && reworkd_plat_is_playing() == 0u) {'),

  // G07: Selective flush
  m('G07-01', 'G07', 'reworkd_mk2_menu.c', 'chg != 0u -> chg == 0u',
    '    if (chg != 0u) {',
    '    if (chg == 0u) {'),
  m('G07-02', 'G07', 'reworkd_mk2_menu.c', 'Always flush (if (1))',
    '    if (chg != 0u) {',
    '    (void)chg; if (1) {'),
  m('G07-03', 'G07', 'reworkd_mk2_menu.c', 'Never flush (if (0))',
    '    if (chg != 0u) {',
    '    (void)chg; if (0) {'),
  m('G07-04', 'G07', 'reworkd_mk2_menu.c', 'Exclude voice_mode from chg',
    '    chg = (uint8_t)(s->voice_mode ^ nv);',
    '    chg = 0u;'),
  m('G07-05', 'G07', 'reworkd_mk2_menu.c', 'Exclude vco_oct_packed from chg',
    '    chg |= (uint8_t)((uint8_t)s->vco_oct_packed ^ in16[14]);',
    '    /* excluded vco_oct_packed */'),
  m('G07-06', 'G07', 'reworkd_mk2_menu.c', 'Exclude arp_cfg.enable from chg',
    '    chg |= (uint8_t)((s->arp_cfg ^ in16[4]) & REWORKD_ARP_CFG_ENABLE);',
    '    /* excluded arp enable */'),
  m('G07-07', 'G07', 'reworkd_mk2_menu.c', 'Include arp_gate in chg',
    '    gate = in16[6];\n    s->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);',
    '    gate = in16[6];\n    chg |= (uint8_t)(s->arp_gate ^ gate);\n    s->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);'),

  // G08: unpack_bytes / pack_bytes clamps
  m('G08-01', 'G08', 'reworkd_mk2_menu.c', 'arp_gate min clamp 5u -> 4u',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);',
    's->arp_gate = (gate < 4u) ? 4u : ((gate > 100u) ? 100u : gate);'),
  m('G08-02', 'G08', 'reworkd_mk2_menu.c', 'arp_gate min clamp 5u -> 6u',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);',
    's->arp_gate = (gate < 6u) ? 6u : ((gate > 100u) ? 100u : gate);'),
  m('G08-03', 'G08', 'reworkd_mk2_menu.c', 'arp_gate max clamp 100u -> 99u',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 99u) ? 99u : gate);'),
  m('G08-04', 'G08', 'reworkd_mk2_menu.c', 'arp_gate max clamp 100u -> 101u',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 100u) ? 100u : gate);',
    's->arp_gate = (gate < 5u) ? 5u : ((gate > 101u) ? 101u : gate);'),
  m('G08-05', 'G08', 'reworkd_mk2_menu.c', 'seq_swing unclamped',
    's->seq_swing = reworkd_clamp7_u8(in16[7]);',
    's->seq_swing = in16[7];'),
  m('G08-06', 'G08', 'reworkd_mk2_menu.c', 'clamp7_u8 > 127u -> > 128u',
    'return (v > 127u) ? 127u : v;',
    'return (v > 128u) ? 127u : v;'),
  m('G08-07', 'G08', 'reworkd_mk2_menu.c', 'clamp7_u8 ? 127u -> ? 126u',
    'return (v > 127u) ? 127u : v;',
    'return (v > 127u) ? 126u : v;'),
  m('G08-08', 'G08', 'reworkd_mk2_menu.c', 'voice_mode <= MULTI_3CH -> < MULTI_3CH',
    'nv = (in16[2] <= (uint8_t)VB_VOICE_MULTI_3CH) ? in16[2] : (uint8_t)VB_VOICE_UNISON;',
    'nv = (in16[2] < (uint8_t)VB_VOICE_MULTI_3CH) ? in16[2] : (uint8_t)VB_VOICE_UNISON;'),
  m('G08-09', 'G08', 'reworkd_mk2_menu.c', 'voice_mode unclamped',
    'nv = (in16[2] <= (uint8_t)VB_VOICE_MULTI_3CH) ? in16[2] : (uint8_t)VB_VOICE_UNISON;',
    'nv = in16[2];'),
  m('G08-10', 'G08', 'reworkd_mk2_menu.c', 'arp_div < 6u -> <= 6u',
    '((div < 6u) ? div : (uint8_t)VB_ARP_DIV_1_16));',
    '((div <= 6u) ? div : (uint8_t)VB_ARP_DIV_1_16));'),
  m('G08-11', 'G08', 'reworkd_mk2_menu.c', 'lfo_wave >= 5u -> > 5u',
    'if ((lfo_cfg & REWORKD_LFO_WAVE_MASK) >= 5u) {',
    'if ((lfo_cfg & REWORKD_LFO_WAVE_MASK) > 5u) {'),
  m('G08-12', 'G08', 'reworkd_mk2_menu.c', 'lfo_sync >= 6<<shift -> > 6<<shift',
    'if ((lfo_cfg & REWORKD_LFO_SYNC_MASK) >= (uint8_t)(6u << REWORKD_LFO_SYNC_SHIFT)) {',
    'if ((lfo_cfg & REWORKD_LFO_SYNC_MASK) > (uint8_t)(6u << REWORKD_LFO_SYNC_SHIFT)) {'),
  m('G08-13', 'G08', 'reworkd_mk2_menu.c', 'xor15 skips byte 14',
    '    for (i = 0u; i < 15u; ++i) {',
    '    for (i = 0u; i < 14u; ++i) {'),
  m('G08-14', 'G08', 'reworkd_mk2_menu.c', 'xor15 skips byte 0',
    '    for (i = 0u; i < 15u; ++i) {',
    '    for (i = 1u; i < 15u; ++i) {'),
  m('G08-15', 'G08', 'reworkd_mk2_menu.c', 'unpack_bytes skips magic M check',
    '    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u ||\n        reworkd_mem_xor15(in16) != in16[15]) {',
    '    if (in16 == NULL || in16[1] != 0x32u ||\n        reworkd_mem_xor15(in16) != in16[15]) {'),
  m('G08-16', 'G08', 'reworkd_mk2_menu.c', 'unpack_bytes skips magic 2 check',
    '    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u ||\n        reworkd_mem_xor15(in16) != in16[15]) {',
    '    if (in16 == NULL || in16[0] != 0x4Du ||\n        reworkd_mem_xor15(in16) != in16[15]) {'),
  m('G08-17', 'G08', 'reworkd_mk2_menu.c', 'unpack_bytes skips XOR check',
    '    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u ||\n        reworkd_mem_xor15(in16) != in16[15]) {',
    '    if (in16 == NULL || in16[0] != 0x4Du || in16[1] != 0x32u) {'),
  m('G08-18', 'G08', 'reworkd_mk2_menu.c', 'pack_bytes corrupts magic M',
    "    out16[0]  = 0x4Du; /* 'M' */\n    out16[1]  = 0x32u; /* '2' */\n    out16[2]  = s->voice_mode;",
    "    out16[0]  = 0x4Eu; /* 'N' */\n    out16[1]  = 0x32u; /* '2' */\n    out16[2]  = s->voice_mode;"),
  m('G08-19', 'G08', 'reworkd_mk2_menu.c', 'pack_bytes corrupts magic 2',
    "    out16[0]  = 0x4Du; /* 'M' */\n    out16[1]  = 0x32u; /* '2' */\n    out16[2]  = s->voice_mode;",
    "    out16[0]  = 0x4Du; /* 'M' */\n    out16[1]  = 0x33u; /* '3' */\n    out16[2]  = s->voice_mode;"),
  m('G08-20', 'G08', 'reworkd_mk2_menu.c', 'pack_bytes omits VEL_EN bit',
    '(((s->ext_status & REWORKD_EXT_VEL_EN_BIT) != 0u) ? 0x80u : 0u));',
    '0u);'),
  m('G08-21', 'G08', 'reworkd_mk2_menu.c', 'pack_bytes writes 0 checksum',
    '    out16[14] = (uint8_t)s->vco_oct_packed;\n    out16[15] = reworkd_mem_xor15(out16);',
    '    out16[14] = (uint8_t)s->vco_oct_packed;\n    out16[15] = 0u;'),

  // G09: Peek / cycle
  m('G09-01', 'G09', 'reworkd_mk2_menu.c', 'Peek 75 -> 74 ticks',
    '(uint8_t)(now - s->mk2_hold_t4ms) >= REWORKD_MK2_PEEK_HOLD_4MS) {',
    '(uint8_t)(now - s->mk2_hold_t4ms) >= 74u) {'),
  m('G09-02', 'G09', 'reworkd_mk2_menu.c', 'Peek 75 -> 76 ticks',
    '(uint8_t)(now - s->mk2_hold_t4ms) >= REWORKD_MK2_PEEK_HOLD_4MS) {',
    '(uint8_t)(now - s->mk2_hold_t4ms) >= 76u) {'),
  m('G09-03', 'G09', 'reworkd_mk2_menu.c', 'cycle_pad +1u -> +2u',
    'uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);',
    'uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 2u);'),
  m('G09-04', 'G09', 'reworkd_mk2_menu.c', 'cycle_pad +1u -> -1u',
    'uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);',
    'uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) - 1u);'),
  m('G09-05', 'G09', 'reworkd_mk2_menu.c', 'cycle_pad wrap idx >= count -> idx > count',
    '        uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);\n        if (idx >= count) {',
    '        uint8_t idx = (uint8_t)(((raw[d->off] & d->mask) >> shift) + 1u);\n        if (idx > count) {'),
  m('G09-06', 'G09', 'reworkd_mk2_menu.c', 'pad_eval wrap idx >= count -> idx > count',
    '        idx = (uint8_t)((val & d->mask) >> shift);\n        if (idx >= count) {',
    '        idx = (uint8_t)((val & d->mask) >> shift);\n        if (idx > count) {'),
  m('G09-07', 'G09', 'reworkd_mk2_menu.c', 'Pad 16 marks live dirty (held_pad <= 15u)',
    '            if (s->mk2_held_pad < 15u) {\n                reworkd_mk2_mark_live_dirty(s);\n            }',
    '            if (s->mk2_held_pad <= 15u) {\n                reworkd_mk2_mark_live_dirty(s);\n            }'),
  m('G09-08', 'G09', 'reworkd_mk2_menu.c', 'format_pad_buf pad >= 15u -> >= 16u',
    "    if (pad_0_15 >= 15u) {\n        for (i = 0u; i < 4u; ++i) {\n            out5[i] = '-';",
    "    if (pad_0_15 >= 16u) {\n        for (i = 0u; i < 4u; ++i) {\n            out5[i] = '-';"),
  m('G09-10', 'G09', 'reworkd_mk2_menu.c', 'MK2_KIND_PRESET omits >> 1u',
    'if (val <= (uint8_t)(((uint16_t)p[i] + (uint16_t)p[i + 1u]) >> 1u)) {',
    'if (val <= (uint8_t)((uint16_t)p[i] + (uint16_t)p[i + 1u])) {'),
  m('G09-11', 'G09', 'reworkd_mk2_menu.c', 'DRIFT range 44u -> 43u',
    'idx = (dr <= 44u) ? 1u : ((dr <= 88u) ? 2u : 3u);',
    'idx = (dr <= 43u) ? 1u : ((dr <= 88u) ? 2u : 3u);'),
  m('G09-12', 'G09', 'reworkd_mk2_menu.c', 'DRIFT range 88u -> 89u',
    'idx = (dr <= 44u) ? 1u : ((dr <= 88u) ? 2u : 3u);',
    'idx = (dr <= 44u) ? 1u : ((dr <= 89u) ? 2u : 3u);'),
  m('G09-13', 'G09', 'reworkd_mk2_menu.c', 'DRIFT ignores dr != 0u when DRIFT_EN set',
    'if ((raw[8] & REWORKD_LFO_DRIFT_EN_BIT) != 0u && dr != 0u) {',
    'if ((raw[8] & REWORKD_LFO_DRIFT_EN_BIT) != 0u) {'),

  // G10: Double-tap FUNC
  m('G10-01', 'G10', 'reworkd_mk2_menu.c', 'handle_button: 110 -> 109 ticks',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) ? 1u : 0u;',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= 109u) ? 1u : 0u;'),
  m('G10-02', 'G10', 'reworkd_mk2_menu.c', 'handle_button: 110 -> 111 ticks',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) ? 1u : 0u;',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= 111u) ? 1u : 0u;'),
  m('G10-03', 'G10', 'reworkd_mk2_menu.c', 'handle_button: <= -> <',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) <= REWORKD_MK2_DBL_TAP_4MS) ? 1u : 0u;',
    'uint8_t in_win = ((uint8_t)(now - s->mk2_func_t4ms) < REWORKD_MK2_DBL_TAP_4MS) ? 1u : 0u;'),
  m('G10-04', 'G10', 'reworkd_mk2_menu.c', 'menu_tick ARMED expiry: 110 -> 109 ticks',
    '(uint8_t)(now - s->mk2_func_t4ms) > REWORKD_MK2_DBL_TAP_4MS) {',
    '(uint8_t)(now - s->mk2_func_t4ms) > 109u) {'),
  m('G10-05', 'G10', 'reworkd_mk2_menu.c', 'menu_tick ARMED expiry: 110 -> 111 ticks',
    '(uint8_t)(now - s->mk2_func_t4ms) > REWORKD_MK2_DBL_TAP_4MS) {',
    '(uint8_t)(now - s->mk2_func_t4ms) > 111u) {'),
  m('G10-06', 'G10', 'reworkd_mk2_menu.c', 'menu_tick ARMED expiry: > -> >=',
    '(uint8_t)(now - s->mk2_func_t4ms) > REWORKD_MK2_DBL_TAP_4MS) {',
    '(uint8_t)(now - s->mk2_func_t4ms) >= REWORKD_MK2_DBL_TAP_4MS) {'),
  m('G10-07', 'G10', 'reworkd_mk2_menu.c', 'note_combo omits clearing FUNC_ARMED',
    'static REWORKD_MK2_SEC void reworkd_mk2_note_combo(reworkd_sram_t *s) {\n    if ((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u) {\n        s->mk2_flags |= REWORKD_MK2_FUNC_COMBO;\n    }\n    s->mk2_flags &= (uint8_t)(~REWORKD_MK2_FUNC_ARMED);\n}',
    'static REWORKD_MK2_SEC void reworkd_mk2_note_combo(reworkd_sram_t *s) {\n    if ((s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u) {\n        s->mk2_flags |= REWORKD_MK2_FUNC_COMBO;\n    }\n}'),
  m('G10-08', 'G10', 'reworkd_mk2_menu.c', 'FUNC release ignores FUNC_COMBO when re-arming',
    'if ((fl & REWORKD_MK2_FUNC_COMBO) == 0u && in_win != 0u) {',
    'if (in_win != 0u) {'),

  // G11: Real-Silicon Option A (ui_mode 0x13 release, 110-tick DblTap header, lazy init)
  m('G11-01', 'G11', 'reworkd_mk2_menu.c', 'handle_button drops ui_mode == 0x13u release acceptance',
    '    if (btn_idx != 7u ||\n        (ui_mode != 0x00u &&\n         !(pressed == 0u && ui_mode == 0x13u &&\n           (s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u))) {',
    '    if (ui_mode != 0x00u || btn_idx != 7u) {'),
  m('G11-02', 'G11', 'reworkd_mk2_menu.c', 'handle_button ui_mode == 0x13u -> 0x14u',
    '         !(pressed == 0u && ui_mode == 0x13u &&',
    '         !(pressed == 0u && ui_mode == 0x14u &&'),
  m('G11-03', 'G11', 'reworkd_mk2_menu.c', 'handle_button omits FUNC_HELD check on 0x13u release',
    '         !(pressed == 0u && ui_mode == 0x13u &&\n           (s->mk2_flags & REWORKD_MK2_FUNC_HELD) != 0u))) {',
    '         !(pressed == 0u && ui_mode == 0x13u))) {'),
  m('G11-04', 'G11', 'reworkd_mk2_menu.c', 'handle_button omits pressed == 0u on 0x13u guard',
    '         !(pressed == 0u && ui_mode == 0x13u &&',
    '         !(ui_mode == 0x13u &&'),
  m('G11-05', 'G11', 'reworkd_sram.h', 'REWORKD_MK2_DBL_TAP_4MS 110u -> 109u',
    '#define REWORKD_MK2_DBL_TAP_4MS       110u /* ~440 ms (PSoC 1 3-scan debounce tolerance) */',
    '#define REWORKD_MK2_DBL_TAP_4MS       109u /* ~440 ms (PSoC 1 3-scan debounce tolerance) */'),
  m('G11-06', 'G11', 'reworkd_sram.h', 'REWORKD_MK2_DBL_TAP_4MS 110u -> 111u',
    '#define REWORKD_MK2_DBL_TAP_4MS       110u /* ~440 ms (PSoC 1 3-scan debounce tolerance) */',
    '#define REWORKD_MK2_DBL_TAP_4MS       111u /* ~440 ms (PSoC 1 3-scan debounce tolerance) */'),
  m('G11-07', 'G11', 'reworkd_mk2_menu.c', 'reworkd_ui_on_button_event omits reworkd_init_lazy()',
    '    reworkd_init_lazy();\n    ui_mode = reworkd_plat_get_ui_mode();\n    touch_mask = reworkd_plat_get_touch_shadow();',
    '    /* omitted reworkd_init_lazy() */\n    ui_mode = reworkd_plat_get_ui_mode();\n    touch_mask = reworkd_plat_get_touch_shadow();'),
  m('G11-08', 'G11', 'reworkd_mk2_menu.c', 'reworkd_ui_on_touch_event omits reworkd_init_lazy()',
    '    reworkd_init_lazy();\n    prev_mask = reworkd_plat_get_touch_shadow();',
    '    /* omitted reworkd_init_lazy() */\n    prev_mask = reworkd_plat_get_touch_shadow();'),
  m('G11-09', 'G11', 'reworkd_mk2_menu.c', 'handle_button omits clearing FUNC_HELD on non-FUNC non-0x00 exit',
    '            s->mk2_flags &= (uint8_t)(~(REWORKD_MK2_FUNC_ARMED |\n                                        REWORKD_MK2_FUNC_COMBO |\n                                        REWORKD_MK2_FUNC_HELD));',
    '            s->mk2_flags &= (uint8_t)(~(REWORKD_MK2_FUNC_ARMED |\n                                        REWORKD_MK2_FUNC_COMBO));')
];

function applyMutant(origText, mutant) {
  const parts = origText.split(mutant.find);
  assert.equal(
    parts.length,
    2,
    `Mutant ${mutant.id} (${mutant.file}) find pattern matched ${parts.length - 1} times (expected 1): ${mutant.find}`
  );
  const mutated = parts[0] + mutant.replace + parts[1];
  assert.notEqual(mutated, origText, `Mutant ${mutant.id} produced no change`);
  return mutated;
}

function supportsSanitizers(compiler, tmpDir) {
  const probeC = path.join(tmpDir, 'san_probe.c');
  const probeBin = path.join(tmpDir, `san_probe${process.platform === 'win32' ? '.exe' : ''}`);
  fs.writeFileSync(
    probeC,
    [
      '#if !defined(__SANITIZE_ADDRESS__)',
      '#  if defined(__has_feature)',
      '#    if !__has_feature(address_sanitizer)',
      '#      error "ASan not active"',
      '#    endif',
      '#  else',
      '#    error "ASan not active"',
      '#  endif',
      '#endif',
      'int main(void) { return 0; }'
    ].join('\n') + '\n',
    'utf8'
  );
  try {
    runCc(compiler, ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', probeC, '-o', probeBin]);
    const res = runSuiteBin(probeBin);
    return res.ok;
  } catch {
    return false;
  } finally {
    fs.rmSync(probeC, { force: true });
    fs.rmSync(probeBin, { force: true });
  }
}

function main() {
  assert.equal(MUTANTS.length, 108, `Expected 108 non-equivalent mutants, got ${MUTANTS.length}`);
  const compiler = resolveCompiler();
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'vbassreworkd-mut-'));
  const startTime = Date.now();

  try {
    const rwSrcDir = path.join(tmpDir, 'reworkd', 'src');
    const rwIncDir = path.join(tmpDir, 'reworkd', 'include');
    const halIncDir = path.join(tmpDir, 'hal', 'include');
    const testDir = path.join(tmpDir, 'tests');
    const objDir = path.join(tmpDir, 'obj');
    const mutObjDir = path.join(tmpDir, 'mut_obj');
    const binDir = path.join(tmpDir, 'bin');

    for (const d of [rwSrcDir, rwIncDir, halIncDir, testDir, objDir, mutObjDir, binDir]) {
      fs.mkdirSync(d, { recursive: true });
    }

    fs.cpSync(path.join(REWORKD_ROOT, 'src'), rwSrcDir, { recursive: true });
    fs.cpSync(path.join(REWORKD_ROOT, 'include'), rwIncDir, { recursive: true });
    fs.cpSync(path.join(HAL_ROOT, 'include'), halIncDir, { recursive: true });

    const targetFiles = {
      'reworkd_mk2_menu.c': path.join(rwSrcDir, 'reworkd_mk2_menu.c'),
      'reworkd_sram.h': path.join(rwIncDir, 'reworkd_sram.h')
    };

    const origSources = {};
    for (const [name, filePath] of Object.entries(targetFiles)) {
      const normalized = fs.readFileSync(filePath, 'utf8').replace(/\r\n/g, '\n');
      origSources[name] = normalized;
      fs.writeFileSync(filePath, normalized, 'utf8');
    }

    // Pre-flight check on all 108 mutant patterns
    for (const mut of MUTANTS) {
      applyMutant(origSources[mut.file], mut);
    }

    const useSanitizers = supportsSanitizers(compiler, tmpDir);
    const optFlags = useSanitizers
      ? ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
      : ['-O2'];

    const cflags = [
      '-std=c11',
      '-Wall',
      '-Wextra',
      '-Werror',
      '-pedantic',
      '-Wvla',
      ...optFlags,
      '-DREWORKD_TARGET_HOST=1',
      `-I${rwIncDir}`,
      `-I${halIncDir}`
    ];

    const halSources = [
      ...listCSources(path.join(HAL_ROOT, 'src', 'common')),
      ...listCSources(path.join(HAL_ROOT, 'src', 'host'))
    ];
    const halObjs = [];
    for (const src of halSources) {
      const obj = path.join(objDir, `hal_${path.basename(src, '.c')}.o`);
      runCc(compiler, ['-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic', '-Wvla', ...optFlags, `-I${halIncDir}`, '-c', src, '-o', obj]);
      halObjs.push(obj);
    }

    const coreNames = [
      'reworkd_init_glob.c',
      'reworkd_midi_cc.c',
      'reworkd_voice_arp.c',
      'reworkd_dsp_lfo_eg.c',
      'reworkd_host_sim.c'
    ];
    const coreObjs = [];
    for (const f of coreNames) {
      const obj = path.join(objDir, `${path.basename(f, '.c')}.o`);
      runCc(compiler, [...cflags, '-c', path.join(rwSrcDir, f), '-o', obj]);
      coreObjs.push(obj);
    }

    const exeExt = process.platform === 'win32' ? '.exe' : '';
    const suites = [
      { name: 'unit', file: path.join(__dirname, 'test_mk2_menu_unit.c') },
      { name: 'host', file: path.join(__dirname, 'test_reworkd_host.c') },
      { name: 'fuzz', file: path.join(__dirname, 'test_mk2_menu_fuzz.c') }
    ];
    for (const s of suites) {
      s.obj = path.join(objDir, `suite_${s.name}.o`);
      s.exe = path.join(binDir, `suite_${s.name}${exeExt}`);
      runCc(compiler, [...cflags, '-c', s.file, '-o', s.obj]);
    }

    const mk2Obj = path.join(objDir, 'reworkd_mk2_menu.o');
    runCc(compiler, [...cflags, '-c', targetFiles['reworkd_mk2_menu.c'], '-o', mk2Obj]);

    // Baseline check (must be 3/3 green)
    for (const s of suites) {
      runCc(compiler, [...cflags, s.obj, mk2Obj, ...coreObjs, ...halObjs, '-o', s.exe]);
      const res = runSuiteBin(s.exe);
      assert.equal(res.ok, true, `Baseline suite ${s.name} failed: ${res.out}`);
    }

    let killed = 0;
    const survived = [];
    const compileErrors = [];

    for (const mut of MUTANTS) {
      const targetPath = targetFiles[mut.file];
      const origText = origSources[mut.file];
      const mutText = applyMutant(origText, mut);

      let mutMk2Obj = mk2Obj;
      let mutCoreObjs = coreObjs;
      let mutSuites = suites.map((s) => ({ ...s }));
      let compileFailed = false;

      try {
        fs.writeFileSync(targetPath, mutText, 'utf8');
        if (mut.file === 'reworkd_mk2_menu.c') {
          mutMk2Obj = path.join(mutObjDir, 'reworkd_mk2_menu.o');
          try {
            runCc(compiler, [...cflags, '-c', targetPath, '-o', mutMk2Obj]);
          } catch {
            compileFailed = true;
          }
        } else {
          mutMk2Obj = path.join(mutObjDir, 'reworkd_mk2_menu.o');
          try {
            runCc(compiler, [...cflags, '-c', targetFiles['reworkd_mk2_menu.c'], '-o', mutMk2Obj]);
            mutCoreObjs = [];
            for (const f of coreNames) {
              const mobj = path.join(mutObjDir, `${path.basename(f, '.c')}.o`);
              runCc(compiler, [...cflags, '-c', path.join(rwSrcDir, f), '-o', mobj]);
              mutCoreObjs.push(mobj);
            }
            for (const s of mutSuites) {
              const sobj = path.join(mutObjDir, `suite_${s.name}.o`);
              runCc(compiler, [...cflags, '-c', s.file, '-o', sobj]);
              s.obj = sobj;
            }
          } catch {
            compileFailed = true;
          }
        }
      } finally {
        fs.writeFileSync(targetPath, origText, 'utf8');
      }

      if (compileFailed) {
        compileErrors.push(mut.id);
        continue;
      }

      let killedBy = null;
      for (const s of mutSuites) {
        try {
          runCc(compiler, [...cflags, s.obj, mutMk2Obj, ...mutCoreObjs, ...halObjs, '-o', s.exe]);
        } catch {
          killedBy = `${s.name}:link`;
          break;
        }
        const res = runSuiteBin(s.exe);
        if (!res.ok) {
          killedBy = s.name;
          break;
        }
      }

      if (killedBy) {
        killed += 1;
      } else {
        survived.push(mut.id);
      }
    }

    const elapsedMs = Date.now() - startTime;
    const summary = {
      ok: killed === MUTANTS.length && survived.length === 0 && compileErrors.length === 0,
      sanitizersEnabled: useSanitizers,
      totalNonEquivalent: MUTANTS.length,
      killed,
      survived,
      compileErrors,
      equivalentTracked: EQUIVALENT_MUTANTS.length,
      scorePercent: Number(((100 * killed) / MUTANTS.length).toFixed(2)),
      elapsedMs
    };

    console.log(JSON.stringify(summary, null, 2));
    assert.equal(
      summary.ok,
      true,
      `Mutation gate failed: ${killed}/${MUTANTS.length} killed, survived=${JSON.stringify(survived)}, compileErrors=${JSON.stringify(compileErrors)}`
    );
  } finally {
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
}

main();
