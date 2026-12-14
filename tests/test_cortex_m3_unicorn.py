#!/usr/bin/env python3
"""
ARM Cortex-M3 (Toshiba TMPM330) Binary Emulator Test Suite using Unicorn Engine.

Loads the compiled and patched firmware binary `dist/reworkd/volca_bass_reworkd.bin`
(65,536 B) into an emulated Cortex-M3 (`UC_ARCH_ARM`, `UC_MODE_THUMB | UC_MODE_MCLASS`)
and executes real Thumb-2 machine instructions byte-for-byte across 11 scenarios
(T-EMU-01..T-EMU-11) to verify hooks, 18 trampolines, registers, stack headroom,
SRAM/Flash protection, Live Mk2 Menu, per-memory 0xE0..0xEF, O(1) DSP ISR latency,
and real-silicon post-exit LEDs, 7-segment display, Step Mode, and Flash 0x7534 integrity.
"""

from __future__ import annotations

import argparse
import json
import os
import struct
import sys
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Set, Tuple

from unicorn import (
    UC_ARCH_ARM,
    UC_ERR_WRITE_PROT,
    UC_HOOK_CODE,
    UC_HOOK_MEM_WRITE,
    UC_HOOK_MEM_WRITE_PROT,
    UC_MODE_MCLASS,
    UC_MODE_THUMB,
    UC_PROT_EXEC,
    UC_PROT_READ,
    UC_PROT_WRITE,
    Uc,
    UcError,
)
from unicorn.arm_const import (
    UC_ARM_REG_CPSR,
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_R3,
    UC_ARM_REG_R4,
    UC_ARM_REG_R5,
    UC_ARM_REG_R6,
    UC_ARM_REG_R7,
    UC_ARM_REG_R8,
    UC_ARM_REG_R9,
    UC_ARM_REG_R10,
    UC_ARM_REG_R11,
    UC_ARM_REG_R12,
    UC_ARM_REG_SP,
)

WORKSPACE_ROOT = Path(__file__).resolve().parents[2]
FW_BIN_PATH = WORKSPACE_ROOT / "dist" / "reworkd" / "volca_bass_reworkd.bin"
ELF_PATH = WORKSPACE_ROOT / "build" / "reworkd" / "reworkd.elf"

# Toshiba TMPM330 / Volca Bass Memory Map
FLASH_BASE = 0x00000000
FLASH_SIZE = 0x00010000  # 64 KB (0x0000..0xFFFF)
USER_FLASH_BASE = 0x00010000
USER_FLASH_SIZE = 0x00010000  # 64 KB (0x10000..0x1FFFF)
SENTINEL_BASE = 0x00020000
SENTINEL_SIZE = 0x00001000
SENTINEL_RET = 0x00020000

SRAM_BASE = 0x20000000
SRAM_SIZE = 0x00002000  # 8 KB (0x20000000..0x20001FFF)
SP_INIT = 0x20002000
SP_MIN_SAFE_GUARD = 0x20001C80  # Must stay strictly > 0x20001C80 (>= 896 B headroom)
SRAM_OVERLAY_FORBIDDEN_END = 0x200001FF

MMIO_BASE = 0x40000000
MMIO_SIZE = 0x00100000  # 1 MB
BITBAND_BASE = 0x42000000
BITBAND_SIZE = 0x01000000  # 16 MB
SYS_BUS_BASE = 0xE000E000
SYS_BUS_SIZE = 0x00002000  # 8 KB NVIC/SCB

# REWORKD Fixed Addresses (116 B SRAM: 0x20001BB4..0x20001C27, 984 B MSP stack below 0x20002000)
REWORKD_CAVE_START = 0x0000B800
REWORKD_SRAM_BASE = 0x20001BB4
REWORKD_SRAM_SIZE = 116
REWORKD_SRAM_MAGIC = 0x5257
REWORKD_NOTE_NONE = 0xFF

# Stock RAM Anchors
RAM_PANEL_STATE = 0x20000360
RAM_UART_PARSER = 0x20000410
RAM_CLOCK_ENGINE = 0x20000450
RAM_MIDI_TX_EN = 0x20000790
RAM_EG_STATE = 0x200007BC
RAM_SYNTH_STATE = 0x200008BC
RAM_GLOB_CACHE = 0x20000F54
RAM_TOUCH_STATE = 0x20000F70
RAM_DSP_STATE = 0x20001000
RAM_PATTERN_BANK = 0x200012B4
RAM_ACTIVE_PAT = 0x20001AB4
ROM_FACTORY_PAT = 0x0000AF48

# GLOB Record Constants
GLOB_MAGIC = 0x424F4C47  # 'GLOB' LE
GLOB_DEFAULT_FLAGS = 0x0061

# WDT MMIO Registers
WDT_WDMOD_ADDR = 0x40040000
WDT_WDCR_ADDR = 0x40040004


def resolve_elf_symbol(symbol_name: str, elf_path: Path = ELF_PATH) -> int:
    """Resolve an ELF32 symbol's even Thumb address from .symtab."""
    if not elf_path.exists():
        raise FileNotFoundError(f"ELF file not found for symbol resolution: {elf_path}")
    data = elf_path.read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise AssertionError(f"Expected little-endian ELF32 file at {elf_path}")
    e_shoff = struct.unpack_from("<I", data, 32)[0]
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 46)
    for idx in range(e_shnum):
        hdr_off = e_shoff + idx * e_shentsize
        _sh_name, sh_type, _flags, _addr, sh_offset, sh_size, sh_link, _info, _align, sh_entsize = struct.unpack_from(
            "<10I", data, hdr_off
        )
        if sh_type != 2:  # SHT_SYMTAB
            continue
        str_hdr_off = e_shoff + sh_link * e_shentsize
        str_offset, str_size = struct.unpack_from("<II", data, str_hdr_off + 16)
        strtab = data[str_offset : str_offset + str_size]
        entsize = sh_entsize or 16
        for sym_off in range(sh_offset, sh_offset + sh_size, entsize):
            st_name, st_value, _st_size, _st_info, _st_other, _st_shndx = struct.unpack_from("<IIIBBH", data, sym_off)
            if st_name >= len(strtab):
                continue
            nul = strtab.find(b"\x00", st_name)
            name = strtab[st_name:nul].decode("utf-8", errors="replace") if nul != -1 else ""
            if name == symbol_name:
                return st_value & ~1
    raise AssertionError(f"Symbol {symbol_name!r} not found in {elf_path}")


class Tmpm330Emulator:
    """Real Thumb-2 Cortex-M3 emulator for volca_bass_reworkd.bin."""

    def __init__(self, fw_bytes: bytes) -> None:
        if len(fw_bytes) != FLASH_SIZE:
            raise AssertionError(f"Expected {FLASH_SIZE} B firmware, got {len(fw_bytes)} B")
        self.fw_bytes = fw_bytes

        self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)

        # 1. Main Flash 64 KB (READ | EXEC only -> any write faults immediately)
        self.uc.mem_map(FLASH_BASE, FLASH_SIZE, UC_PROT_READ | UC_PROT_EXEC)
        self.uc.mem_write(FLASH_BASE, fw_bytes)

        # 2. User Flash 64 KB (erased 0xFF + valid GLOB record in Page 0)
        self.uc.mem_map(USER_FLASH_BASE, USER_FLASH_SIZE, UC_PROT_READ | UC_PROT_WRITE)
        self.uc.mem_write(USER_FLASH_BASE, b"\xff" * USER_FLASH_SIZE)

        # 3. Return Sentinel Page
        self.uc.mem_map(SENTINEL_BASE, SENTINEL_SIZE, UC_PROT_READ | UC_PROT_EXEC)
        # Fill with Thumb NOP (0xBF00 -> 00 bf)
        self.uc.mem_write(SENTINEL_BASE, b"\x00\xbf" * (SENTINEL_SIZE // 2))

        # 4. 8 KB SRAM
        self.uc.mem_map(SRAM_BASE, SRAM_SIZE, UC_PROT_READ | UC_PROT_WRITE)
        self.reset_sram()
        self.seed_glob_record(flags=GLOB_DEFAULT_FLAGS, midi_ch=0)

        # 5. Peripherals MMIO, Bit-Band Alias, NVIC/SCB
        self.uc.mem_map(MMIO_BASE, MMIO_SIZE, UC_PROT_READ | UC_PROT_WRITE)
        self.uc.mem_map(BITBAND_BASE, BITBAND_SIZE, UC_PROT_READ | UC_PROT_WRITE)
        self.uc.mem_map(SYS_BUS_BASE, SYS_BUS_SIZE, UC_PROT_READ | UC_PROT_WRITE)

        # Telemetry & Guards
        self.flash_write_attempts: List[Tuple[int, int, int]] = []
        self.sram_overlay_writes: List[Tuple[int, int, int]] = []
        self.wdt_writes: List[Tuple[int, int, int]] = []
        self.min_sp: int = SP_INIT
        self.last_run_insns: int = 0
        self.executed_addrs: Set[int] = set()
        self.recent_pcs: List[int] = []
        self._stop_addr: Optional[int] = None
        self.watch_addrs: Dict[int, List[Dict[str, int]]] = {}
        self.callee_events: List[Dict[str, Any]] = []
        self.stock_callees: Dict[int, Callable[[], None]] = {}
        self.passthrough_tracers: Dict[int, Callable[[], None]] = {}
        self.allow_stock_pass_once: Set[int] = set()

        self._install_hooks()
        self._register_stock_callees()

    def reset_sram(self) -> None:
        self.uc.mem_write(SRAM_BASE, b"\x00" * SRAM_SIZE)
        # Initialize stock synth state defaults needed by stock routines
        # synth[0xA0..0xA3] = 0xFFFFFFFF (empty LIFO stack)
        self.write_u32(RAM_SYNTH_STATE + 0xA0, 0xFFFFFFFF)
        # synth[0x7F] = 0xFF (no active step note), synth[0x5C] = 0xFF (no secondary mem slot)
        self.write_u8(RAM_SYNTH_STATE + 0x7F, 0xFF)
        self.write_u8(RAM_SYNTH_STATE + 0x5C, 0xFF)
        self.write_u8(RAM_SYNTH_STATE + 0x12, 100)
        # Boot init FUN_00000e20(1) enables timed 7-seg overlays (0x20000218 + 0x41 = 1)
        self.write_u8(0x20000218 + 0x41, 1)
        # Default UART TX enable guards
        self.write_u8(RAM_MIDI_TX_EN, 1)
        self.write_u8(RAM_UART_PARSER + 0x26, 1)
        self.write_u32(RAM_DSP_STATE + 0x00, 0x00500000)

    def seed_glob_record(self, flags: int = GLOB_DEFAULT_FLAGS, midi_ch: int = 0) -> None:
        page = bytearray(b"\xff" * 256)
        struct.pack_into("<IIHB", page, 0x00, GLOB_MAGIC, 0, flags & 0xFFFF, midi_ch & 0x0F)
        struct.pack_into("<I", page, 0xFC, GLOB_MAGIC)
        self.uc.mem_write(USER_FLASH_BASE, bytes(page))
        # Also mirror into stock GLOB cache if applicable
        glob_cache_ptr = self.read_fw_u32(0x74B0)
        if SRAM_BASE <= glob_cache_ptr < SRAM_BASE + SRAM_SIZE - 0x20:
            self.write_u16(glob_cache_ptr + 0x14, flags & 0xFFFF)
            self.write_u8(glob_cache_ptr + 0x16, midi_ch & 0x0F)

    def read_glob_flags_flash(self) -> int:
        return self.read_u16(USER_FLASH_BASE + 0x08)

    def read_midi_ch_flash(self) -> int:
        return self.read_u8(USER_FLASH_BASE + 0x0A) & 0x0F

    def read_fw_u32(self, addr: int) -> int:
        return struct.unpack_from("<I", self.fw_bytes, addr)[0]

    def read_u8(self, addr: int) -> int:
        return self.uc.mem_read(addr, 1)[0]

    def read_u16(self, addr: int) -> int:
        return struct.unpack("<H", self.uc.mem_read(addr, 2))[0]

    def read_u32(self, addr: int) -> int:
        return struct.unpack("<I", self.uc.mem_read(addr, 4))[0]

    def write_u8(self, addr: int, val: int) -> None:
        self.uc.mem_write(addr, bytes([val & 0xFF]))

    def write_u16(self, addr: int, val: int) -> None:
        self.uc.mem_write(addr, struct.pack("<H", val & 0xFFFF))

    def write_u32(self, addr: int, val: int) -> None:
        self.uc.mem_write(addr, struct.pack("<I", val & 0xFFFFFFFF))

    def read_cstr(self, addr: int, max_len: int = 16) -> str:
        raw = bytes(self.uc.mem_read(addr, max_len))
        nul = raw.find(b"\x00")
        if nul != -1:
            raw = raw[:nul]
        return raw.decode("ascii", errors="replace")

    def read_reworkd_sram(self) -> Dict[str, Any]:
        raw = bytes(self.uc.mem_read(REWORKD_SRAM_BASE, REWORKD_SRAM_SIZE))
        magic, voice_mode, voice_cursor = struct.unpack_from("<HBB", raw, 0x00)
        vco_notes = list(raw[0x04:0x07])
        vco_wave_mask = raw[0x07]
        vco_mute_mask = raw[0x08]
        vco_oct_packed = struct.unpack_from("<b", raw, 0x09)[0]
        lfsr16 = struct.unpack_from("<H", raw, 0x0A)[0]
        arp_cfg, arp_div, arp_gate, arp_count, arp_step_idx, arp_dir_oct, arp_active_note, arp_tick_rem = raw[0x0C:0x14]
        arp_notes = list(raw[0x14:0x24])
        arp_sorted = list(raw[0x24:0x34])
        vcf_adsr = list(raw[0x34:0x38])
        vca_adsr = list(raw[0x38:0x3C])
        vel_cfg, lfo_cfg, lfo_cutoff_depth, lfo_amp_depth, lfo_phase_hi = raw[0x3C:0x41]
        mod_wheel, cutoff_cc74, reso_cc71, seq_swing, seq_vel_default, step_edit_idx, glob_pending = raw[0x41:0x48]
        ext_status = struct.unpack_from("<I", raw, 0x48)[0]
        mk2_flags, mk2_func_t4ms, mk2_held_pad, mk2_hold_t4ms = raw[0x4C:0x50]
        mk2_undo_snap = list(raw[0x50:0x60])
        mk2_flags2, mk2_live_t16ms, mk2_prev_step, mk2_pending_slot = raw[0x60:0x64]
        mk2_draft = list(raw[0x64:0x74])
        return {
            "magic": magic,
            "voice_mode": voice_mode,
            "voice_cursor": voice_cursor,
            "vco_notes": vco_notes,
            "vco_wave_mask": vco_wave_mask,
            "vco_mute_mask": vco_mute_mask,
            "vco_oct_packed": vco_oct_packed,
            "lfsr16": lfsr16,
            "arp_cfg": arp_cfg,
            "arp_div": arp_div,
            "arp_gate": arp_gate,
            "arp_count": arp_count,
            "arp_step_idx": arp_step_idx,
            "arp_dir_oct": arp_dir_oct,
            "arp_active_note": arp_active_note,
            "arp_tick_rem": arp_tick_rem,
            "arp_notes": arp_notes,
            "arp_sorted": arp_sorted,
            "vcf_adsr": vcf_adsr,
            "vca_adsr": vca_adsr,
            "vel_cfg": vel_cfg,
            "lfo_cfg": lfo_cfg,
            "lfo_cutoff_depth": lfo_cutoff_depth,
            "lfo_amp_depth": lfo_amp_depth,
            "lfo_phase_hi": lfo_phase_hi,
            "mod_wheel": mod_wheel,
            "cutoff_cc74": cutoff_cc74,
            "reso_cc71": reso_cc71,
            "seq_swing": seq_swing,
            "seq_vel_default": seq_vel_default,
            "step_edit_idx": step_edit_idx,
            "glob_pending": glob_pending,
            "ext_status": ext_status,
            "mk2_flags": mk2_flags,
            "mk2_func_t4ms": mk2_func_t4ms,
            "mk2_held_pad": mk2_held_pad,
            "mk2_hold_t4ms": mk2_hold_t4ms,
            "mk2_undo_snap": mk2_undo_snap,
            "mk2_flags2": mk2_flags2,
            "mk2_live_t16ms": mk2_live_t16ms,
            "mk2_prev_step": mk2_prev_step,
            "mk2_pending_slot": mk2_pending_slot,
            "mk2_draft": mk2_draft,
        }

    def _install_hooks(self) -> None:
        # Flash write guard (0x0000..0xFFFF incl. PSoC 0xE000..0xFFFF)
        self.uc.hook_add(
            UC_HOOK_MEM_WRITE_PROT,
            self._on_flash_write_prot,
            begin=FLASH_BASE,
            end=FLASH_BASE + FLASH_SIZE - 1,
        )

        # Forbidden v2.01 SRAM overlay zone guard (0x20000000..0x200001FF)
        self.uc.hook_add(
            UC_HOOK_MEM_WRITE,
            self._on_overlay_sram_write,
            begin=SRAM_BASE,
            end=SRAM_OVERLAY_FORBIDDEN_END,
        )

        # WDT MMIO write observer (0x40040000..0x40040007)
        self.uc.hook_add(
            UC_HOOK_MEM_WRITE,
            self._on_wdt_write,
            begin=WDT_WDMOD_ADDR,
            end=WDT_WDCR_ADDR + 3,
        )

        # Code execution hook across Flash + User Flash
        self.uc.hook_add(
            UC_HOOK_CODE,
            self._on_code,
            begin=FLASH_BASE,
            end=SENTINEL_BASE + SENTINEL_SIZE - 1,
        )

    def _on_flash_write_prot(self, uc: Uc, access: int, address: int, size: int, value: int, user_data: Any) -> bool:
        self.flash_write_attempts.append((address, size, value))
        return False  # Abort emulation with UC_ERR_WRITE_PROT

    def _on_overlay_sram_write(self, uc: Uc, access: int, address: int, size: int, value: int, user_data: Any) -> None:
        pc = uc.reg_read(UC_ARM_REG_PC) & ~1
        if 0x0000A4C4 <= pc <= 0x0000A4DC:
            # Legitimate stock FUN_0000a4c4() copying ROM 0x0200..0x03FF Flash programmer overlay.
            return
        self.sram_overlay_writes.append((address, size, value))

    def _on_wdt_write(self, uc: Uc, access: int, address: int, size: int, value: int, user_data: Any) -> None:
        pc = uc.reg_read(UC_ARM_REG_PC)
        self.wdt_writes.append((address, value, pc))

    def _simulate_bx_lr(self) -> None:
        lr = self.uc.reg_read(UC_ARM_REG_LR)
        # Keep Thumb bit set in CPSR and jump to LR
        cpsr = self.uc.reg_read(UC_ARM_REG_CPSR)
        self.uc.reg_write(UC_ARM_REG_CPSR, cpsr | 0x20)
        self.uc.reg_write(UC_ARM_REG_PC, lr | 1)

    def _on_code(self, uc: Uc, address: int, size: int, user_data: Any) -> None:
        if self._stop_addr is not None and address == self._stop_addr and self.last_run_insns > 0:
            uc.emu_stop()
            return

        self.last_run_insns += 1
        self.executed_addrs.add(address)
        self.recent_pcs.append(address)
        if len(self.recent_pcs) > 24:
            self.recent_pcs.pop(0)

        sp = uc.reg_read(UC_ARM_REG_SP)
        if SRAM_BASE <= sp <= SP_INIT and sp < self.min_sp:
            self.min_sp = sp

        if address in self.watch_addrs:
            self.watch_addrs[address].append({
                "r0": uc.reg_read(UC_ARM_REG_R0),
                "r1": uc.reg_read(UC_ARM_REG_R1),
                "r2": uc.reg_read(UC_ARM_REG_R2),
                "r3": uc.reg_read(UC_ARM_REG_R3),
                "r4": uc.reg_read(UC_ARM_REG_R4),
                "r5": uc.reg_read(UC_ARM_REG_R5),
                "sp": sp,
                "lr": uc.reg_read(UC_ARM_REG_LR),
            })

        if address in self.passthrough_tracers:
            # Observer-only: record the call and let the real stock Thumb-2 execute.
            self.passthrough_tracers[address]()
            return

        if address in self.stock_callees:
            if address in self.allow_stock_pass_once:
                self.allow_stock_pass_once.remove(address)
                return
            self.stock_callees[address]()

    def _record_callee(self, name: str, addr: int, **kwargs: Any) -> None:
        ev = {"name": name, "addr": addr}
        ev.update(kwargs)
        self.callee_events.append(ev)

    def _register_stock_callees(self) -> None:
        # Helper factory for simple void(void) stock routines
        def make_void_stub(addr: int, name: str) -> Callable[[], None]:
            def _handler() -> None:
                self._record_callee(name, addr)
                self._simulate_bx_lr()
            return _handler

        # FUN_00000670(step, bit_val)
        def h_0670() -> None:
            r0 = self.uc.reg_read(UC_ARM_REG_R0)
            r1 = self.uc.reg_read(UC_ARM_REG_R1)
            self._record_callee("FUN_00000670", 0x0670, step=r0, bit_val=r1)
            self._simulate_bx_lr()

        # FUN_000009c4() -> base MIDI channel
        def h_09c4() -> None:
            ch = self.read_midi_ch_flash()
            self._record_callee("FUN_000009c4", 0x09C4, ret=ch)
            self.uc.reg_write(UC_ARM_REG_R0, ch)
            self._simulate_bx_lr()

        # FUN_00000e2e(port, pin, val)
        def h_0e2e() -> None:
            port = self.uc.reg_read(UC_ARM_REG_R0)
            pin = self.uc.reg_read(UC_ARM_REG_R1)
            val = self.uc.reg_read(UC_ARM_REG_R2)
            self._record_callee("FUN_00000e2e", 0x0E2E, port=port, pin=pin, val=val)
            self._simulate_bx_lr()

        # FUN_00001054(str4_ptr, duration, dot_idx) -> REAL v1.02 Thumb-2 (0x1054 -> 0x0FE4 -> 0x0DBC)
        def trace_1054() -> None:
            ptr = self.uc.reg_read(UC_ARM_REG_R0)
            r1 = self.uc.reg_read(UC_ARM_REG_R1)
            r2 = self.uc.reg_read(UC_ARM_REG_R2)
            text = self.read_cstr(ptr, 4)
            self._record_callee("FUN_00001054", 0x1054, str4=text, ptr=ptr, duration=r1, dot_idx=r2)

        # FUN_000017fc(a0, led_id, enable) -> REAL v1.02 Thumb-2 (updates LED RAM + 0x15E4)
        def trace_17fc() -> None:
            a0 = self.uc.reg_read(UC_ARM_REG_R0)
            led_id = self.uc.reg_read(UC_ARM_REG_R1)
            enable = self.uc.reg_read(UC_ARM_REG_R2)
            self._record_callee("FUN_000017fc", 0x17FC, a0=a0, led_id=led_id, enable=enable)

        # FUN_00001848(a0, a1, mask16) -> REAL v1.02 Thumb-2 (updates LED RAM + 0x15E4)
        def trace_1848() -> None:
            a0 = self.uc.reg_read(UC_ARM_REG_R0)
            a1 = self.uc.reg_read(UC_ARM_REG_R1)
            mask = self.uc.reg_read(UC_ARM_REG_R2) & 0xFFFF
            self._record_callee("FUN_00001848", 0x1848, a0=a0, a1=a1, mask16=mask)

        # FUN_00001bcc(byte)
        def h_1bcc() -> None:
            b = self.uc.reg_read(UC_ARM_REG_R0) & 0xFF
            self._record_callee("FUN_00001bcc", 0x1BCC, byte=b)
            self._simulate_bx_lr()

        # FUN_00004314(vco_mask, velocity)
        def h_4314() -> None:
            mask = self.uc.reg_read(UC_ARM_REG_R0) & 0xFF
            vel = self.uc.reg_read(UC_ARM_REG_R1) & 0xFF
            self.write_u8(RAM_EG_STATE + 0x06, self.read_u8(RAM_EG_STATE + 0x06) | (mask & 0x07))
            self._record_callee("FUN_00004314", 0x4314, vco_mask=mask, velocity=vel)
            self._simulate_bx_lr()

        # FUN_000044d8(vco_mask)
        def h_44d8() -> None:
            mask = self.uc.reg_read(UC_ARM_REG_R0) & 0xFF
            self.write_u8(RAM_EG_STATE + 0x06, self.read_u8(RAM_EG_STATE + 0x06) & ~(mask & 0x07))
            self._record_callee("FUN_000044d8", 0x44D8, vco_mask=mask)
            self._simulate_bx_lr()

        # FUN_00004d10(vco_idx, note_q8, mode_flags) -> uint32 (1 = accepted)
        def h_4d10() -> None:
            vco = self.uc.reg_read(UC_ARM_REG_R0)
            note_q8 = self.uc.reg_read(UC_ARM_REG_R1) & 0xFFFF
            mode_flags = self.uc.reg_read(UC_ARM_REG_R2) & 0xFF
            self._record_callee("FUN_00004d10", 0x4D10, vco_idx=vco, note_q8=note_q8, mode_flags=mode_flags)
            self.uc.reg_write(UC_ARM_REG_R0, 1)
            self._simulate_bx_lr()

        # FUN_000048c4() -> REAL v1.02 Thumb-2
        def trace_48c4() -> None:
            self._record_callee("FUN_000048c4", 0x48C4)

        # FUN_000053f8(touch_mask) -> REAL v1.02 Thumb-2 (writes synth[0x7A] + 0x4BF0)
        def trace_53f8() -> None:
            mask = self.uc.reg_read(UC_ARM_REG_R0) & 0xFFFF
            self._record_callee("FUN_000053f8", 0x53F8, touch_mask=mask)

        # FUN_00007080(wave_mask_3b)
        def h_7080() -> None:
            mask = self.uc.reg_read(UC_ARM_REG_R0) & 0x07
            self._record_callee("FUN_00007080", 0x7080, wave_mask=mask)
            self._simulate_bx_lr()

        # FUN_000074a8() -> uint16 GLOB.flags
        def h_74a8() -> None:
            flags = self.read_glob_flags_flash()
            self._record_callee("FUN_000074a8", 0x74A8, ret=flags)
            self.uc.reg_write(UC_ARM_REG_R0, flags)
            self._simulate_bx_lr()

        # FUN_000074b4(uint16 flags)
        def h_74b4() -> None:
            flags = self.uc.reg_read(UC_ARM_REG_R0) & 0xFFFF
            self.write_u16(USER_FLASH_BASE + 0x08, flags)
            glob_cache_ptr = self.read_fw_u32(0x74BC)
            if SRAM_BASE <= glob_cache_ptr < SRAM_BASE + SRAM_SIZE - 0x20:
                self.write_u16(glob_cache_ptr + 0x14, flags)
            self._record_callee("FUN_000074b4", 0x74B4, flags=flags)
            self._simulate_bx_lr()

        # FUN_00007534(arg) -> REAL v1.02 Thumb-2 (0x7534 + 0x6680 + 0xA4C4; Flash controller leaves 0xA4DE/0xA4E2 stubbed)
        def trace_7534() -> None:
            arg = self.uc.reg_read(UC_ARM_REG_R0)
            self._record_callee("FUN_00007534", 0x7534, arg=arg)

        # Flash erase MMIO leaf thunk_EXT_FUN_20000000 @ 0x0000A4DE
        def h_a4de() -> None:
            addr = self.uc.reg_read(UC_ARM_REG_R0)
            assert addr == USER_FLASH_BASE, f"FUN_0000a4de unexpected erase addr={addr:#010x}"
            self.uc.mem_write(USER_FLASH_BASE, b"\xff" * USER_FLASH_SIZE)
            self._record_callee("FUN_0000a4de", 0xA4DE, addr=addr)
            self._simulate_bx_lr()

        # Flash program MMIO leaf thunk_EXT_FUN_20000004 @ 0x0000A4E2
        def h_a4e2() -> None:
            dst = self.uc.reg_read(UC_ARM_REG_R0)
            src = self.uc.reg_read(UC_ARM_REG_R1)
            size = self.uc.reg_read(UC_ARM_REG_R2)
            assert USER_FLASH_BASE <= dst and dst + size <= USER_FLASH_BASE + USER_FLASH_SIZE, (
                f"FUN_0000a4e2 out-of-range dst={dst:#010x} size={size}"
            )
            data = bytes(self.uc.mem_read(src, size))
            self.uc.mem_write(dst, data)
            self._record_callee("FUN_0000a4e2", 0xA4E2, dst=dst, src=src, size=size)
            self._simulate_bx_lr()

        # FUN_00002fb4() -> start sequencer playback
        def h_2fb4() -> None:
            self.write_u8(RAM_SYNTH_STATE + 0x64, 1)
            self._record_callee("FUN_00002fb4", 0x2FB4)
            self._simulate_bx_lr()

        # FUN_00006094(slot_0_7) -> trace & tail-execute 0xB844 (reworkd_c_mem_load_hook)
        def h_6094() -> None:
            slot = self.uc.reg_read(UC_ARM_REG_R0) & 0x07
            src = RAM_PATTERN_BANK + slot * 256
            self.write_u8(RAM_SYNTH_STATE + 0x5B, slot)
            self._record_callee("FUN_00006094", 0x6094, slot=slot)
            self.uc.reg_write(UC_ARM_REG_R0, RAM_ACTIVE_PAT)
            self.uc.reg_write(UC_ARM_REG_R1, src)
            self.uc.reg_write(UC_ARM_REG_R2, 256)
            cpsr = self.uc.reg_read(UC_ARM_REG_CPSR)
            self.uc.reg_write(UC_ARM_REG_CPSR, cpsr | 0x20)
            self.uc.reg_write(UC_ARM_REG_PC, 0x0000B844 | 1)

        # FUN_00006230() -> REAL v1.02 Thumb-2 (toggles synth[0x60] + calls 0x17FC)
        def trace_6230() -> None:
            self._record_callee("FUN_00006230", 0x6230)

        # FUN_00007ac8(btn_idx, pressed) -> REAL v1.02 Thumb-2 execution.
        # Observer only: no _simulate_bx_lr(), so the stock state machine at 0x7AC8,
        # 0x7A4C, 0x78CC(0x13), 0x7734(0x13), 0x791C(0x13) runs byte-for-byte and
        # drives RAM_TOUCH_STATE + 0x0F (ui_mode) itself.
        def trace_7ac8() -> None:
            btn_idx = self.uc.reg_read(UC_ARM_REG_R0)
            pressed = self.uc.reg_read(UC_ARM_REG_R1)
            self._record_callee("FUN_00007ac8", 0x7AC8, btn_idx=btn_idx, pressed=pressed)

        # FUN_00007d58(touch_mask, extra)
        def h_7d58() -> None:
            mask = self.uc.reg_read(UC_ARM_REG_R0) & 0xFFFF
            extra = self.uc.reg_read(UC_ARM_REG_R1) & 0xFF
            self._record_callee("FUN_00007d58", 0x7D58, touch_mask=mask, extra=extra)
            self._simulate_bx_lr()

        self.stock_callees = {
            0x00000670: h_0670,
            0x000009C4: h_09c4,
            0x00000E2E: h_0e2e,
            0x00001BCC: h_1bcc,
            0x000024EC: make_void_stub(0x24EC, "FUN_000024ec"),
            0x00002FB4: h_2fb4,
            0x000030E8: make_void_stub(0x30E8, "FUN_000030e8"),
            0x000032D0: make_void_stub(0x32D0, "FUN_000032d0"),
            0x00003F8C: make_void_stub(0x3F8C, "FUN_00003f8c"),
            0x00004314: h_4314,
            0x000044D8: h_44d8,
            0x00004728: make_void_stub(0x4728, "FUN_00004728"),
            0x00004D10: h_4d10,
            0x00005594: make_void_stub(0x5594, "FUN_00005594"),
            0x00006094: h_6094,
            0x00007080: h_7080,
            0x00007230: make_void_stub(0x7230, "FUN_00007230"),
            0x000074A8: h_74a8,
            0x000074B4: h_74b4,
            0x00007D58: h_7d58,
            0x0000A4DE: h_a4de,
            0x0000A4E2: h_a4e2,
        }

        # Pass-through observers run REAL stock code (checked before stock_callees).
        self.passthrough_tracers = {
            0x00001054: trace_1054,
            0x000017FC: trace_17fc,
            0x00001848: trace_1848,
            0x000048C4: trace_48c4,
            0x000053F8: trace_53f8,
            0x00006230: trace_6230,
            0x00007534: trace_7534,
            0x00007AC8: trace_7ac8,
        }

        # Note: in T-EMU-01, Reset calls [0x01A8] (SystemInit / PLL setup).
        # Intercept only if [0x01A8] points to a stock clock setup routine so PLL poll won't spin.
        sys_init_ptr = self.read_fw_u32(0x01A8) & ~1
        if sys_init_ptr != 0 and sys_init_ptr not in self.stock_callees:
            self.stock_callees[sys_init_ptr] = make_void_stub(sys_init_ptr, f"SystemInit_{sys_init_ptr:#x}")

    def events_named(self, name: str) -> List[Dict[str, Any]]:
        return [e for e in self.callee_events if e["name"] == name]

    def clear_trace(self) -> None:
        self.callee_events.clear()
        self.executed_addrs.clear()
        self.watch_addrs.clear()
        self.last_run_insns = 0

    def run_range(
        self,
        start_addr: int,
        until_addr: int,
        regs: Optional[Dict[int, int]] = None,
        sp: int = SP_INIT,
        lr: int = SENTINEL_RET | 1,
        max_insns: int = 50000,
    ) -> Tuple[int, int]:
        """Run Thumb-2 code from start_addr until until_addr, returning (sp_before, sp_after)."""
        self.last_run_insns = 0
        self.uc.reg_write(UC_ARM_REG_SP, sp)
        self.uc.reg_write(UC_ARM_REG_LR, lr)
        cpsr = self.uc.reg_read(UC_ARM_REG_CPSR)
        self.uc.reg_write(UC_ARM_REG_CPSR, cpsr | 0x20)
        if regs:
            for r_id, val in regs.items():
                self.uc.reg_write(r_id, val & 0xFFFFFFFF)

        self._stop_addr = until_addr & ~1
        try:
            self.uc.emu_start(start_addr | 1, until_addr & ~1, count=max_insns)
        finally:
            self._stop_addr = None
        pc_end = self.uc.reg_read(UC_ARM_REG_PC) & ~1
        if pc_end != (until_addr & ~1):
            trace_hex = [hex(p) for p in self.recent_pcs]
            raise AssertionError(
                f"Emulation stopped at {pc_end:#010x} instead of {until_addr & ~1:#010x} "
                f"after {self.last_run_insns} insns; recent_pcs={trace_hex}"
            )
        sp_after = self.uc.reg_read(UC_ARM_REG_SP)
        return sp, sp_after

    def call_fn(
        self,
        fn_addr: int,
        args: Tuple[int, ...] = (),
        sp: int = SP_INIT,
        max_insns: int = 50000,
    ) -> Tuple[int, int, int]:
        regs: Dict[int, int] = {}
        arg_regs = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
        for idx, val in enumerate(args[:4]):
            regs[arg_regs[idx]] = val
        sp_before, sp_after = self.run_range(
            fn_addr | 1,
            SENTINEL_RET,
            regs=regs,
            sp=sp,
            lr=SENTINEL_RET | 1,
            max_insns=max_insns,
        )
        r0_ret = self.uc.reg_read(UC_ARM_REG_R0)
        return r0_ret, sp_before, sp_after


# --------------------------------------------------------------------------- #
# 8 Mandatory Scenarios (T-EMU-01 .. T-EMU-08)
# --------------------------------------------------------------------------- #

def test_emu_01_reset_wdt(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()
    emu.clear_trace()
    emu.wdt_writes.clear()

    vec0_sp = emu.read_fw_u32(0x0000)
    vec1_reset = emu.read_fw_u32(0x0004)
    assert vec0_sp == SP_INIT, f"vec[0] SP={vec0_sp:#x} != {SP_INIT:#x}"
    assert vec1_reset == 0x0000010D, f"vec[1] Reset={vec1_reset:#x} != 0x0000010D"

    sp_before, sp_after = emu.run_range(vec1_reset, 0x00000122, sp=vec0_sp)
    assert sp_after == sp_before

    wdt_dict = {addr: val for addr, val, _ in emu.wdt_writes}
    assert wdt_dict.get(WDT_WDMOD_ADDR) == 0x00, f"WDMOD expected 0x00, got {wdt_dict}"
    assert wdt_dict.get(WDT_WDCR_ADDR) == 0xB1, f"WDCR expected 0xB1, got {wdt_dict}"

    return {
        "vec0Sp": hex(vec0_sp),
        "vec1Reset": hex(vec1_reset),
        "wdmod": wdt_dict[WDT_WDMOD_ADDR],
        "wdcr": hex(wdt_dict[WDT_WDCR_ADDR]),
        "insns": emu.last_run_insns,
    }


def test_emu_02_global_menu(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.clear_trace()

    # 1. Step 2 (stock LED/UI path) via patched site 0x0864..0x086C -> bl 0xB800
    sp_b1, sp_a1 = emu.run_range(
        0x00000865,
        0x0000086C,
        regs={UC_ARM_REG_R6: 2, UC_ARM_REG_R8: 1},
    )
    assert sp_a1 == sp_b1
    c0670 = emu.events_named("FUN_00000670")
    assert len(c0670) == 1 and c0670[0]["step"] == 2 and c0670[0]["bit_val"] == 1

    # 2. Step 8 (ArPo / ArP1) via patched site 0x0864..0x086C -> bl 0xB800
    emu.clear_trace()
    sp_b2, sp_a2 = emu.run_range(
        0x00000865,
        0x0000086C,
        regs={UC_ARM_REG_R6: 8, UC_ARM_REG_R8: 0},
    )
    assert sp_a2 == sp_b2
    c1054_off = emu.events_named("FUN_00001054")
    assert len(c1054_off) == 1 and c1054_off[0]["str4"] == "ArPo", f"got {c1054_off}"

    emu.clear_trace()
    sp_b3, sp_a3 = emu.run_range(
        0x00000865,
        0x0000086C,
        regs={UC_ARM_REG_R6: 8, UC_ARM_REG_R8: 1},
    )
    assert sp_a3 == sp_b3
    c1054_on = emu.events_named("FUN_00001054")
    assert len(c1054_on) == 1 and c1054_on[0]["str4"] == "ArP1", f"got {c1054_on}"

    # 3. Commit via 0x08B8..0x08BE -> bl 0xB804 (bits 8..15 = 0x09 = Arp + Poly3, preserve 0x0061)
    emu.clear_trace()
    new_flags = 0x0961
    sp_b4, sp_a4 = emu.run_range(
        0x000008B9,
        0x000008BE,
        regs={UC_ARM_REG_R4: new_flags},
    )
    assert sp_a4 == sp_b4
    c74b4 = emu.events_named("FUN_000074b4")
    assert len(c74b4) == 1 and c74b4[0]["flags"] == 0x0961
    assert (emu.read_glob_flags_flash() & 0x00FF) == 0x0061
    assert (emu.read_glob_flags_flash() & 0xFF00) == 0x0900
    sram = emu.read_reworkd_sram()
    assert sram["magic"] == REWORKD_SRAM_MAGIC
    assert sram["voice_mode"] == 1  # VB_VOICE_POLY3
    assert (sram["arp_cfg"] & 0x01) == 0x01

    return {
        "step2Calls0670": len(c0670),
        "step8Labels": [c1054_off[0]["str4"], c1054_on[0]["str4"]],
        "committedFlags": hex(emu.read_glob_flags_flash()),
        "spBalanced": True,
    }


def test_emu_03_midi_cc_dispatch(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.clear_trace()

    # 1. Stock CC 41 (LFO Rate) -> must NOT enter REWORKD stub 0xB81C
    _, sp_b, sp_a = emu.call_fn(0x00003AE8, (0, 41, 64))
    assert sp_a == sp_b
    assert 0x0000B81C not in emu.executed_addrs, "Stock CC 41 unexpectedly entered REWORKD"

    # 2. REWORKD CCs dispatched via 0x3AE8 -> 0x3BB6 -> 0xB81C -> 0x3BC8
    seq = [
        (14, 127),  # Multi-3Ch
        (14, 30),   # Poly3
        (74, 100),  # cutoff_cc74 = 100
        (80, 127),  # arp enable
        (81, 60),   # arp mode = Up-Down (2)
        (84, 127),  # arp latch
    ]
    for cc, val in seq:
        emu.clear_trace()
        _, sp_b, sp_a = emu.call_fn(0x00003AE8, (0, cc, val))
        assert sp_a == sp_b, f"SP mismatch on CC {cc}"
        assert 0x0000B81C in emu.executed_addrs, f"CC {cc} did not enter 0xB81C"
        assert 0x00003BC8 in emu.executed_addrs, f"CC {cc} did not return via 0x3BC8"

    sram = emu.read_reworkd_sram()
    assert sram["magic"] == REWORKD_SRAM_MAGIC
    assert sram["voice_mode"] == 1  # Poly3
    assert sram["cutoff_cc74"] == 100
    assert (sram["arp_cfg"] & 0x01) == 0x01  # enable
    assert ((sram["arp_cfg"] & 0x0E) >> 1) == 2  # Up-Down
    assert (sram["arp_cfg"] & 0x40) == 0x40  # Latch

    # 3. CC 119 = 127 (Panic)
    emu.clear_trace()
    _, sp_b, sp_a = emu.call_fn(0x00003AE8, (0, 119, 127))
    assert sp_a == sp_b
    assert len(emu.events_named("FUN_00005594")) == 1
    assert emu.read_reworkd_sram()["arp_count"] == 0

    # 4. CC 123 = 0 (All Notes Off -> stock FUN_00005594 via REWORKD)
    emu.clear_trace()
    _, sp_b, sp_a = emu.call_fn(0x00003AE8, (0, 123, 0))
    assert sp_a == sp_b
    assert 0x00003BC8 in emu.executed_addrs
    assert len(emu.events_named("FUN_00005594")) == 1

    return {
        "sramMagic": hex(sram["magic"]),
        "voiceMode": sram["voice_mode"],
        "cutoffCc74": sram["cutoff_cc74"],
        "arpCfg": hex(sram["arp_cfg"]),
        "panicAllNotesOffCalls": len(emu.events_named("FUN_00005594")),
    }


def test_emu_04_midi_rx_ext(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)

    # 1. r5 = 0xE0 (Pitch Bend) -> must reach 0x201E with r3 == 0x20000410 and continue to 0x207A
    emu.clear_trace()
    emu.write_u8(RAM_UART_PARSER + 0x2C, 0x00)
    emu.write_u8(RAM_UART_PARSER + 0x2D, 0x60)  # +bend
    emu.watch_addrs[0x0000201E] = []
    sp_b, sp_a = emu.run_range(
        0x00001FE1,
        0x0000207A,
        regs={
            UC_ARM_REG_R3: RAM_UART_PARSER,
            UC_ARM_REG_R4: 0,
            UC_ARM_REG_R5: 0xE0,
        },
    )
    assert sp_a == sp_b
    arrivals = emu.watch_addrs[0x0000201E]
    assert len(arrivals) == 1, f"Did not reach 0x201E: {arrivals}"
    assert arrivals[0]["r3"] == RAM_UART_PARSER, f"r3 at 0x201E = {arrivals[0]['r3']:#x}"

    # 2. r5 = 0xC0 (Program Change = 8 -> factory preset 0x0000AF48..0x0000B047 -> 0x20001AB4..0x20001BB3)
    emu.clear_trace()
    emu.write_u8(RAM_UART_PARSER + 0x2C, 8)
    emu.write_u8(RAM_UART_PARSER + 0x2D, 0)
    sp_b, sp_a = emu.run_range(
        0x00001FE1,
        0x0000207A,
        regs={
            UC_ARM_REG_R3: RAM_UART_PARSER,
            UC_ARM_REG_R4: 0,
            UC_ARM_REG_R5: 0xC0,
        },
    )
    assert sp_a == sp_b
    expected_preset = emu.fw_bytes[ROM_FACTORY_PAT : ROM_FACTORY_PAT + 256]
    copied_preset = bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 256))
    assert copied_preset == expected_preset, "Factory preset PC=8 not copied identically to active pattern RAM"

    # 3. r5 = 0xD0 (Channel Aftertouch -> mod_wheel at 0x20001BF5)
    emu.clear_trace()
    emu.write_u8(RAM_UART_PARSER + 0x2C, 91)
    sp_b, sp_a = emu.run_range(
        0x00001FE1,
        0x0000207A,
        regs={
            UC_ARM_REG_R3: RAM_UART_PARSER,
            UC_ARM_REG_R4: 0,
            UC_ARM_REG_R5: 0xD0,
        },
    )
    assert sp_a == sp_b
    assert emu.read_u8(0x20001BF5) == 91
    assert emu.read_reworkd_sram()["mod_wheel"] == 91

    return {
        "pitchBendArrived0x201eR3": hex(arrivals[0]["r3"]),
        "pc8PresetBytesMatched": len(copied_preset),
        "aftertouchModWheel": emu.read_u8(0x20001BF5),
    }


def test_emu_05_note_on_off_and_arp_clock(emu: Tmpm330Emulator) -> Dict[str, Any]:
    # --- A. Unison falls through to 0x3BFE (stock) ---
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.clear_trace()
    _, sp_b, sp_a = emu.call_fn(0x00003BFA, (0, 60, 100))
    assert sp_a == sp_b
    assert 0x00003BFE in emu.executed_addrs, "Unison Note On did not fall through to stock 0x3BFE"
    assert len(emu.events_named("FUN_00004d10")) == 3
    assert len(emu.events_named("FUN_00004314")) == 1

    emu.clear_trace()
    _, sp_b, sp_a = emu.call_fn(0x00003C18, (0, 60))
    assert sp_a == sp_b
    assert 0x00003C1C in emu.executed_addrs, "Unison Note Off did not fall through to stock 0x3C1C"

    # --- B. Poly3: 3-note chord + 4th note voice stealing + clean releases ---
    emu.reset_sram()
    emu.call_fn(0x00003AE8, (0, 14, 30))  # Poly3
    emu.clear_trace()
    for n in (48, 55, 60):
        _, sp_b, sp_a = emu.call_fn(0x00003BFA, (0, n, 100))
        assert sp_a == sp_b
    sram = emu.read_reworkd_sram()
    assert sram["vco_notes"] == [48, 55, 60], f"Poly3 notes={sram['vco_notes']}"
    assert len(emu.events_named("FUN_00004d10")) == 3
    assert len(emu.events_named("FUN_00004314")) == 1  # single trigger
    assert emu.read_u8(RAM_EG_STATE + 0x06) == 0x07, f"Poly3 eg[0x06]={emu.read_u8(RAM_EG_STATE + 0x06):#x}"
    assert len(emu.events_named("FUN_00003f8c")) == 2
    assert [(e["port"], e["pin"], e["val"]) for e in emu.events_named("FUN_00000e2e")] == [(2, 9, 1), (2, 10, 1)]

    # 4th note steals non-root voice while preserving lowest root 48
    _, sp_b, sp_a = emu.call_fn(0x00003BFA, (0, 64, 110))
    assert sp_a == sp_b
    sram = emu.read_reworkd_sram()
    assert 48 in sram["vco_notes"] and 64 in sram["vco_notes"]

    # Release all active notes
    emu.clear_trace()
    for n in (48, 55, 60, 64):
        _, sp_b, sp_a = emu.call_fn(0x00003C18, (0, n))
        assert sp_a == sp_b
    sram = emu.read_reworkd_sram()
    assert sram["vco_notes"] == [REWORKD_NOTE_NONE, REWORKD_NOTE_NONE, REWORKD_NOTE_NONE]
    assert len(emu.events_named("FUN_000044d8")) >= 3

    # --- C. Multi-3Ch: independent Ch 0, 1, 2 ---
    emu.reset_sram()
    emu.call_fn(0x00003AE8, (0, 14, 127))  # Multi-3Ch
    emu.clear_trace()
    emu.call_fn(0x00003BFA, (0, 36, 100))
    emu.call_fn(0x00003BFA, (1, 48, 95))
    emu.call_fn(0x00003BFA, (2, 60, 90))
    sram = emu.read_reworkd_sram()
    assert sram["vco_notes"] == [36, 48, 60]
    d10_multi = emu.events_named("FUN_00004d10")
    assert [e["vco_idx"] for e in d10_multi] == [0, 1, 2]
    e4314_multi = emu.events_named("FUN_00004314")
    assert [e["vco_mask"] for e in e4314_multi] == [1, 2, 4]

    # --- D. Arpeggiator (CC 80=127) + Clock Tick 0x2D34 (24 PPQN) ---
    emu.reset_sram()
    emu.call_fn(0x00003AE8, (0, 14, 0))    # Unison
    emu.call_fn(0x00003AE8, (0, 80, 127))  # Arp ON
    emu.call_fn(0x00003AE8, (0, 81, 0))    # Up
    emu.call_fn(0x00003AE8, (0, 83, 64))   # 1/16 = 6 ticks/step
    emu.call_fn(0x00003BFA, (0, 48, 100))
    emu.call_fn(0x00003BFA, (0, 52, 100))
    emu.call_fn(0x00003BFA, (0, 55, 100))
    sram_arp = emu.read_reworkd_sram()
    assert sram_arp["arp_count"] == 3
    assert sram_arp["arp_sorted"][:3] == [48, 52, 55]

    # Run 18 PPQN ticks through real 0x2D34 hook (bl 0xB814) -> fires steps 52, 55, 48
    emu.write_u8(RAM_CLOCK_ENGINE + 0x0E, 1)
    emu.clear_trace()
    for _ in range(18):
        sp_b, sp_a = emu.run_range(
            0x00002D35,
            0x00002D38,
            regs={
                UC_ARM_REG_R4: RAM_CLOCK_ENGINE,
                UC_ARM_REG_R5: 0,
                UC_ARM_REG_R6: RAM_CLOCK_ENGINE,
                UC_ARM_REG_R7: 0,
                UC_ARM_REG_R8: 1,
            },
        )
        assert sp_a == sp_b

    arp_d10 = emu.events_named("FUN_00004d10")
    arp_notes_fired = sorted({e["note_q8"] >> 8 for e in arp_d10})
    assert arp_notes_fired == [48, 52, 55], f"Expected arpeggiated notes [48,52,55], got {arp_notes_fired}"
    assert len(emu.events_named("FUN_00004314")) >= 3

    return {
        "unisonFallthrough0x3bfe": True,
        "poly3VoiceStealNotes": sram["vco_notes"],
        "multi3chVcoNotes": [36, 48, 60],
        "arpClockFiredNotes": arp_notes_fired,
    }


def test_emu_06_remaining_hooks(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)

    # Enable Arp + queue 2 notes for Start/Stop tests
    emu.call_fn(0x00003AE8, (0, 80, 127))
    emu.call_fn(0x00003BFA, (0, 48, 100))
    emu.call_fn(0x00003BFA, (0, 55, 100))

    # 1. MIDI Start 0x2248 -> bl 0xB80C
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00002249, 0x0000224C)
    assert sp_a == sp_b, "Start SP mismatch"
    assert len(emu.events_named("FUN_000032d0")) == 1, "Start did not call FUN_000032d0"
    start_d10_unison = len(emu.events_named("FUN_00004d10"))

    # 2. MIDI Stop 0x2268 -> bl 0xB810
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00002269, 0x0000226C)
    assert sp_a == sp_b, "Stop SP mismatch"
    assert len(emu.events_named("FUN_000030e8")) == 1, "Stop did not call FUN_000030e8"
    assert emu.read_reworkd_sram()["arp_active_note"] == REWORKD_NOTE_NONE, "Stop did not clear arp_active_note"

    # 3. Main Tick 0x2E20 -> bl 0xB818 (deferred Flash commit via CC 118=127)
    emu.call_fn(0x00003AE8, (0, 118, 127))
    assert (emu.read_reworkd_sram()["glob_pending"] & 0x01) == 0x01, "CC 118 did not set glob_pending"
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00002E21, 0x00002E24)
    assert sp_a == sp_b, "Main Tick SP mismatch"
    assert len(emu.events_named("FUN_00004728")) == 1, "Main Tick did not call FUN_00004728"
    assert len(emu.events_named("FUN_00007534")) == 1, "Main Tick did not call FUN_00007534"
    assert (emu.read_reworkd_sram()["glob_pending"] & 0x01) == 0x00, "Main Tick did not clear glob_pending"

    # 4. Touch Key 0x1A50 -> bl 0xB834
    # 4a: ui_mode != 0x00/0x27 -> falls back to FUN_00007d58
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x05)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0003, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b, "Touch Key fallback SP mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 1, "Touch Key did not fall back to FUN_00007d58"
    # Finger-lift 0x0000 in ui_mode 0x05 clears TOUCH_LOCKOUT cleanly before returning to Play
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Key fallback release SP mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 1, "Touch Key release did not fall back to FUN_00007d58"
    assert (emu.read_reworkd_sram()["glob_pending"] & 0x08) == 0, "Finger lift in menu did not clear LOCKOUT"

    # 4a-bis: ui_mode == 0x00 + Arp OFF + Unison -> falls back to FUN_00007d58 without calling reworkd_touch_arp_ingest
    touch_arp_ingest_addr = resolve_elf_symbol("reworkd_touch_arp_ingest")
    emu.call_fn(0x00003AE8, (0, 80, 0))  # ensure arp_cfg bit 0 == 0 (Arp disabled)
    assert (emu.read_reworkd_sram()["arp_cfg"] & 0x01) == 0, "CC 80=0 did not clear arp_cfg bit 0"
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0001, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Key Arp-OFF SP mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 1, "Touch Key Arp-OFF did not fall back to FUN_00007d58"
    assert touch_arp_ingest_addr not in emu.executed_addrs, (
        f"Touch Key Arp-OFF unexpectedly executed reworkd_touch_arp_ingest ({touch_arp_ingest_addr:#010x})"
    )

    # 4b: ui_mode == 0x00 + Arp ON -> ingests keys 0 & 2 (octave=2 -> notes 45, 47)
    emu.call_fn(0x00003AE8, (0, 80, 127))  # re-enable Arp
    emu.call_fn(0x00003AE8, (0, 119, 127))  # flush arp
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    emu.write_u8(RAM_SYNTH_STATE + 0x85, 2)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0005, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Key arp SP mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 0, "Touch Key arp unexpectedly called FUN_00007d58"
    assert emu.read_reworkd_sram()["arp_sorted"][:2] == [45, 47], "Touch Key arp notes mismatch"

    # 4c: Touch Poly3 with Arp OFF (PLy1 + ArPo)
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0861, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 80, 0))   # Arp OFF
    emu.call_fn(0x00003AE8, (0, 14, 30))  # Poly3
    assert emu.read_u8(RAM_EG_STATE + 0x06) == 0x00, "eg[0x06] must start at 0"
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    emu.write_u8(RAM_SYNTH_STATE + 0x85, 2)
    emu.write_u8(RAM_SYNTH_STATE + 0x0F, 0x01)
    emu.clear_trace()
    for mask in (0x0001, 0x0011, 0x0091):
        sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: mask, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b, f"Touch Poly3 SP mismatch on mask {mask:#06x}"
    assert emu.read_reworkd_sram()["vco_notes"] == [45, 49, 52], "Touch Poly3 vco_notes mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 0, "Touch Poly3 unexpectedly called FUN_00007d58"
    assert [e["touch_mask"] for e in emu.events_named("FUN_000053f8")] == [0x0001, 0x0011, 0x0091]
    assert emu.read_u8(RAM_EG_STATE + 0x06) == 0x07, "Touch Poly3 did not open all 3 VCO physical audio gates"
    assert emu.read_u8(RAM_SYNTH_STATE + 0x0F) == 0x01, "Touch Poly3 clobbered front-panel VCO group mask"

    # Hold same mask 0x0091 -> no-op
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0091, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Poly3 hold SP mismatch"
    assert len(emu.events_named("FUN_00007d58")) == 0
    assert len(emu.events_named("FUN_00004d10")) == 0

    # Release Key 4 (0x0081) -> VCO2 off (vco_mask == 0x02)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0081, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Poly3 release key 4 SP mismatch"
    assert emu.read_reworkd_sram()["vco_notes"] == [45, REWORKD_NOTE_NONE, 52]
    assert [e["vco_mask"] for e in emu.events_named("FUN_000044d8")] == [0x02]

    # Release remaining keys (0x0000) -> all VCOs and gates off
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Touch Poly3 release all SP mismatch"
    assert emu.read_reworkd_sram()["vco_notes"] == [REWORKD_NOTE_NONE, REWORKD_NOTE_NONE, REWORKD_NOTE_NONE]
    assert emu.read_u8(RAM_EG_STATE + 0x06) == 0x00

    # Non-play panel modes (ui_mode = 0x05 and 0x27 STEP REC) while still in Poly3 -> fall back to FUN_00007d58
    for non_play_mode in (0x05, 0x27):
        emu.write_u8(RAM_TOUCH_STATE + 0x0F, non_play_mode)
        emu.clear_trace()
        sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0003, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b, f"Touch Poly3 ui_mode={non_play_mode:#04x} fallback SP mismatch"
        assert len(emu.events_named("FUN_00007d58")) == 1, f"ui_mode={non_play_mode:#04x} did not fall back"

    # 4d: BugHunt FUNC + 11 Race A & Race B
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 80, 127))  # Arp ON
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    emu.write_u8(RAM_SYNTH_STATE + 0x85, 2)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0400, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Race A pad 11 press SP mismatch"
    sram_4d = emu.read_reworkd_sram()
    assert sram_4d["arp_count"] == 1, "Race A pad 11 did not enqueue arp note"
    assert (sram_4d["glob_pending"] & 0x80) == 0x80, "Race A PEND_TOUCH_ACTIVE not set"

    # Press FUNC (btn_idx=7, pressed=0x80 (1 << 7), panel+0xA6 = 0x80)
    emu.write_u16(RAM_PANEL_STATE + 0xA6, 0x0080)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
    assert sp_a == sp_b, "Race A FUNC press SP mismatch"
    sram_4d = emu.read_reworkd_sram()
    assert sram_4d["arp_count"] == 0, "Race A FUNC press did not release pad 11"
    assert ((sram_4d["ext_status"] >> 25) & 0x1F) == 0, "Race A ext_held != 0"
    e7ac8 = emu.events_named("FUN_00007ac8")
    assert len(e7ac8) == 1 and e7ac8[0]["btn_idx"] == 7 and e7ac8[0]["pressed"] == 0x80, e7ac8
    assert (sram_4d["glob_pending"] & 0x08) == 0x08, "Race A TOUCH_LOCKOUT not set"

    # Race B: return to ui_mode = 0x00 while Pad 11 (0x0400) is STILL resting -> 0 phantom notes
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0400, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Race B lockout absorb SP mismatch"
    sram_4d = emu.read_reworkd_sram()
    assert sram_4d["arp_count"] == 0, "Race B injected phantom note"
    assert len(emu.events_named("FUN_00007d58")) == 0
    assert emu.read_u16(RAM_TOUCH_STATE + 0x14) == 0x0400, "Race B touch_shadow mismatch"
    assert (sram_4d["glob_pending"] & 0x08) == 0x08, "Race B must keep LOCKOUT while pad 11 is still resting"

    # Lift 0x0000 clears LOCKOUT, then press 0x0001 -> plays immediately
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert (emu.read_reworkd_sram()["glob_pending"] & 0x08) == 0, "Race B lift 0x0000 did not clear LOCKOUT"
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0001, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert emu.read_reworkd_sram()["arp_count"] == 1, "Post-Race-B press 0x0001 did not play"

    # 4e: Removed HOLD REC + TAP PLAY passes through to stock + Latch-on-Play Stop Flush
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 80, 127))  # Arp ON
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_PANEL_STATE + 0xA6, 0x0008)  # REC held
    emu.write_u8(RAM_SYNTH_STATE + 0x60, 1)        # REC armed
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)        # PLAY stopped
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 2, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b, "HOLD REC + TAP PLAY SP mismatch"
    assert len(emu.events_named("FUN_00006230")) == 0, "Removed combo unexpectedly called FUN_00006230"
    assert len(emu.events_named("FUN_00007ac8")) == 1, "HOLD REC + TAP PLAY did not pass through to FUN_00007ac8"
    assert (emu.read_reworkd_sram()["arp_cfg"] & 0x40) == 0, "Removed combo unexpectedly toggled Latch"
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)

    # Stock non-interference: FUNC+PLAY, FUNC+REC, normal PLAY -> all call stock FUN_00007ac8
    for mask_val, btn in ((0x0084, 2), (0x0088, 3), (0x0004, 2)):
        emu.write_u16(RAM_PANEL_STATE + 0xA6, mask_val)
        emu.clear_trace()
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: btn, UC_ARM_REG_R1: 1})
        assert sp_a == sp_b
        assert len(emu.events_named("FUN_00007ac8")) == 1, f"Non-combo mask={mask_val:#06x} skipped FUN_00007ac8"

    # Latch-on-Play stop flush: enable Latch via CC 84=127, playing=1, latch a note, then PLAY stops -> arp_count == 0
    emu.call_fn(0x00003AE8, (0, 84, 127))
    assert (emu.read_reworkd_sram()["arp_cfg"] & 0x40) == 0x40
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 1)
    emu.call_fn(0x00003BFA, (0, 48, 100))
    emu.call_fn(0x00003C18, (0, 48))
    sram_4e = emu.read_reworkd_sram()
    assert sram_4e["arp_count"] == 1 and (sram_4e["arp_div"] & 0x40) == 0x40
    emu.write_u16(RAM_PANEL_STATE + 0xA6, 0x0004)  # normal PLAY tap
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 2, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b
    assert emu.read_u8(RAM_SYNTH_STATE + 0x64) == 0
    assert emu.read_reworkd_sram()["arp_count"] == 0, "Stop via PLAY button did not flush latched notes"

    # Disable Latch via CC 84=0 -> arp_cfg & 0x40 == 0
    emu.call_fn(0x00003AE8, (0, 84, 0))
    assert (emu.read_reworkd_sram()["arp_cfg"] & 0x40) == 0

    # 4f: Removed Arp-Rec-16 -- no auto-start, no 16-step auto-disarm/flush (Wave 2 SoD)
    # (a) Stopped + REC armed + touch does NOT call FUN_00002FB4 (playing stays 0).
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 80, 127))  # Arp ON
    emu.call_fn(0x00003AE8, (0, 81, 0))    # Up
    emu.call_fn(0x00003AE8, (0, 83, 64))   # 1/16 = 6 ticks/step
    emu.write_u8(RAM_SYNTH_STATE + 0x60, 1)        # REC armed
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)        # PLAY stopped
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)     # ui_mode Play
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)  # touch_shadow = 0
    emu.write_u8(RAM_SYNTH_STATE + 0x85, 2)        # touch_octave = 2

    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0001, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b, "Removed Arp-Rec-16 touch SP mismatch"
    assert len(emu.events_named("FUN_00002fb4")) == 0, "Removed auto-start unexpectedly called FUN_00002FB4"
    assert emu.read_u8(RAM_SYNTH_STATE + 0x64) == 0, "Stopped + REC armed + touch unexpectedly started PLAY"
    assert emu.read_u8(RAM_SYNTH_STATE + 0x60) == 1
    sram_4f_a = emu.read_reworkd_sram()
    assert sram_4f_a["arp_count"] == 1, "Touch did not enqueue arp note"
    assert (sram_4f_a["glob_pending"] & 0x04) == 0, "Removed REC state unexpectedly set"

    # (b) Playing + Latch ON + 3-note chord + REC armed + 120 ticks stays latched.
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 80, 127))  # Arp ON
    emu.call_fn(0x00003AE8, (0, 81, 0))    # Up
    emu.call_fn(0x00003AE8, (0, 83, 64))   # 1/16 = 6 ticks/step
    emu.call_fn(0x00003AE8, (0, 84, 127))  # Latch ON
    assert (emu.read_reworkd_sram()["arp_cfg"] & 0x40) == 0x40
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 1)        # PLAY playing
    emu.write_u8(RAM_SYNTH_STATE + 0x60, 1)        # REC armed
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
    for _note in (48, 52, 55):
        emu.call_fn(0x00003BFA, (0, _note, 100))
    for _note in (48, 52, 55):
        emu.call_fn(0x00003C18, (0, _note))
    sram_4f_b = emu.read_reworkd_sram()
    assert sram_4f_b["arp_count"] == 3, "Latch did not hold 3-note chord"
    assert (sram_4f_b["arp_div"] & 0x40) == 0x40

    emu.write_u8(RAM_CLOCK_ENGINE + 0x0E, 1)
    emu.clear_trace()
    for _ in range(120):
        sp_b, sp_a = emu.run_range(
            0x00002D35,
            0x00002D38,
            regs={
                UC_ARM_REG_R4: RAM_CLOCK_ENGINE,
                UC_ARM_REG_R5: 0,
                UC_ARM_REG_R6: RAM_CLOCK_ENGINE,
                UC_ARM_REG_R7: 0,
                UC_ARM_REG_R8: 1,
            },
        )
        assert sp_a == sp_b, "Removed Arp-Rec-16 clock tick SP mismatch"
    assert len(emu.events_named("FUN_00006230")) == 0, "Removed auto-disarm unexpectedly called FUN_00006230"
    assert emu.read_u8(RAM_SYNTH_STATE + 0x60) == 1, "REC disarmed despite removed Arp-Rec-16"
    sram_4f = emu.read_reworkd_sram()
    assert sram_4f["arp_count"] == 3, "Latched chord flushed despite removed Arp-Rec-16"
    assert (sram_4f["glob_pending"] & 0x04) == 0

    # 5. Step TX 0x51AA -> bl 0xB828
    pat = bytearray(256)
    struct.pack_into("<IH", pat, 0x00, 0x00014553, 0x2FB2)
    struct.pack_into("<I", pat, 0xFC, 0x00014553)
    pat[0xD0 + 3] = 99
    emu.uc.mem_write(RAM_ACTIVE_PAT, bytes(pat))
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(
        0x000051AB,
        0x000051AE,
        regs={UC_ARM_REG_R0: 48, UC_ARM_REG_R7: 3},
    )
    assert sp_a == sp_b, "Step TX SP mismatch"
    tx_bytes = [e["byte"] for e in emu.events_named("FUN_00001bcc")]
    assert tx_bytes == [0x90, 48, 99], f"Step TX MIDI bytes={tx_bytes}"

    # 6. VCO Assign 0x53B8 -> bl 0xB82C & EG Note On 0x53D4 -> bl 0xB830
    emu.call_fn(0x00003AE8, (0, 14, 90))   # VB_VOICE_CHORD
    emu.call_fn(0x00003AE8, (0, 15, 0x40)) # Maj7 (4 << 4)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(
        0x000053B9,
        0x000053BC,
        regs={
            UC_ARM_REG_R0: 0,
            UC_ARM_REG_R1: 48 << 8,
            UC_ARM_REG_R2: 3,
            UC_ARM_REG_R4: 0,
            UC_ARM_REG_R5: 0,
            UC_ARM_REG_R6: 1,
            UC_ARM_REG_R7: 48 << 8,
        },
    )
    assert sp_a == sp_b, "VCO Assign SP mismatch"
    assert emu.uc.reg_read(UC_ARM_REG_R0) == 1, "VCO Assign r0 != 1"
    assert emu.read_reworkd_sram()["vco_notes"] == [48, 52, 59], "VCO Assign Maj7 mismatch"

    emu.clear_trace()
    sp_b, sp_a = emu.run_range(
        0x000053D5,
        0x000053D8,
        regs={UC_ARM_REG_R0: 0x07, UC_ARM_REG_R1: 115},
    )
    assert sp_a == sp_b, "EG Note On SP mismatch"
    e4314 = emu.events_named("FUN_00004314")
    assert len(e4314) == 1 and e4314[0]["vco_mask"] == 0x07 and e4314[0]["velocity"] == 115, f"EG Note On={e4314}"
    assert (emu.read_reworkd_sram()["ext_status"] & 0x7F) == 115, "EG Note On ext_status vel mismatch"

    assert start_d10_unison >= 1, (
        f"Start (0x2248) in default Unison mode with Arp ON called FUN_00004d10 {start_d10_unison} times (expected >= 1)"
    )

    return {
        "startStopVerified": True,
        "deferredFlashCommitServiced": True,
        "touchArpNotes": [45, 47],
        "stepTxBytes": tx_bytes,
        "chordMaj7Notes": [48, 52, 59],
        "egNoteOnVel": 115,
    }


def test_emu_07_dsp_isr_fast(emu: Tmpm330Emulator) -> Dict[str, Any]:
    emu.reset_sram()

    preserved_regs = {
        UC_ARM_REG_R1: 0x11112222,
        UC_ARM_REG_R2: RAM_DSP_STATE,
        UC_ARM_REG_R3: 0x33334444,
        UC_ARM_REG_R4: 0x00100000,
        UC_ARM_REG_R5: 0x55556666,
        UC_ARM_REG_R6: 0x66667777,
        UC_ARM_REG_R7: 0x77778888,
        UC_ARM_REG_R8: 0x88889999,
        UC_ARM_REG_R9: 0x9999AAAA,
        UC_ARM_REG_R10: 0xAAAABBBB,
        UC_ARM_REG_R11: 0xBBBBCCCC,
    }

    # 0. Uninitialized SRAM guard (magic == 0x0000, cutoff_cc74 == 0x00)
    assert emu.read_reworkd_sram()["magic"] == 0x0000
    assert emu.read_reworkd_sram()["cutoff_cc74"] == 0x00
    emu.clear_trace()
    emu.write_u32(RAM_DSP_STATE, 0)
    sp_b, sp_a = emu.run_range(
        0x0000A2D9,
        0x0000A2DC,
        regs={**preserved_regs, UC_ARM_REG_R0: 0x00400000},
        sp=0x20001F80,
    )
    assert sp_a == sp_b
    uninit_insns = emu.last_run_insns
    assert uninit_insns <= 20, f"DSP ISR uninit guard took {uninit_insns} insns (> 20)"
    assert emu.read_u32(RAM_DSP_STATE) == 0x00500000
    for r_id, expected in preserved_regs.items():
        actual = emu.uc.reg_read(r_id)
        assert actual == expected, f"Register {r_id} clobbered: {actual:#x} != {expected:#x}"

    # 1. Default bypass (magic == 0x5257, cutoff_cc74 == 0x80, lfo_cutoff_depth == 0)
    emu.call_fn(0x00003AE8, (0, 14, 0))  # lazy init -> cutoff_cc74 = 0x80 (bypass)
    emu.clear_trace()
    emu.write_u32(RAM_DSP_STATE, 0)
    sp_b, sp_a = emu.run_range(
        0x0000A2D9,
        0x0000A2DC,
        regs={**preserved_regs, UC_ARM_REG_R0: 0x00400000},
        sp=0x20001F80,
    )
    assert sp_a == sp_b
    bypass_insns = emu.last_run_insns
    assert bypass_insns <= 25, f"DSP ISR bypass took {bypass_insns} insns (> 25)"
    assert emu.read_u32(RAM_DSP_STATE) == 0x00500000
    for r_id, expected in preserved_regs.items():
        actual = emu.uc.reg_read(r_id)
        assert actual == expected, f"Register {r_id} clobbered: {actual:#x} != {expected:#x}"

    # 2. Active cutoff override (CC 74 = 100 -> +(100-64)<<16 = +0x00240000 -> 0x00740000)
    emu.call_fn(0x00003AE8, (0, 74, 100))
    emu.clear_trace()
    emu.write_u32(RAM_DSP_STATE, 0)
    sp_b, sp_a = emu.run_range(
        0x0000A2D9,
        0x0000A2DC,
        regs={**preserved_regs, UC_ARM_REG_R0: 0x00400000},
        sp=0x20001F80,
    )
    assert sp_a == sp_b
    active_insns = emu.last_run_insns
    assert active_insns <= 45, f"DSP ISR active took {active_insns} insns (> 45)"
    assert emu.read_u32(RAM_DSP_STATE) == 0x00740000
    for r_id, expected in preserved_regs.items():
        actual = emu.uc.reg_read(r_id)
        assert actual == expected, f"Register {r_id} clobbered: {actual:#x} != {expected:#x}"

    # 3. Active CC 74 = 100 + LFO 2.0 modulation (CC 29 = 64, lfo_phase_hi = 192 -> +0x00080000 -> 0x007C0000)
    emu.call_fn(0x00003AE8, (0, 29, 64))
    emu.write_u8(REWORKD_SRAM_BASE + 0x40, 192)
    emu.clear_trace()
    emu.write_u32(RAM_DSP_STATE, 0)
    sp_b, sp_a = emu.run_range(
        0x0000A2D9,
        0x0000A2DC,
        regs={**preserved_regs, UC_ARM_REG_R0: 0x00400000},
        sp=0x20001F80,
    )
    assert sp_a == sp_b
    lfo_active_insns = emu.last_run_insns
    assert lfo_active_insns <= 45, f"DSP ISR LFO active took {lfo_active_insns} insns (> 45)"
    assert emu.read_u32(RAM_DSP_STATE) == 0x007C0000
    for r_id, expected in preserved_regs.items():
        actual = emu.uc.reg_read(r_id)
        assert actual == expected, f"Register {r_id} clobbered: {actual:#x} != {expected:#x}"

    return {
        "uninitPwm": hex(0x00500000),
        "bypassPwm": hex(0x00500000),
        "activePwm": hex(0x00740000),
        "lfoActivePwm": hex(0x007C0000),
        "uninitInsns": uninit_insns,
        "bypassInsns": bypass_insns,
        "activeInsns": active_insns,
        "lfoActiveInsns": lfo_active_insns,
        "maxIsrInsns": max(uninit_insns, bypass_insns, active_insns, lfo_active_insns),
        "regsIntact": True,
    }


def test_emu_08_hardware_protection(emu: Tmpm330Emulator) -> Dict[str, Any]:
    # 1. Verify zero violations across all T-EMU-01..T-EMU-07 runs
    assert len(emu.flash_write_attempts) == 0, f"Unexpected Flash writes: {emu.flash_write_attempts}"
    assert len(emu.sram_overlay_writes) == 0, f"Unexpected SRAM overlay writes: {emu.sram_overlay_writes}"
    assert emu.min_sp > SP_MIN_SAFE_GUARD, f"Stack breached guard: min_sp={emu.min_sp:#x} <= {SP_MIN_SAFE_GUARD:#x}"
    free_stack_bytes = emu.min_sp - SP_MIN_SAFE_GUARD + 896  # SP_MIN_SAFE_GUARD is 896 B below 0x20002000
    stack_used_max = SP_INIT - emu.min_sp

    # 2. Negative probe on isolated emulator: prove Flash write guard actively traps PSoC writes
    probe = Tmpm330Emulator(emu.fw_bytes)
    probe.uc.mem_map(0x00030000, 0x1000, UC_PROT_READ | UC_PROT_EXEC)
    # Thumb: str r0, [r1, #0] (0x6008)
    probe.uc.mem_write(0x00030000, b"\x08\x60\x00\xbf")
    probe.uc.reg_write(UC_ARM_REG_R0, 0xDEADBEEF)
    probe.uc.reg_write(UC_ARM_REG_R1, 0x0000E000)
    trapped = False
    try:
        probe.uc.emu_start(0x00030001, 0x00030004, count=10)
    except UcError as exc:
        if exc.errno == UC_ERR_WRITE_PROT:
            trapped = True
    assert trapped and len(probe.flash_write_attempts) == 1, "PSoC Flash write guard failed to trap"

    return {
        "flashWrites": len(emu.flash_write_attempts),
        "sramOverlayWrites": len(emu.sram_overlay_writes),
        "minSp": hex(emu.min_sp),
        "stackUsedMaxBytes": stack_used_max,
        "stackRemainingAboveGuardBytes": emu.min_sp - SP_MIN_SAFE_GUARD,
        "psocWriteTrapVerified": trapped,
        "freeStackHeadroomBytes": SP_INIT - stack_used_max - (REWORKD_SRAM_BASE + REWORKD_SRAM_SIZE),
    }


def decode_thumb2_branch_target(fw_bytes: bytes, from_addr: int) -> Tuple[int, bool]:
    hw1, hw2 = struct.unpack_from("<HH", fw_bytes, from_addr)
    if (hw1 & 0xF800) != 0xF000:
        raise AssertionError(f"Expected Thumb-2 branch hw1 at {from_addr:#06x}, got {hw1:#06x}")
    if (hw2 & 0xD000) == 0xD000:
        is_link = True
    elif (hw2 & 0xD000) == 0x9000:
        is_link = False
    else:
        raise AssertionError(f"Expected Thumb-2 BL/B.W hw2 at {from_addr:#06x}, got {hw2:#06x}")
    s = (hw1 >> 10) & 1
    imm10 = hw1 & 0x3FF
    j1 = (hw2 >> 13) & 1
    j2 = (hw2 >> 11) & 1
    imm11 = hw2 & 0x7FF
    i1 = (j1 ^ s) ^ 1
    i2 = (j2 ^ s) ^ 1
    offset = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
    if s != 0:
        offset -= 1 << 25
    return (from_addr + 4 + offset), is_link


def test_emu_09_mk2_menu_and_per_memory_save(emu: Tmpm330Emulator) -> Dict[str, Any]:
    # 1. Verify all 18 fixed-slot trampolines (incl. 0x4942 -> 0xB840 and 0x4B58 -> 0xB844)
    expected_trampolines = [
        (0x0868, 0xB800, True),
        (0x08BA, 0xB804, True),
        (0x1FE0, 0xB808, True),
        (0x2248, 0xB80C, True),
        (0x2268, 0xB810, True),
        (0x2D34, 0xB814, True),
        (0x2E20, 0xB818, True),
        (0x3BB6, 0xB81C, True),
        (0x3BFA, 0xB820, False),
        (0x3C18, 0xB824, False),
        (0x51AA, 0xB828, True),
        (0x53B8, 0xB82C, True),
        (0x53D4, 0xB830, True),
        (0x1A50, 0xB834, True),
        (0xA2D8, 0xB838, True),
        (0x1AA8, 0xB83C, True),
        (0x4942, 0xB840, True),
        (0x4B58, 0xB844, True),
    ]
    assert len(expected_trampolines) == 18
    for src_addr, dst_addr, exp_link in expected_trampolines:
        decoded_target, is_link = decode_thumb2_branch_target(emu.fw_bytes, src_addr)
        assert decoded_target == dst_addr and is_link == exp_link, (
            f"Trampoline {src_addr:#06x} -> {decoded_target:#06x} (link={is_link}) != {dst_addr:#06x} (link={exp_link})"
        )

    # 2. Setup SRAM, active pattern M2 (slot 1), TMRB9 4ms tick counter (0x20000214), seq_playing = 1
    emu.reset_sram()
    emu.seed_glob_record(flags=0x0061, midi_ch=0)
    emu.call_fn(0x00003AE8, (0, 14, 0))  # Lazy init -> Unison
    emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)     # ui_mode = Play
    emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)  # touch_shadow = 0
    emu.write_u8(RAM_SYNTH_STATE + 0x5B, 1)        # active_mem_slot = 1 (M2)
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 1)        # seq_playing = 1 (deferred flash guard)
    emu.write_u32(0x20000214, 0)                   # TMRB9 >> 3 == 0

    sentinel_f0_fb = bytes(range(0xA0, 0xAC))
    slot1_f0_fb = bytes(range(0xC0, 0xCC))
    emu.uc.mem_write(RAM_ACTIVE_PAT + 0xF0, sentinel_f0_fb)
    emu.uc.mem_write(RAM_PATTERN_BANK + 1 * 256 + 0xF0, slot1_f0_fb)

    def advance_4ms(delta_4ms: int) -> None:
        emu.write_u32(0x20000214, emu.read_u32(0x20000214) + (delta_4ms << 3))

    def double_tap_func_open() -> None:
        advance_4ms(100)
        emu.clear_trace()
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
        assert sp_a == sp_b
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b
        advance_4ms(20)
        emu.clear_trace()
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
        assert sp_a == sp_b
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b
        assert (emu.read_reworkd_sram()["mk2_flags"] & 0x01) != 0, "Double-tap FUNC did not open menu"

    def seed_slot_m2(slot_idx: int, voice_mode: int, chord_type: int = 0, arp_en: int = 0) -> None:
        e0 = bytearray(16)
        e0[0] = 0x4D  # 'M'
        e0[1] = 0x32  # '2'
        e0[2] = voice_mode
        e0[3] = (chord_type & 0x07) << 2
        e0[4] = 0x01 if arp_en else 0x00
        e0[5] = 3     # VB_ARP_DIV_1_16
        e0[6] = 50    # gate 50%
        e0[12] = 0x5C
        e0[14] = 0x15
        xr = 0
        for b in e0[:15]:
            xr ^= b
        e0[15] = xr
        emu.uc.mem_write(RAM_PATTERN_BANK + slot_idx * 256 + 0xE0, bytes(e0))

    # 3. Double-tap FUNC (btn_idx = 7) at 0x1AA8 with realistic PSoC 1 bit r1 = 0x80
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
    assert sp_a == sp_b
    assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x13, (
        f"Tap #1 FUNC press must drive real stock ui_mode to 0x13, got {emu.read_u8(RAM_TOUCH_STATE + 0x0F):#04x}"
    )
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x00, (
        f"Tap #1 FUNC release must restore real stock ui_mode to 0x00, got {emu.read_u8(RAM_TOUCH_STATE + 0x0F):#04x}"
    )
    tap1_7ac8 = emu.events_named("FUN_00007ac8")
    assert len(tap1_7ac8) == 2, "Tap #1 FUNC did not pass to stock"
    assert [(e["btn_idx"], e["pressed"]) for e in tap1_7ac8] == [(7, 0x80), (7, 0)], tap1_7ac8
    assert (emu.read_reworkd_sram()["mk2_flags"] & 0x02) != 0, "FUNC_ARMED not set after Tap #1"

    advance_4ms(20)  # +20 ticks (80 ms <= 88 ticks)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
    assert sp_a == sp_b
    assert len(emu.events_named("FUN_00007ac8")) == 0, "Tap #2 FUNC press was not swallowed"
    sram = emu.read_reworkd_sram()
    assert (sram["mk2_flags"] & 0x01) != 0, "MENU_OPEN not set on double-tap FUNC"
    led_evs = emu.events_named("FUN_000017fc")
    func_led_evs = [e for e in led_evs if e["a0"] == 3 and e["led_id"] == 0x27]
    step_led_evs = [e for e in led_evs if e["a0"] == 0 and e["led_id"] == 0x21]
    assert len(func_led_evs) == 1 and func_led_evs[0]["enable"] == 1, f"FUNC blink ON missing: {led_evs}"
    assert len(step_led_evs) == 1 and step_led_evs[0]["enable"] == 0, f"STEP MODE LED OFF missing: {led_evs}"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["Mh2 "]

    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert len(emu.events_named("FUN_00007ac8")) == 0, "Tap #2 FUNC release was not swallowed"
    assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x00, "Menu open must leave ui_mode at 0x00"

    # 4. Flow 1: Staged mk2_draft[16], Pad 16 "----", and Hold-to-Peek Pad 4 (>= 75 ticks / 300ms)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0080, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sram_staged = emu.read_reworkd_sram()
    assert sram_staged["mk2_draft"][2] == 1, "Tap Pad 8 did not stage Poly3 in mk2_draft[2]"
    assert sram_staged["voice_mode"] == 0, "Tap Pad 8 mutated live voice_mode before apply!"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["PLy3"]
    assert (emu.events_named("FUN_00001848")[-1]["mask16"] & 0x0080) != 0, "Pad 8 LED not lit"

    # Pad 16 reserved -> "----", zero draft/SRAM mutation
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x8000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["----"]
    assert emu.read_reworkd_sram()["mk2_draft"] == sram_staged["mk2_draft"]
    assert emu.read_reworkd_sram()["voice_mode"] == 0

    # Hold-to-Peek Pad 4 (>= 75 ticks at 0x20000214) -> shows "d 16" without mutating draft or arp_div
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0008, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    advance_4ms(75)  # +75 ticks (300 ms)
    sp_b, sp_a = emu.run_range(0x00002E21, 0x00002E24)  # Main Tick -> reworkd_ui_on_main_tick
    assert sp_a == sp_b
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["d 16"]
    assert (emu.read_reworkd_sram()["mk2_flags"] & 0x10) != 0, "PAD_PEEKED not set"

    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sram_peek = emu.read_reworkd_sram()
    assert (sram_peek["arp_div"] & 0x07) == 3, "Hold-to-Peek Pad 4 mutated arp_div!"
    assert (sram_peek["mk2_draft"][5] & 0x07) == 3, "Hold-to-Peek Pad 4 mutated mk2_draft[5]!"

    # 5. Flow 2: Bar-End Apply (cur_step < mk2_prev_step) via PLAY ("LIVE") and REC ("S M2")
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 1)  # seq_playing = 1
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 5)  # cur_step = 5
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 2, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 2, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sram_play = emu.read_reworkd_sram()
    assert (sram_play["mk2_flags"] & 0x01) == 0, "PLAY did not exit menu"
    assert (sram_play["mk2_flags2"] & 0x04) == 0x04, "PLAY did not queue PEND_BAR_APPLY"
    assert sram_play["voice_mode"] == 0, "PLAY applied before bar wrap!"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["LIVE"]

    # Clock advance step 5 -> 15 (no wrap yet)
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 15)
    sp_b, sp_a = emu.run_range(0x00002D35, 0x00002D38)
    assert sp_a == sp_b
    assert emu.read_reworkd_sram()["voice_mode"] == 0, "Bar apply triggered before wrap!"

    # Clock wrap step 15 -> 0 (cur_step < mk2_prev_step) -> commits Poly3
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 0)
    sp_b, sp_a = emu.run_range(0x00002D35, 0x00002D38)
    assert sp_a == sp_b
    sram_play_done = emu.read_reworkd_sram()
    assert (sram_play_done["mk2_flags2"] & 0x04) == 0
    assert sram_play_done["voice_mode"] == 1, "Bar wrap did not apply Poly3!"

    # Re-open menu, cycle Pad 8 -> "oct " (voice_mode=2), exit with REC while playing (step 5 -> 15 -> 0)
    double_tap_func_open()
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0080, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["oct "]

    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 5)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 3, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b
    sram_after_rec = emu.read_reworkd_sram()
    assert (sram_after_rec["mk2_flags"] & 0x01) == 0, "REC did not exit menu"
    assert (sram_after_rec["mk2_flags2"] & 0x0C) == 0x0C, "REC did not queue PEND_BAR_APPLY|PEND_BAR_SAVE"
    assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xE0, 2)) != b"M2", "REC wrote active_pat before bar wrap!"
    assert (sram_after_rec["glob_pending"] & 0x01) == 0, "REC requested flash save before bar wrap!"
    assert len(emu.events_named("FUN_00007534")) == 0, "REC committed flash while seq_playing == 1"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["S M2"]
    rec_func_off = [e for e in emu.events_named("FUN_000017fc") if e["a0"] == 3 and e["led_id"] == 0x27]
    assert len(rec_func_off) >= 1 and all(e["enable"] == 0 for e in rec_func_off), (
        f"FUNC blink not disabled on REC exit: {rec_func_off}"
    )

    # Step 5 -> 15: still deferred
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 15)
    sp_b, sp_a = emu.run_range(0x00002D35, 0x00002D38)
    assert sp_a == sp_b
    assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xE0, 2)) != b"M2"

    # Step 15 -> 0: bar wrap applies voice_mode=2, writes 0xE0..0xEF, leaves 0xF0..0xFB intact, defers 0x7534
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 0)
    sp_b, sp_a = emu.run_range(0x00002D35, 0x00002D38)
    assert sp_a == sp_b
    sram_rec_wrap = emu.read_reworkd_sram()
    assert (sram_rec_wrap["mk2_flags2"] & 0x0C) == 0
    assert sram_rec_wrap["voice_mode"] == 2
    assert (sram_rec_wrap["glob_pending"] & 0x01) == 0x01, "Bar wrap did not defer flash save while playing"
    assert len(emu.events_named("FUN_00007534")) == 0, "FUN_00007534 called while seq_playing == 1"

    active_e0 = bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xE0, 16))
    slot1_addr = RAM_PATTERN_BANK + 1 * 256
    slot1_e0 = bytes(emu.uc.mem_read(slot1_addr + 0xE0, 16))
    assert active_e0[:2] == b"M2" and active_e0 == slot1_e0, f"M2 block mismatch: active={active_e0!r} slot1={slot1_e0!r}"
    xr = 0
    for b in slot1_e0[:15]:
        xr ^= b
    assert xr == slot1_e0[15], "M2 XOR checksum invalid"
    assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xF0, 12)) == sentinel_f0_fb, "0xF0..0xFB clobbered in active_pat"
    assert bytes(emu.uc.mem_read(slot1_addr + 0xF0, 12)) == slot1_f0_fb, "0xF0..0xFB clobbered in ram_patterns[1]"

    # Stop sequencer -> Main Tick services deferred Flash save
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00002E21, 0x00002E24)
    assert sp_a == sp_b
    assert len(emu.events_named("FUN_00007534")) == 1, "Deferred flash save not serviced when stopped"
    assert (emu.read_reworkd_sram()["glob_pending"] & 0x01) == 0

    # 6. Flow 3 & Flow 4: STEP MODE (btn 1, LED 0x21) Live Apply + 1.5s Timer (94 x 16ms) + Dual FUNC
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 1)  # seq_playing = 1
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 5)
    double_tap_func_open()

    # Toggle STEP MODE ON -> "LIon", LED (0, 0x21, 1), stays open
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 1})
    assert sp_a == sp_b
    sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 0})
    assert sp_a == sp_b
    assert (emu.read_reworkd_sram()["mk2_flags"] & 0x01) != 0, "STEP MODE closed menu"
    assert (emu.read_reworkd_sram()["mk2_flags2"] & 0x01) == 0x01, "LIVE_APPLY not toggled ON"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["LIon"]
    sm_on = [e for e in emu.events_named("FUN_000017fc") if e["a0"] == 0 and e["led_id"] == 0x21]
    assert len(sm_on) == 1 and sm_on[0]["enable"] == 1

    # Toggle STEP MODE OFF -> "LIoF", LED (0, 0x21, 0), then back ON -> "LIon"
    emu.clear_trace()
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 1})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 0})
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["LIoF"]
    sm_off = [e for e in emu.events_named("FUN_000017fc") if e["a0"] == 0 and e["led_id"] == 0x21]
    assert len(sm_off) == 1 and sm_off[0]["enable"] == 0
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 1})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 1, UC_ARM_REG_R1: 0})
    assert (emu.read_reworkd_sram()["mk2_flags2"] & 0x01) == 0x01

    # Edit Pad 8 ("5th ") -> sets LIVE_DIRTY; verify timer threshold 93 vs 94 ticks of 16ms
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0080, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert (emu.read_reworkd_sram()["mk2_flags2"] & 0x02) == 0x02
    assert emu.read_reworkd_sram()["voice_mode"] == 2

    advance_4ms(93 * 4)  # 93 x 16ms (< 94)
    emu.run_range(0x00002E21, 0x00002E24)
    sram_93 = emu.read_reworkd_sram()
    assert (sram_93["mk2_flags2"] & 0x02) == 0x02, "Live apply fired before 94 x 16ms ticks!"
    assert (sram_93["mk2_flags2"] & 0x04) == 0

    advance_4ms(4)  # +1 x 16ms -> 94 x 16ms total
    emu.run_range(0x00002E21, 0x00002E24)
    sram_94 = emu.read_reworkd_sram()
    assert (sram_94["mk2_flags2"] & 0x02) == 0
    assert (sram_94["mk2_flags2"] & 0x04) == 0x04, "PEND_BAR_APPLY not set at 94 x 16ms ticks"
    assert sram_94["voice_mode"] == 2

    # Wrap bar (step 5 -> 15 -> 0) commits voice_mode=3 while staying open
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 15)
    emu.run_range(0x00002D35, 0x00002D38)
    emu.write_u8(RAM_SYNTH_STATE + 0x0C, 0)
    emu.run_range(0x00002D35, 0x00002D38)
    assert emu.read_reworkd_sram()["voice_mode"] == 3
    assert (emu.read_reworkd_sram()["mk2_flags"] & 0x01) != 0

    # Flow 4a: HOLD FUNC + Pad 11 passthrough -> stock FUN_00007ac8 + FUN_00007d58, restores LEDs, stays open
    emu.clear_trace()
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0400, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
    assert [(e["btn_idx"], e["pressed"]) for e in emu.events_named("FUN_00007ac8")] == [(7, 1), (7, 0)]
    assert [e["touch_mask"] for e in emu.events_named("FUN_00007d58")] == [0x0400, 0x0000]
    restored_leds = [(e["a0"], e["led_id"], e["enable"]) for e in emu.events_named("FUN_000017fc")]
    assert (3, 0x27, 1) in restored_leds and (0, 0x21, 1) in restored_leds
    assert len(emu.events_named("FUN_00001848")) >= 1
    assert (emu.read_reworkd_sram()["mk2_flags"] & 0x01) != 0, "HOLD FUNC + Pad 11 exited menu!"

    # Flow 4b: Clean FUNC release -> Literal Undo (reverts voice_mode 3 -> 2 even after Live Apply), exits
    emu.clear_trace()
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
    sram_undo = emu.read_reworkd_sram()
    assert (sram_undo["mk2_flags"] & 0x01) == 0, "Clean FUNC release did not exit menu"
    assert sram_undo["voice_mode"] == 2, f"Clean FUNC release did not undo Live Apply: {sram_undo['voice_mode']}"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["Undo"]

    # 7. Flow 5: MEMORY. Clean tap "rLd " restores the LIVE snapshot taken at menu open (never ram_bank),
    #    HOLD+Pad1..8 is DISABLED ("----", nothing mutates), HOLD+Pad9..16 imports "I M5" - all stay open
    seed_slot_m2(3, voice_mode=4, chord_type=2, arp_en=1)  # M4 -> Chord
    seed_slot_m2(4, voice_mode=5, chord_type=4, arp_en=0)  # M5 -> VCO_CYCLE
    pat_notes_m5 = bytes([(0x55 + i) & 0xFF for i in range(0xE0)])
    emu.uc.mem_write(RAM_PATTERN_BANK + 4 * 256, pat_notes_m5)
    pat_notes_active = bytes([(0x22 + i) & 0xFF for i in range(0xE0)])
    emu.uc.mem_write(RAM_ACTIVE_PAT, pat_notes_active)
    emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)  # stopped

    # The live engine (Multi3Ch = 6) must differ from the ACTIVE bank slot (slot 1 holds Octave = 2 after
    # the REC flow): otherwise rLd from ram_bank vs. from the live snapshot would be indistinguishable.
    emu.call_fn(0x00003AE8, (0, 14, 127))
    assert emu.read_reworkd_sram()["voice_mode"] == 6
    assert emu.read_u8(slot1_addr + 0xE2) == 2, "active bank slot must hold a different voice_mode"
    slot1_bank_before = bytes(emu.uc.mem_read(slot1_addr, 256))

    double_tap_func_open()
    # Way 1: tap Pad 8 -> wraps 6 -> 0 ("UnIS"), then clean MEMORY release -> "rLd " back to live 6, stays open
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0080, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    assert emu.read_reworkd_sram()["mk2_draft"][2] == 0
    emu.clear_trace()
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 1})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 0})
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["rLd "]
    sram_rld = emu.read_reworkd_sram()
    assert sram_rld["mk2_draft"][2] == 6, "rLd must restore the live snapshot (6), not ram_bank slot 1 (2)"
    assert sram_rld["mk2_draft"] == sram_rld["mk2_undo_snap"]
    assert bytes(emu.uc.mem_read(slot1_addr, 256)) == slot1_bank_before
    assert (sram_rld["mk2_flags"] & 0x01) != 0

    # Way 2: HOLD MEMORY + Pad 4 is DISABLED: "----", no stock load call, nothing mutates, release is silent
    emu.clear_trace()
    sram_raw_before = bytes(emu.uc.mem_read(REWORKD_SRAM_BASE, REWORKD_SRAM_SIZE))
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 1})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0008, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 0})
    assert len(emu.events_named("FUN_00006094")) == 0, "HOLD MEMORY + Pad 1..8 must not call the stock load"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["----"], "MEMORY release after a combo must not draw rLd"
    assert len(emu.events_named("FUN_00001848")) == 0
    assert bytes(emu.uc.mem_read(REWORKD_SRAM_BASE, REWORKD_SRAM_SIZE)) == sram_raw_before
    sram_m4 = emu.read_reworkd_sram()
    assert sram_m4["voice_mode"] == 6 and sram_m4["mk2_draft"][2] == 6
    assert emu.read_u8(RAM_SYNTH_STATE + 0x5B) == 1
    assert (sram_m4["mk2_flags"] & 0x01) != 0

    # Way 3: HOLD MEMORY + Pad 13 (k=12 -> slot 4) -> import ONLY 0xE0..0xEF ("I M5"), notes intact, stays open
    emu.uc.mem_write(RAM_ACTIVE_PAT, pat_notes_active)
    emu.clear_trace()
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 1})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x1000, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 0, UC_ARM_REG_R1: 0})
    assert len(emu.events_named("FUN_00006094")) == 0, "Import settings unexpectedly called FUN_00006094"
    assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["I M5"]
    sram_im5 = emu.read_reworkd_sram()
    assert sram_im5["mk2_draft"][2] == 5
    assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 0xE0)) == pat_notes_active, "Import M5 clobbered pattern notes!"
    assert (sram_im5["mk2_flags"] & 0x01) != 0

    # Exit via PLAY while stopped -> immediate commit of M5 settings (voice_mode=5)
    emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 2, UC_ARM_REG_R1: 1})
    assert emu.read_reworkd_sram()["voice_mode"] == 5

    # 8. Switch to Unison, then execute 0x4B58 -> 0xB844 load hook to restore M2 (voice_mode=2) cleanly
    emu.call_fn(0x00003AE8, (0, 14, 0))  # Unison
    assert emu.read_reworkd_sram()["voice_mode"] == 0
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(
        0x00004B59,
        0x00004B5C,
        regs={UC_ARM_REG_R0: RAM_ACTIVE_PAT, UC_ARM_REG_R1: slot1_addr, UC_ARM_REG_R2: 256},
    )
    assert sp_a == sp_b, "0x4B58 load hook SP mismatch"
    assert 0x0000B844 in emu.executed_addrs, "0x4B58 did not jump to 0xB844"
    assert emu.read_reworkd_sram()["voice_mode"] == 2, "0x4B58 load hook did not restore Octave (2)"

    # 9. Switch to Multi-3Ch, then execute 0x4942 -> 0xB840 save hook into slot 2
    emu.call_fn(0x00003AE8, (0, 14, 127))  # Multi-3Ch (6)
    slot2_addr = RAM_PATTERN_BANK + 2 * 256
    emu.clear_trace()
    sp_b, sp_a = emu.run_range(
        0x00004943,
        0x00004946,
        regs={UC_ARM_REG_R0: slot2_addr, UC_ARM_REG_R1: RAM_ACTIVE_PAT, UC_ARM_REG_R2: 256},
    )
    assert sp_a == sp_b, "0x4942 save hook SP mismatch"
    assert 0x0000B840 in emu.executed_addrs, "0x4942 did not jump to 0xB840"
    slot2_e0 = bytes(emu.uc.mem_read(slot2_addr + 0xE0, 16))
    assert slot2_e0[:2] == b"M2" and slot2_e0[2] == 6, f"0x4942 save hook failed: {slot2_e0!r}"

    return {
        "trampolineCount": len(expected_trampolines),
        "menuOpenedDoubleTap": True,
        "stagedDraftVerified": True,
        "barEndApplyVerified": True,
        "stepModeLiveApplyVerified": True,
        "dualFuncVerified": True,
        "threeWayMemoryVerified": True,
        "holdPeekNoMutation": True,
        "m2SaveHex": slot1_e0.hex(),
        "loadHook0x4b58RestoredVoiceMode": 2,
        "saveHook0x4942VoiceMode": slot2_e0[2],
    }


class Mk2Rig:
    """Drives the REAL Thumb-2 Mk2 Menu Pro hooks (0x1AA8 button, 0x1A50 touch, 0x2E20 main tick, 0x2D34 clock)."""

    def __init__(self, emu: Tmpm330Emulator, playing: int = 1, step: int = 5, slot: int = 1) -> None:
        self.emu = emu
        emu.reset_sram()
        emu.seed_glob_record(flags=GLOB_DEFAULT_FLAGS, midi_ch=0)
        emu.call_fn(0x00003AE8, (0, 14, 0))  # lazy init -> Unison
        emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
        emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
        emu.write_u8(RAM_SYNTH_STATE + 0x5B, slot)
        emu.write_u8(RAM_SYNTH_STATE + 0x64, playing)
        emu.write_u8(RAM_SYNTH_STATE + 0x0C, step)
        emu.write_u32(0x20000214, 0)
        emu.clear_trace()

    def advance(self, delta_4ms: int) -> None:
        self.emu.write_u32(0x20000214, self.emu.read_u32(0x20000214) + (delta_4ms << 3))

    def button(self, idx: int, pressed: int) -> None:
        sp_b, sp_a = self.emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: idx, UC_ARM_REG_R1: pressed})
        assert sp_a == sp_b

    def touch(self, mask: int) -> None:
        sp_b, sp_a = self.emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: mask, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b

    def poll(self) -> None:
        sp_b, sp_a = self.emu.run_range(0x00002E21, 0x00002E24)
        assert sp_a == sp_b

    def clock(self) -> None:
        sp_b, sp_a = self.emu.run_range(0x00002D35, 0x00002D38)
        assert sp_a == sp_b

    def set_step(self, step: int) -> None:
        self.emu.write_u8(RAM_SYNTH_STATE + 0x0C, step)

    def set_playing(self, playing: int) -> None:
        self.emu.write_u8(RAM_SYNTH_STATE + 0x64, playing)

    def set_live_voice(self, cc_val: int) -> None:
        self.emu.call_fn(0x00003AE8, (0, 14, cc_val))

    def sram(self) -> Dict[str, Any]:
        return self.emu.read_reworkd_sram()

    def raw_sram(self) -> bytes:
        return bytes(self.emu.uc.mem_read(REWORKD_SRAM_BASE, REWORKD_SRAM_SIZE))

    def str4(self) -> List[str]:
        return [e["str4"] for e in self.emu.events_named("FUN_00001054")]

    def stock_buttons(self) -> List[Tuple[int, int]]:
        return [(e["btn_idx"], e["pressed"]) for e in self.emu.events_named("FUN_00007ac8")]

    def stock_touches(self) -> List[int]:
        return [e["touch_mask"] for e in self.emu.events_named("FUN_00007d58")]

    def open_menu(self) -> None:
        self.advance(100)
        self.button(7, 0x80)
        self.button(7, 0)
        self.advance(15)
        self.button(7, 0x80)
        self.button(7, 0)
        assert (self.sram()["mk2_flags"] & 0x01) != 0, "double-tap FUNC did not open the Mk2 menu"

    def tap_pad(self, pad_0_15: int) -> None:
        self.touch(1 << pad_0_15)
        self.touch(0)

    def mem_hold_pad(self, pad_0_15: int) -> None:
        self.button(0, 1)
        self.touch(1 << pad_0_15)
        self.touch(0)
        self.button(0, 0)

    def bank_addr(self, slot: int) -> int:
        return RAM_PATTERN_BANK + slot * 256

    def seed_block(self, slot: int, block: bytes) -> None:
        assert len(block) == 16
        self.emu.uc.mem_write(self.bank_addr(slot) + 0xE0, block)


def m2_block(voice_mode: int, chord_type: int = 0, arp_en: int = 0, gate: int = 50, swing: int = 0,
             lfo_cfg: int = 0, cutoff: int = 0, seal: bool = True) -> bytes:
    e0 = bytearray(16)
    e0[0] = 0x4D
    e0[1] = 0x32
    e0[2] = voice_mode & 0xFF
    e0[3] = (chord_type & 0x07) << 2
    e0[4] = 0x01 if arp_en else 0x00
    e0[5] = 3
    e0[6] = gate & 0xFF
    e0[7] = swing & 0xFF
    e0[8] = lfo_cfg & 0xFF
    e0[9] = cutoff & 0xFF
    e0[12] = 0x5C
    e0[14] = 0x15
    xr = 0
    for b in e0[:15]:
        xr ^= b
    e0[15] = xr if seal else (xr ^ 0x01)
    return bytes(e0)


# Mk2 defaults for GLOB flags 0x0061 (reworkd bits 8..15 == 0): independent literal from the spec.
MK2_GLOB_DEFAULT_BLOCK = bytes([0x4D, 0x32, 0x00, 0x00, 0x00, 0x03, 0x32, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x5C, 0x00, 0x15, 0x07])


def test_emu_10_mk2_menu_pro_bad_paths(emu: Tmpm330Emulator) -> Dict[str, Any]:
    """Real-binary (Thumb-2) bad/happy paths for the Mk2 Menu Pro rework: pending reopen, MEMORY rework,
    import fallbacks, PLAY/REC with FUNC held, literal Undo after Live Apply / import."""
    results: List[Dict[str, Any]] = []
    failures: List[str] = []

    def run(name: str, fn: Callable[[], None]) -> None:
        try:
            fn()
            results.append({"scenario": name, "status": "PASS"})
        except Exception as exc:  # noqa: BLE001 - collected and re-raised below with full evidence
            results.append({"scenario": name, "status": "FAIL", "error": f"{type(exc).__name__}: {exc}"})
            failures.append(f"{name}: {type(exc).__name__}: {exc}")

    # ---- S0a: cold boot (magic == 0) double-tap FUNC must bootstrap and open the menu ------------------
    def sc_cold_boot_double_tap_func() -> None:
        emu.reset_sram()
        emu.seed_glob_record(flags=GLOB_DEFAULT_FLAGS, midi_ch=0)
        assert emu.read_reworkd_sram()["magic"] == 0x0000, "cold boot precondition: REWORKD magic must be 0"
        emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)     # ui_mode = Play
        emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)  # touch_shadow = 0
        emu.write_u32(0x20000214, 0)                   # TMRB9 4ms tick = 0
        emu.clear_trace()
        # Deliberately NO 0x3AE8 lazy-init: 0x1AA8 must cold-bootstrap REWORKD SRAM by itself.
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
        assert sp_a == sp_b, "cold-boot FUNC tap-1 press SP mismatch"
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b, "cold-boot FUNC tap-1 release SP mismatch"
        emu.write_u32(0x20000214, 20 << 3)             # +20 ticks (80 ms <= 88 ticks)
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0x80})
        assert sp_a == sp_b, "cold-boot FUNC tap-2 press SP mismatch"
        sp_b, sp_a = emu.run_range(0x00001AA9, 0x00001AAC, regs={UC_ARM_REG_R0: 7, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b, "cold-boot FUNC tap-2 release SP mismatch"
        s = emu.read_reworkd_sram()
        assert s["magic"] == REWORKD_SRAM_MAGIC, (
            f"cold-boot double-tap did not initialise REWORKD SRAM magic: {s['magic']:#06x}"
        )
        assert (s["mk2_flags"] & 0x01) != 0, "cold-boot double-tap did not open the Mk2 menu"
        assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x00, (
            f"cold-boot menu must leave ui_mode at 0x00, got {emu.read_u8(RAM_TOUCH_STATE + 0x0F):#04x}"
        )
        assert [e["str4"] for e in emu.events_named("FUN_00001054")] == ["Mh2 "], (
            f"cold-boot menu did not render 'Mh2 ': {[e['str4'] for e in emu.events_named('FUN_00001054')]}"
        )

    run("cold_boot_double_tap_func", sc_cold_boot_double_tap_func)

    # ---- S0b: real-silicon FUNC + Pad outside the menu must not arm a double tap -----------------------
    def sc_func_pad_outside_menu_no_arm() -> None:
        rig = Mk2Rig(emu, playing=1, step=5, slot=1)
        emu.clear_trace()
        rig.button(7, 0x80)
        assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x13, (
            f"FUNC press must run real stock ui_mode -> 0x13, got {emu.read_u8(RAM_TOUCH_STATE + 0x0F):#04x}"
        )
        rig.touch(0x0400)
        rig.button(7, 0)
        assert emu.read_u8(RAM_TOUCH_STATE + 0x0F) == 0x00, (
            f"FUNC release must restore ui_mode -> 0x00, got {emu.read_u8(RAM_TOUCH_STATE + 0x0F):#04x}"
        )
        assert rig.stock_buttons() == [(7, 0x80), (7, 0)], rig.stock_buttons()
        s = rig.sram()
        assert (s["mk2_flags"] & 0x02) == 0, "FUNC + Pad outside menu must leave FUNC_ARMED == 0"
        assert (s["mk2_flags"] & 0x01) == 0, "FUNC + Pad outside menu must not open the Mk2 menu"

    run("func_pad_outside_menu_no_arm", sc_func_pad_outside_menu_no_arm)

    # ---- S1: reopen with PEND_BAR_APPLY / PEND_BAR_SAVE pending (PLAY|REC x playing|stopped) ----------
    def sc_reopen(is_rec: int, stopped: int) -> None:
        rig = Mk2Rig(emu, playing=1, step=5, slot=2)
        notes = bytes((0x40 + (i & 0x3F)) for i in range(0xE0))
        emu.uc.mem_write(RAM_ACTIVE_PAT, notes)
        rig.open_menu()
        rig.tap_pad(7)    # Poly3 staged
        rig.tap_pad(13)   # dual env staged
        btn = 3 if is_rec else 2
        rig.button(btn, 1)
        rig.button(btn, 0)
        s = rig.sram()
        assert (s["mk2_flags"] & 0x01) == 0 and (s["mk2_flags2"] & 0x04) != 0
        assert bool(s["mk2_flags2"] & 0x08) == bool(is_rec)
        assert s["voice_mode"] == 0, "queued apply must not have been applied yet"
        if stopped:
            rig.set_playing(0)  # stopped, but no clock tick / main poll served
        emu.clear_trace()
        rig.open_menu()     # reopen BEFORE the bar end
        s = rig.sram()
        assert s["voice_mode"] == 1 and (s["lfo_cfg"] & 0x40) != 0, "pending draft not committed on reopen"
        assert s["mk2_undo_snap"][2] == 1 and (s["mk2_undo_snap"][8] & 0x40) != 0
        assert s["mk2_draft"] == s["mk2_undo_snap"]
        assert (s["mk2_flags2"] & 0x0C) == 0 and s["mk2_pending_slot"] == 0xFF
        assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 0xE0)) == notes
        if is_rec:
            active_e0 = bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xE0, 16))
            slot2_e0 = bytes(emu.uc.mem_read(rig.bank_addr(2) + 0xE0, 16))
            assert active_e0[:2] == b"M2" and active_e0[2] == 1 and active_e0 == slot2_e0
            xr = 0
            for b in active_e0[:15]:
                xr ^= b
            assert xr == active_e0[15]
            assert (s["glob_pending"] & 0x01) != 0, "REC reopen must request the (deferred) flash save"
            if not stopped:
                assert len(emu.events_named("FUN_00007534")) == 0, "flash committed while playing"
                rig.set_playing(0)
            rig.poll()
            assert len(emu.events_named("FUN_00007534")) == 1, "deferred flash not serviced after stop"
        else:
            assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT + 0xE0, 2)) != b"M2"
            assert (s["glob_pending"] & 0x01) == 0
            rig.poll()
            assert len(emu.events_named("FUN_00007534")) == 0

    for is_rec in (0, 1):
        for stopped in (0, 1):
            run(f"reopen_pending_{'rec' if is_rec else 'play'}_{'stopped' if stopped else 'playing'}",
                lambda a=is_rec, b=stopped: sc_reopen(a, b))

    # ---- S2: HOLD MEMORY + Pad 1..8 is disabled (all eight pads) ---------------------------------------
    def sc_mem_disabled() -> None:
        rig = Mk2Rig(emu, playing=0, step=0, slot=1)
        for k in range(8):
            rig.seed_block(k, m2_block(k % 7, chord_type=k % 5, arp_en=k & 1))
        notes = bytes((0x30 + i) & 0xFF for i in range(0xE0))
        emu.uc.mem_write(RAM_ACTIVE_PAT, notes)
        rig.set_live_voice(127)  # live Multi3Ch
        rig.open_menu()
        rig.tap_pad(0)           # draft differs from live
        bank_before = bytes(emu.uc.mem_read(RAM_PATTERN_BANK, 8 * 256))
        raw_before = rig.raw_sram()
        for k in range(8):
            emu.clear_trace()
            rig.mem_hold_pad(k)
            assert rig.str4() == ["----"], f"pad {k + 1}: {rig.str4()}"
            assert len(emu.events_named("FUN_00006094")) == 0, "stock memory load must never be called"
            assert len(emu.events_named("FUN_00001848")) == 0, "disabled combo must not redraw step LEDs"
            assert rig.stock_buttons() == [] and rig.stock_touches() == []
            assert rig.raw_sram() == raw_before, f"pad {k + 1} mutated SRAM"
        assert bytes(emu.uc.mem_read(RAM_PATTERN_BANK, 8 * 256)) == bank_before
        assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 0xE0)) == notes
        assert emu.read_u8(RAM_SYNTH_STATE + 0x5B) == 1
        s = rig.sram()
        assert (s["mk2_flags2"] & 0x30) == 0 and (s["mk2_flags"] & 0x01) != 0 and s["voice_mode"] == 6

    run("memory_pad1_8_disabled", sc_mem_disabled)

    # ---- S3: rLd restores the LIVE state captured at open, not ram_bank ---------------------------------
    def sc_rld_live() -> None:
        rig = Mk2Rig(emu, playing=0, step=0, slot=1)
        rig.seed_block(1, m2_block(2))   # active bank slot = Octave
        rig.set_live_voice(127)          # live = Multi3Ch (6)
        rig.open_menu()
        rig.tap_pad(7)                   # 6 -> wraps to 0
        assert rig.sram()["mk2_draft"][2] == 0
        emu.clear_trace()
        rig.button(0, 1)
        rig.button(0, 0)
        s = rig.sram()
        assert rig.str4() == ["rLd "]
        assert s["mk2_draft"][2] == 6 and s["mk2_draft"] == s["mk2_undo_snap"]
        assert emu.read_u8(rig.bank_addr(1) + 0xE2) == 2 and s["voice_mode"] == 6
        leds = emu.events_named("FUN_00001848")
        assert leds and (leds[-1]["mask16"] & 0x0080) != 0 and (leds[-1]["mask16"] & 0x0001) == 0
        assert (s["mk2_flags"] & 0x01) != 0

    run("rld_from_live_snapshot", sc_rld_live)

    # ---- S4: import (Pad 9..16) with valid / invalid / corrupt / out-of-range slots ----------------------
    def sc_import() -> None:
        rig = Mk2Rig(emu, playing=0, step=0, slot=0)
        valid5 = m2_block(5, chord_type=4)
        rig.seed_block(4, valid5)                                   # pad 13 -> I M5
        rig.seed_block(5, b"SE" + bytes(14))                         # pad 14: no 'M','2' header
        rig.seed_block(6, m2_block(3, seal=False))                  # pad 15: XOR corrupt
        rig.seed_block(7, b"MX" + bytes(14))                         # pad 16: header 'M','X'
        rig.seed_block(2, m2_block(9, gate=0, swing=200, cutoff=255))  # pad 11: raw out-of-range bytes
        notes = bytes((0x70 + i) & 0xFF for i in range(0xE0))
        emu.uc.mem_write(RAM_ACTIVE_PAT, notes)
        rig.open_menu()
        live_before = rig.sram()["voice_mode"]
        for pad, label, expected in (
            (12, "I M5", valid5),
            (13, "I M6", MK2_GLOB_DEFAULT_BLOCK),
            (14, "I M7", MK2_GLOB_DEFAULT_BLOCK),
            (15, "I M8", MK2_GLOB_DEFAULT_BLOCK),
        ):
            emu.clear_trace()
            rig.mem_hold_pad(pad)
            assert rig.str4() == [label], f"pad {pad + 1}: {rig.str4()}"
            assert bytes(rig.sram()["mk2_draft"]) == expected, f"pad {pad + 1}: draft {bytes(rig.sram()['mk2_draft']).hex()}"
            assert rig.sram()["voice_mode"] == live_before
            assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 0xE0)) == notes
            assert len(emu.events_named("FUN_00006094")) == 0
        # Out-of-range slot: raw draft keeps 9, the commit clamps the live engine.
        emu.clear_trace()
        rig.mem_hold_pad(10)
        assert rig.str4() == ["I M3"] and rig.sram()["mk2_draft"][2] == 9
        rig.button(2, 1)
        rig.button(2, 0)
        s = rig.sram()
        assert s["voice_mode"] == 0 and s["arp_gate"] == 5 and s["seq_swing"] == 127 and s["lfo_cutoff_depth"] == 127
        assert bytes(emu.uc.mem_read(RAM_ACTIVE_PAT, 0xE0)) == notes

    run("import_valid_invalid_corrupt_out_of_range", sc_import)

    # ---- S5: PLAY / REC pressed while FUNC is held ------------------------------------------------------
    def sc_func_held_exit(exit_btn: int) -> None:
        # DEF-MK2-01: FUNC-down is swallowed in the menu, so the stock must see NO FUNC traffic at all.
        rig = Mk2Rig(emu, playing=1, step=5, slot=1)
        rig.open_menu()
        rig.tap_pad(7)
        emu.clear_trace()
        rig.button(7, 0x80)
        rig.button(exit_btn, 1)
        assert (rig.sram()["mk2_flags"] & 0x01) == 0
        rig.button(7, 0)
        orphans = rig.stock_buttons()
        assert orphans == [], f"DEF-MK2-01: stock saw FUNC traffic it never saw pressed: {orphans}"
        assert (rig.sram()["mk2_flags"] & 0x02) == 0, "DEF-MK2-01: orphan FUNC release armed a double tap"

    run("func_held_then_play_no_orphan_release", lambda: sc_func_held_exit(2))
    run("func_held_then_rec_no_orphan_release", lambda: sc_func_held_exit(3))

    def sc_func_pass_rec_balanced() -> None:
        rig = Mk2Rig(emu, playing=1, step=5, slot=1)
        rig.open_menu()
        rig.tap_pad(7)
        emu.clear_trace()
        rig.button(7, 0x80)
        rig.touch(0x0400)    # FUNC_PASS: stock press (7, 1) from reworkd_mk2_handle_touch_ex + forwarded touch
        rig.touch(0x0400)    # second event with PASS already active
        rig.button(3, 1)     # REC exits
        assert (rig.sram()["mk2_flags"] & 0x01) == 0 and rig.str4()[-1] == "S M2"
        rig.button(7, 0)
        assert rig.stock_buttons() == [(7, 1), (7, 0)], rig.stock_buttons()
        assert rig.stock_touches() == [0x0400, 0x0400]

    run("func_pass_then_rec_press_release_balanced", sc_func_pass_rec_balanced)

    # ---- S6: literal Undo after Live Apply and after an import -------------------------------------------
    def sc_undo_literal() -> None:
        rig = Mk2Rig(emu, playing=1, step=5, slot=1)
        rig.seed_block(4, m2_block(4, chord_type=4))
        rig.set_live_voice(127)  # live Multi3Ch (6) before opening
        rig.open_menu()
        rig.button(1, 1)
        rig.button(1, 0)         # STEP MODE ON
        rig.mem_hold_pad(12)     # import M5 (Chord)
        assert (rig.sram()["mk2_flags2"] & 0x02) != 0
        rig.advance(94 * 4)
        rig.poll()
        assert (rig.sram()["mk2_flags2"] & 0x04) != 0
        rig.set_step(15)
        rig.clock()
        rig.set_step(0)
        rig.clock()
        assert rig.sram()["voice_mode"] == 4, "Live Apply did not commit the imported Chord"
        emu.clear_trace()
        rig.button(7, 0x80)
        rig.button(7, 0)
        s = rig.sram()
        assert (s["mk2_flags"] & 0x01) == 0 and rig.str4() == ["Undo"]
        assert s["voice_mode"] == 6, "Undo must restore the pre-menu snapshot (6)"
        assert s["mk2_flags2"] == 0x01 and s["mk2_pending_slot"] == 0xFF
        # Nothing may be re-applied later (the queued Live Apply was withdrawn by Undo).
        rig.set_step(15)
        rig.clock()
        rig.set_step(0)
        rig.clock()
        assert rig.sram()["voice_mode"] == 6

    run("undo_literal_after_live_apply_and_import", sc_undo_literal)

    def sc_live_apply_stopped_immediate() -> None:
        rig = Mk2Rig(emu, playing=0, step=0, slot=1)
        rig.open_menu()
        rig.button(1, 1)
        rig.button(1, 0)
        rig.tap_pad(7)
        rig.advance(93 * 4)
        rig.poll()
        assert rig.sram()["voice_mode"] == 0
        rig.advance(4)
        rig.poll()
        assert rig.sram()["voice_mode"] == 1 and (rig.sram()["mk2_flags"] & 0x01) != 0

    run("live_apply_stopped_commits_at_94", sc_live_apply_stopped_immediate)

    if failures:
        raise AssertionError("T-EMU-10 sub-scenario failures: " + " | ".join(failures))
    return {"subScenarios": len(results), "results": results}


def test_emu_11_real_silicon_post_exit_leds_7seg_flash(emu: Tmpm330Emulator) -> Dict[str, Any]:
    """Real-Silicon (Thumb-2) post-exit LEDs, 7-Seg timed overlay, Step Mode LED, and Flash 0x7534 integrity."""
    results: List[Dict[str, Any]] = []
    failures: List[str] = []

    def run(name: str, fn: Callable[[], None]) -> None:
        try:
            fn()
            results.append({"scenario": name, "status": "PASS"})
        except Exception as exc:  # noqa: BLE001 - collected and re-raised below with full evidence
            results.append({"scenario": name, "status": "FAIL", "error": f"{type(exc).__name__}: {exc}"})
            failures.append(f"{name}: {type(exc).__name__}: {exc}")

    def b1_no_stuck_mem_slot_blink() -> None:
        sub_errs: List[str] = []
        for exit_label, exit_btn in (("FUNC_Undo", 7), ("PLAY_LIVE", 2)):
            rig = Mk2Rig(emu, playing=0, step=0, slot=1)
            emu.write_u8(RAM_SYNTH_STATE + 0x5E, 0x00)
            emu.write_u32(0x20000370, 0)
            rig.open_menu()
            rig.tap_pad(7)
            rig.button(exit_btn, 0x80 if exit_btn == 7 else 1)
            rig.button(exit_btn, 0)
            assert (rig.sram()["mk2_flags"] & 0x01) == 0, f"{exit_label} did not exit menu"
            blink_word = emu.read_u32(0x20000370)
            if blink_word != 0:
                sub_errs.append(f"mode=0x00/{exit_label}: led_words[4](0x20000370)={blink_word:#010x} != 0")

        for exit_label, exit_btn in (("FUNC_Undo", 7), ("PLAY_LIVE", 2)):
            rig = Mk2Rig(emu, playing=0, step=0, slot=1)
            emu.write_u16(RAM_ACTIVE_PAT + 0x10, 0x0F0F)
            emu.write_u32(0x20000370, 0)
            rig.open_menu()
            rig.tap_pad(7)
            emu.write_u8(RAM_SYNTH_STATE + 0x5E, 0x15)
            rig.button(exit_btn, 0x80 if exit_btn == 7 else 1)
            rig.button(exit_btn, 0)
            assert (rig.sram()["mk2_flags"] & 0x01) == 0, f"step_mode/{exit_label} did not exit menu"
            blink_word = emu.read_u32(0x20000370)
            step_word = emu.read_u32(0x20000360) & 0xFFFF
            if blink_word != 0:
                sub_errs.append(f"mode=0x15/{exit_label}: led_words[4](0x20000370)={blink_word:#010x} != 0")
            if step_word == 0x00FF:
                sub_errs.append(f"mode=0x15/{exit_label}: led_words[0](0x20000360) stuck at 0x00FF")

        if sub_errs:
            raise AssertionError("; ".join(sub_errs))

    run("B1_no_stuck_mem_slot_blink", b1_no_stuck_mem_slot_blink)

    def b2_flash_7534_preserves_slot0_and_rec_led() -> None:
        rig = Mk2Rig(emu, playing=0, step=0, slot=1)
        pat0_seed = b"SE" + bytes(((0x11 + i * 7) & 0xFF) for i in range(254))
        emu.uc.mem_write(RAM_PATTERN_BANK, pat0_seed)
        # Ensure FUN_00007534 sees sVar7 != 0 (glob_dirty = 1: saved flags != cached flags).
        emu.write_u16(RAM_GLOB_CACHE + 0x18, emu.read_u16(RAM_GLOB_CACHE + 0x14) ^ 0x0001)
        emu.write_u8(RAM_SYNTH_STATE + 0x60, 0)  # rec_armed = 0
        emu.write_u8(RAM_SYNTH_STATE + 0x64, 0)  # playing = 0
        rig.open_menu()
        rig.tap_pad(7)
        emu.clear_trace()
        rig.button(3, 1)
        rig.button(3, 0)
        rig.poll()
        assert len(emu.events_named("FUN_00007534")) >= 1, "FUN_00007534 did not execute after REC exit + poll()"

        sub_errs: List[str] = []
        slot0_after = bytes(emu.uc.mem_read(RAM_PATTERN_BANK, 256))
        if slot0_after != pat0_seed:
            diff_cnt = sum(1 for a, b in zip(pat0_seed, slot0_after) if a != b)
            sub_errs.append(
                f"ram_patterns[0](0x200012B4) clobbered ({diff_cnt}/256 B changed, head={slot0_after[:12].hex()})"
            )
        rec_led_bit = (emu.read_u32(0x20000364) >> 3) & 1
        if rec_led_bit != 0:
            sub_errs.append(f"REC steady LED bit ((0x20000364>>3)&1)={rec_led_bit} != 0")
        if sub_errs:
            raise AssertionError("; ".join(sub_errs))

    run("B2_flash_7534_preserves_slot0_and_rec_led", b2_flash_7534_preserves_slot0_and_rec_led)

    def b3_step_mode_led_restored_on_exit() -> None:
        sub_errs: List[str] = []
        # (a) ui[0x0E] = 0x02 (STEP MODE active) -> after menu open + FUNC exit, LED 0x21 must be 1
        rig_a = Mk2Rig(emu, playing=0, step=0, slot=1)
        emu.write_u8(RAM_TOUCH_STATE + 0x0E, 0x02)
        emu.call_fn(0x000017FC, (0, 0x21, 1))
        rig_a.open_menu()
        rig_a.button(7, 0x80)
        rig_a.button(7, 0)
        led_a = (emu.read_u32(0x20000364) >> 1) & 1
        if led_a != 1:
            sub_errs.append(f"(a) ui[0x0E]=0x02 after FUNC exit: STEP MODE LED bit={led_a} != 1")

        # (b) ui[0x0E] = 0x00 + toggle LIVE_APPLY ON (btn 1) + FUNC exit -> LED 0x21 must be 0
        rig_b = Mk2Rig(emu, playing=0, step=0, slot=1)
        emu.write_u8(RAM_TOUCH_STATE + 0x0E, 0x00)
        rig_b.open_menu()
        rig_b.button(1, 1)
        rig_b.button(1, 0)
        rig_b.button(7, 0x80)
        rig_b.button(7, 0)
        led_b = (emu.read_u32(0x20000364) >> 1) & 1
        if led_b != 0:
            sub_errs.append(f"(b) ui[0x0E]=0x00 after LIVE_APPLY ON + FUNC exit: STEP MODE LED bit={led_b} != 0")

        if sub_errs:
            raise AssertionError("; ".join(sub_errs))

    run("B3_step_mode_led_restored_on_exit", b3_step_mode_led_restored_on_exit)

    def b4_exit_7seg_timed_overlay_not_permanent() -> None:
        sub_errs: List[str] = []
        for exit_label, exit_btn in (("FUNC_Undo", 7), ("PLAY_LIVE", 2)):
            rig = Mk2Rig(emu, playing=0, step=0, slot=1)
            emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
            emu.call_fn(0x00007858, (0,))
            expected_off_slot0 = [emu.read_u8(0x20000228 + k * 4) for k in range(8)]
            assert any(b != 0 for b in expected_off_slot0), "FUN_00007858(0) produced all-zero 7-seg slot 0"

            rig.open_menu()
            rig.tap_pad(7)
            rig.button(exit_btn, 0x80 if exit_btn == 7 else 1)
            rig.button(exit_btn, 0)
            actual_slot0 = [emu.read_u8(0x20000228 + k * 4) for k in range(8)]
            overlay_timer = emu.read_u32(0x20000218 + 0x3C)
            if actual_slot0 != expected_off_slot0:
                sub_errs.append(
                    f"{exit_label}: slot0(0x20000228)={actual_slot0} != expected OFF={expected_off_slot0}"
                )
            if overlay_timer == 0:
                sub_errs.append(f"{exit_label}: timed overlay timer(0x20000254)==0 (permanent write)")

        if sub_errs:
            raise AssertionError("; ".join(sub_errs))

    run("B4_exit_7seg_timed_overlay_not_permanent", b4_exit_7seg_timed_overlay_not_permanent)

    def b5_poly3_touch_mode_flags_2_vs_midi_3() -> None:
        emu.reset_sram()
        emu.seed_glob_record(flags=0x0061, midi_ch=0)
        emu.call_fn(0x00003AE8, (0, 80, 0))   # arp == 0
        emu.call_fn(0x00003AE8, (0, 14, 30))  # voice_mode == 1 (Poly3)
        s = emu.read_reworkd_sram()
        assert s["voice_mode"] == 1 and (s["arp_cfg"] & 0x01) == 0, f"unexpected Poly3/Arp state: {s}"
        emu.write_u8(RAM_TOUCH_STATE + 0x0F, 0x00)
        emu.write_u16(RAM_TOUCH_STATE + 0x14, 0x0000)
        emu.write_u8(RAM_SYNTH_STATE + 0x85, 2)

        emu.clear_trace()
        sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0001, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b, "B5 touch Poly3 SP mismatch"
        touch_d10 = emu.events_named("FUN_00004d10")
        assert len(touch_d10) == 1 and touch_d10[0]["mode_flags"] == 2, (
            f"Touch Poly3 expected mode_flags==2, got {touch_d10}"
        )

        # Release touch key, then trigger MIDI Note On via 0x3BFA -> mode_flags == 3
        sp_b, sp_a = emu.run_range(0x00001A51, 0x00001A54, regs={UC_ARM_REG_R0: 0x0000, UC_ARM_REG_R1: 0})
        assert sp_a == sp_b
        emu.clear_trace()
        _, sp_b, sp_a = emu.call_fn(0x00003BFA, (0, 60, 100))
        assert sp_a == sp_b, "B5 MIDI Poly3 SP mismatch"
        midi_d10 = emu.events_named("FUN_00004d10")
        assert len(midi_d10) == 1 and midi_d10[0]["mode_flags"] == 3, (
            f"MIDI Poly3 expected mode_flags==3, got {midi_d10}"
        )

    run("B5_poly3_touch_mode_flags_2_vs_midi_3", b5_poly3_touch_mode_flags_2_vs_midi_3)

    if failures:
        raise AssertionError("T-EMU-11 sub-scenario failures: " + " | ".join(failures))
    return {"subScenarios": len(results), "results": results}


def run_all() -> Dict[str, Any]:
    if not FW_BIN_PATH.exists():
        raise FileNotFoundError(f"Firmware binary not found: {FW_BIN_PATH}")

    fw_bytes = FW_BIN_PATH.read_bytes()
    emu = Tmpm330Emulator(fw_bytes)

    scenarios = [
        ("T-EMU-01", "Reset & WDT Disable", test_emu_01_reset_wdt),
        ("T-EMU-02", "Global Menu 0x0868 & 0x08BA", test_emu_02_global_menu),
        ("T-EMU-03", "MIDI CC Dispatch 0x3AE8 -> 0x3BB6 -> 0x3BC8", test_emu_03_midi_cc_dispatch),
        ("T-EMU-04", "MIDI RX Ext 0x1FE0 (0xE0/0xC0/0xD0 -> 0x207A)", test_emu_04_midi_rx_ext),
        ("T-EMU-05", "MIDI Note On/Off 0x3BFA/0x3C18 & Arp Clock 0x2D34", test_emu_05_note_on_off_and_arp_clock),
        ("T-EMU-06", "Start/Stop/Tick/Touch/StepTX/VCO/EG Hooks", test_emu_06_remaining_hooks),
        ("T-EMU-07", "DSP ISR Fast 0xA2D8 -> 0xB838", test_emu_07_dsp_isr_fast),
        ("T-EMU-08", "Hardware Flash/SRAM/Stack Protection", test_emu_08_hardware_protection),
        ("T-EMU-09", "Mk2 Menu, 18 Trampolines & Per-Memory 0xE0..0xEF", test_emu_09_mk2_menu_and_per_memory_save),
        ("T-EMU-10", "Mk2 Menu Pro bad paths (reopen pending, MEMORY rework, import, FUNC held, Undo)", test_emu_10_mk2_menu_pro_bad_paths),
        ("T-EMU-11", "Real-Silicon Post-Exit LEDs, 7-Seg, Step Mode & Flash 0x7534 Integrity", test_emu_11_real_silicon_post_exit_leds_7seg_flash),
    ]

    results: List[Dict[str, Any]] = []
    passed = 0
    for sid, title, fn in scenarios:
        try:
            metrics = fn(emu)
            results.append({"id": sid, "title": title, "status": "PASS", "metrics": metrics})
            passed += 1
        except Exception as exc:
            results.append({"id": sid, "title": title, "status": "FAIL", "error": f"{type(exc).__name__}: {exc}"})

    max_isr_insns = results[6].get("metrics", {}).get("maxIsrInsns", -1)
    return {
        "ok": passed == len(scenarios),
        "passed": passed,
        "total": len(scenarios),
        "firmwarePath": str(FW_BIN_PATH),
        "firmwareBytes": len(fw_bytes),
        "minSp": hex(emu.min_sp),
        "maxIsrInsns": max_isr_insns,
        "flashWrites": len(emu.flash_write_attempts),
        "sramOverlayWrites": len(emu.sram_overlay_writes),
        "scenarios": results,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="ARM Cortex-M3 Unicorn binary emulator QA suite")
    parser.add_argument("--json", action="store_true", help="Emit JSON report")
    args = parser.parse_args()

    report = run_all()
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        for sc in report["scenarios"]:
            print(f"[{sc['status']}] {sc['id']}: {sc['title']}")
        print(
            f"SUMMARY: {report['passed']}/{report['total']} PASS | "
            f"min_sp={report['minSp']} | max_isr_insns={report['maxIsrInsns']} | "
            f"flash_writes={report['flashWrites']} | overlay_writes={report['sramOverlayWrites']}"
        )
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
