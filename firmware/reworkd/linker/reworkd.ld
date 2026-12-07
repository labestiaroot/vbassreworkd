/* REWORKD Custom Firmware Linker Script (Toshiba TMPM330 Cortex-M3)
 * Code Cave: 0x0000B800..0x0000DFFF (10,240 bytes max)
 * SRAM     : 0x20001BB4..0x20001C27 (116 bytes exact, preserves 984 B MSP stack)
 * Protected PSoC 1 M8C sub-MCU firmware region is strictly forbidden; payload ends <= 0xDFFF.
 */

MEMORY
{
  CAVE (rx)         : ORIGIN = 0x0000B800, LENGTH = 10240
  REWORKD_SRAM (rw) : ORIGIN = 0x20001BB4, LENGTH = 116
}

ENTRY(reworkd_entry_table)

SECTIONS
{
  .reworkd.entry ORIGIN(CAVE) : ALIGN(4)
  {
    _reworkd_cave_start = .;
    KEEP(*(.reworkd.entry))
    . = ALIGN(4);
  } > CAVE

  .reworkd.init_glob : ALIGN(4)
  {
    *(.reworkd.init_glob .reworkd.init_glob.*)
    . = ALIGN(4);
  } > CAVE

  .reworkd.midi_voice_arp : ALIGN(4)
  {
    *(.reworkd.midi_voice_arp .reworkd.midi_voice_arp.*)
    . = ALIGN(4);
  } > CAVE

  .reworkd.dsp_lfo_eg : ALIGN(4)
  {
    *(.reworkd.dsp_lfo_eg .reworkd.dsp_lfo_eg.*)
    . = ALIGN(4);
  } > CAVE

  .text : ALIGN(4)
  {
    *(.text .text.*)
    . = ALIGN(4);
  } > CAVE

  .rodata : ALIGN(4)
  {
    *(.rodata .rodata.*)
    . = ALIGN(4);
    _reworkd_cave_end = .;
  } > CAVE

  .reworkd_sram (NOLOAD) : ALIGN(4)
  {
    _reworkd_sram_start = .;
    KEEP(*(.reworkd_sram .reworkd_sram.*))
    _reworkd_sram_end = .;
  } > REWORKD_SRAM

  .data : ALIGN(4)
  {
    *(.data .data.*)
  } > REWORKD_SRAM

  .bss (NOLOAD) : ALIGN(4)
  {
    *(.bss .bss.*)
    *(COMMON)
  } > REWORKD_SRAM

  /DISCARD/ :
  {
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.comment)
    *(.note*)
  }
}

ASSERT(((_reworkd_cave_end - ORIGIN(CAVE)) <= LENGTH(CAVE)),
       "REWORKD payload exceeds 10240-byte code cave limit")
ASSERT((_reworkd_cave_end <= (ORIGIN(CAVE) + LENGTH(CAVE))),
       "REWORKD payload overflows end of code cave")
ASSERT((SIZEOF(.reworkd_sram) == 116),
       "REWORKD SRAM struct must be exact 116 bytes")
ASSERT((SIZEOF(.data) == 0),
       "Unexpected initialized .data outside REWORKD_SRAM")
ASSERT((SIZEOF(.bss) == 0),
       "Unexpected .bss outside REWORKD_SRAM")
