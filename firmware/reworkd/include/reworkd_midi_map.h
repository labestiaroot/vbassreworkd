#ifndef REWORKD_MIDI_MAP_H
#define REWORKD_MIDI_MAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Stock Reserved CCs (FUN_00003ae8 — NEVER REASSIGN)                       */
/* ------------------------------------------------------------------------- */

#define REWORKD_CC_STOCK_SLIDE_TIME    5u
#define REWORKD_CC_STOCK_EXPRESSION    11u
#define REWORKD_CC_STOCK_OCTAVE        40u
#define REWORKD_CC_STOCK_LFO_RATE      41u
#define REWORKD_CC_STOCK_LFO_INT       42u
#define REWORKD_CC_STOCK_VCO_PITCH_1   43u
#define REWORKD_CC_STOCK_VCO_PITCH_2   44u
#define REWORKD_CC_STOCK_VCO_PITCH_3   45u
#define REWORKD_CC_STOCK_EG_ATTACK     46u
#define REWORKD_CC_STOCK_EG_DECAY_REL  47u
#define REWORKD_CC_STOCK_CUTOFF_EG_INT 48u
#define REWORKD_CC_STOCK_GATE_TIME     49u

#define REWORKD_CC_ALL_SOUND_OFF       120u
#define REWORKD_CC_RESET_ALL_CTRL      121u
#define REWORKD_CC_LOCAL_CONTROL       122u
#define REWORKD_CC_ALL_NOTES_OFF       123u
#define REWORKD_CC_OMNI_OFF            124u
#define REWORKD_CC_OMNI_ON             125u
#define REWORKD_CC_MONO_ON             126u
#define REWORKD_CC_POLY_ON             127u

/* ------------------------------------------------------------------------- */
/* REWORKD Extended CCs (API-contract.md Section 2.2)                        */
/* ------------------------------------------------------------------------- */

#define REWORKD_CC_MOD_WHEEL           1u
#define REWORKD_CC_MASTER_LEVEL        7u

#define REWORKD_CC_VOICE_MODE          14u
#define REWORKD_CC_CHORD_TYPE          15u
#define REWORKD_CC_ANALOG_DRIFT        16u
#define REWORKD_CC_VCO1_WAVE           17u
#define REWORKD_CC_VCO2_WAVE           18u
#define REWORKD_CC_VCO3_WAVE           19u
#define REWORKD_CC_VCO1_MUTE           20u
#define REWORKD_CC_VCO2_MUTE           21u
#define REWORKD_CC_VCO3_MUTE           22u
#define REWORKD_CC_SEQ_SWING           23u
#define REWORKD_CC_VEL_ACCENT_THRESH   24u
#define REWORKD_CC_VEL_TO_CUTOFF       25u
#define REWORKD_CC_VEL_TO_AMP          26u
#define REWORKD_CC_LFO2_WAVE           27u
#define REWORKD_CC_LFO2_SYNC_DIV       28u
#define REWORKD_CC_LFO2_CUTOFF_DEPTH   29u
#define REWORKD_CC_LFO2_AMP_DEPTH      30u
#define REWORKD_CC_SEQ_VEL_DEFAULT     31u

#define REWORKD_CC_ENV_TOPOLOGY        70u
#define REWORKD_CC_FILTER_RESO_ACCENT  71u
#define REWORKD_CC_VCA_RELEASE         72u
#define REWORKD_CC_VCA_ATTACK          73u
#define REWORKD_CC_FILTER_CUTOFF       74u
#define REWORKD_CC_VCA_DECAY           75u
#define REWORKD_CC_VCF_DECAY           76u
#define REWORKD_CC_VCF_SUSTAIN         77u
#define REWORKD_CC_VCF_RELEASE         78u
#define REWORKD_CC_VCA_SUSTAIN         79u
#define REWORKD_CC_ARP_ENABLE          80u
#define REWORKD_CC_ARP_MODE            81u
#define REWORKD_CC_ARP_OCTAVES         82u
#define REWORKD_CC_ARP_DIV             83u
#define REWORKD_CC_ARP_LATCH           84u
#define REWORKD_CC_ARP_GATE            85u
#define REWORKD_CC_ARP_SWING           86u
#define REWORKD_CC_ARP_TX_ECHO         87u

#define REWORKD_CC_VCO1_OCT            102u
#define REWORKD_CC_VCO2_OCT            103u
#define REWORKD_CC_VCO3_OCT            104u
#define REWORKD_CC_STEP_VEL_IDX        105u
#define REWORKD_CC_STEP_VEL_VAL        106u
#define REWORKD_CC_ACTIVE_STEP_LOW     107u
#define REWORKD_CC_ACTIVE_STEP_MID     108u
#define REWORKD_CC_ACTIVE_STEP_HIGH    109u

#define REWORKD_CC_FLASH_SAVE_REQ      118u
#define REWORKD_CC_ARP_FLUSH_PANIC     119u

/* ------------------------------------------------------------------------- */
/* Program Change Ranges (0..7 RAM, 8..15 Factory, 16..127 No-Op)            */
/* ------------------------------------------------------------------------- */

#define REWORKD_PC_RAM_MIN             0u
#define REWORKD_PC_RAM_MAX             7u
#define REWORKD_PC_FACTORY_MIN         8u
#define REWORKD_PC_FACTORY_MAX         15u

/* ------------------------------------------------------------------------- */
/* GLOB.flags Bits 8..15 (0xFF00 — Steps 9..16)                              */
/* ------------------------------------------------------------------------- */

#define REWORKD_GLOB_STOCK_MASK        0x00FFu
#define REWORKD_GLOB_EXT_MASK          0xFF00u

#define REWORKD_GLOB_B8_ARP_DEFAULT    0x0100u /* Step 9:  ArPo / ArP1 */
#define REWORKD_GLOB_B9_ARP_LATCH      0x0200u /* Step 10: Ltc0 / Ltc1 */
#define REWORKD_GLOB_B10_ARP_TX_ECHO   0x0400u /* Step 11: AtX0 / AtX1 */
#define REWORKD_GLOB_B11_POLY3_DEFAULT 0x0800u /* Step 12: PLy0 / PLy1 */
#define REWORKD_GLOB_B12_DUAL_ADSR     0x1000u /* Step 13: dEn0 / dEn1 */
#define REWORKD_GLOB_B13_VEL_RESP      0x2000u /* Step 14: VLo0 / VLo1 */
#define REWORKD_GLOB_B14_ANALOG_DRIFT  0x4000u /* Step 15: drF0 / drF1 */
#define REWORKD_GLOB_B15_CC_TX_ECHO    0x8000u /* Step 16: CCt0 / CCt1 */

#ifdef __cplusplus
}
#endif

#endif /* REWORKD_MIDI_MAP_H */
