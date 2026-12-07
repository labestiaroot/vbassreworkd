#ifndef VOLCA_BASS_HAL_TYPES_H
#define VOLCA_BASS_HAL_TYPES_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Hardware Memory Map, Flash, SRAM & MMIO Constants (TMPM330 + PSoC 1)      */
/* ------------------------------------------------------------------------- */

#define VB_MAIN_FLASH_SIZE            65536u
#define VB_USER_FLASH_SIZE            65536u
#define VB_USER_FLASH_PAGE_SIZE       256u
#define VB_USER_FLASH_MAX_PAGES       254u

#define VB_BOOT_PROTECTED_END         0x00000400u
#define VB_KORG_HEADER_OFFSET         0x000001F0u
#define VB_KORG_MAGIC_U32             0x47524F4Bu /* 'KORG' LE */
#define VB_DEVICE_ID_FSK_LE           0xFF002FB2u
#define VB_DEV_ID_LOW16               0x2FB2u
#define VB_VERSION_OFFSET             0x000001FCu
#define VB_DOWNGRADE_GUARD_ADDR       0x00003800u

#define VB_CALIB_START                0x00006794u
#define VB_CALIB_END                  0x00006F4Bu
#define VB_FACTORY_PRESET_BASE        0x0000AF48u

#define VB_REWORKD_CAVE_START         0x0000B800u
#define VB_REWORKD_CAVE_V201_START    0x0000B85Au
#define VB_REWORKD_CAVE_END           0x0000DFFFu
#define VB_REWORKD_CAVE_MAX_SIZE      10240u
#define VB_REWORKD_CAVE_V201_MAX_SIZE 10150u

#define VB_PSOC_IMAGE_START           0x0000E000u
#define VB_PSOC_IMAGE_END             0x0000FFFFu
#define VB_PSOC_IMAGE_SIZE            8192u
#define VB_PSOC_VERSION_OFFSET        0x0000FFFEu
#define VB_PSOC_EXPECTED_VER          0x0008u

#define VB_SRAM_BASE                  0x20000000u
#define VB_SRAM_SIZE                  8192u
#define VB_SRAM_OVERLAY_START         0x20000000u
#define VB_SRAM_OVERLAY_END           0x20000200u
#define VB_REWORKD_SRAM_BASE          0x20001BB4u
#define VB_REWORKD_SRAM_PRIMARY_END   0x20001C00u
#define VB_REWORKD_SRAM_EXT_END       0x20001C80u
#define VB_REWORKD_SRAM_MAX_BYTES     116u /* 0x20001BB4..0x20001C27 (76 B core + 40 B Mk2 menu) */

#define VB_GLOB_MAGIC_U32             0x424F4C47u /* 'GLOB' LE */
#define VB_PATTERN_MAGIC_U32          0x00014553u /* "SE\x01\x00" LE */
#define VB_GLOB_STOCK_MASK            0x00FFu
#define VB_GLOB_REWORKD_MASK          0xFF00u

#define VB_MMIO_GPIO_BASE             0x40000000u
#define VB_MMIO_BITBAND_BASE          0x42000000u
#define VB_MMIO_TMRB_BASE             0x40010000u
#define VB_MMIO_SBI0_BASE             0x40020000u
#define VB_MMIO_SIO0_BASE             0x400200C0u
#define VB_MMIO_ADC_BASE              0x40030000u
#define VB_MMIO_WDT_BASE              0x40040000u
#define VB_MMIO_CG_BASE               0x40040200u
#define VB_MMIO_FC_BASE               0x40040520u
#define VB_MMIO_NVIC_BASE             0xE000E100u

#define VB_PSOC_I2C_ADDR              0x04u
#define VB_MIDI_RING_CAPACITY         256u
#define VB_ARP_MAX_NOTES              16u
#define VB_ARP_PPQN                   24u

/* ------------------------------------------------------------------------- */
/* Canonical Status Codes (ADR-002 / API-contract.md)                        */
/* ------------------------------------------------------------------------- */

typedef enum vb_status {
    VB_OK                     =   0,
    VB_ERR_INVALID_ARG        =  -1,
    VB_ERR_BUFFER_FULL        =  -2,
    VB_ERR_BUFFER_EMPTY       =  -3,
    VB_ERR_TIMEOUT            =  -4,
    VB_ERR_SAFETY_VECTOR_BOOT =  -5,
    VB_ERR_SAFETY_PSOC_IMAGE  =  -6,
    VB_ERR_SAFETY_CAVE_BOUNDS =  -7,
    VB_ERR_SAFETY_BIN_FORMAT  =  -8,
    VB_ERR_SAFETY_DOWNGRADE   =  -9,
    VB_ERR_SAFETY_SRAM_OVERLAY= -10,
    VB_ERR_SAFETY_SRAM_STACK  = -11,
    VB_ERR_SAFETY_GLOB_BITS   = -12,
    VB_ERR_SAFETY_ISR_LATENCY = -13,
    VB_ERR_CALIB_INTEGRITY    = -14
} vb_status_t;

/* ------------------------------------------------------------------------- */
/* Forward Declarations & Hardware I/O Dependency Injection Table            */
/* ------------------------------------------------------------------------- */

typedef struct vb_hal_ctx vb_hal_ctx_t;

typedef struct vb_io_ops {
    uint32_t (*mmio_read32)(vb_hal_ctx_t *ctx, uint32_t addr);
    void     (*mmio_write32)(vb_hal_ctx_t *ctx, uint32_t addr, uint32_t val);
    uint8_t  (*mmio_read8)(vb_hal_ctx_t *ctx, uint32_t addr);
    void     (*mmio_write8)(vb_hal_ctx_t *ctx, uint32_t addr, uint8_t val);
    int32_t  (*midi_tx_byte)(vb_hal_ctx_t *ctx, uint8_t byte);
    int32_t  (*flash_read_page)(vb_hal_ctx_t *ctx, uint16_t page_idx, uint8_t *out_256b);
    int32_t  (*flash_write_page)(vb_hal_ctx_t *ctx, uint16_t page_idx, const uint8_t *in_256b);
    int32_t  (*flash_erase_user_sector)(vb_hal_ctx_t *ctx);
    int32_t  (*psoc_i2c_xfer)(vb_hal_ctx_t *ctx, const uint8_t *tx, uint8_t tx_len,
                              uint8_t *rx, uint8_t rx_len);
    uint32_t (*tick_us)(vb_hal_ctx_t *ctx);
    uint32_t (*irq_lock)(vb_hal_ctx_t *ctx);
    void     (*irq_unlock)(vb_hal_ctx_t *ctx, uint32_t key);
} vb_io_ops_t;

struct vb_hal_ctx {
    const vb_io_ops_t *ops;
    void              *user_data;
    volatile uint8_t   in_isr;
    uint8_t            initialized;
    uint8_t            reserved[2];
};

/* ------------------------------------------------------------------------- */
/* ABI-Fixed Flash & SRAM Structures                                         */
/* ------------------------------------------------------------------------- */

typedef struct vb_pattern_slot {
    uint32_t header;              /* 0x00: 0x00014553 ('SE\x01\x00') */
    uint16_t dev_id_low16;        /* 0x04: 0x2FB2 */
    uint8_t  slot_index;          /* 0x06: 0..7 */
    uint8_t  reserved0;           /* 0x07 */
    uint8_t  part_data[192];      /* 0x08..0xC7: 3 x 64 B VCO/part blocks */
    uint8_t  reserved_mid[8];     /* 0xC8..0xCF */
    uint8_t  step_velocity[16];   /* 0xD0..0xDF: v2.01 / REWORKD step velocities */
    uint8_t  reserved_tail[28];   /* 0xE0..0xEF: reworkd_mem_patch_t (16 B, 'M','2',+XOR); 0xF0..0xFB: reserved 12 B (future VCO1/2/3 polymeter lengths) */
    uint32_t trailer;             /* 0xFC: 0x00014553 */
} vb_pattern_slot_t;

typedef struct vb_glob_record {
    uint32_t header;              /* 0x00: 0x424F4C47 ('GLOB') */
    uint32_t reserved0;           /* 0x04 */
    uint16_t flags;               /* 0x08: bits 0..7 stock, bits 8..15 REWORKD */
    uint8_t  midi_channel;        /* 0x0A: 0..15 */
    uint8_t  reserved1[241];      /* 0x0B..0xFB */
    uint32_t trailer;             /* 0xFC: 0x424F4C47 ('GLOB') */
} vb_glob_record_t;

/* Exact 116-byte REWORKD SRAM layout mapped at 0x20001BB4..0x20001C27 (ADR-003 + Mk2 Menu Pro). */
typedef struct vb_reworkd_sram {
    uint16_t magic;               /* +0x00: 0x5257 ('RW') */
    uint8_t  voice_mode;          /* +0x02: vb_voice_mode_t (0..6) */
    uint8_t  voice_cursor;        /* +0x03: b0..1 cursor, b2..4 chord_type, b5..7 flags */
    uint8_t  vco_notes[3];        /* +0x04..+0x06 */
    uint8_t  vco_wave_mask;       /* +0x07 */
    uint8_t  vco_mute_mask;       /* +0x08 */
    int8_t   vco_oct_packed;      /* +0x09 */
    uint16_t lfsr16;              /* +0x0A..+0x0B */
    uint8_t  arp_cfg;             /* +0x0C */
    uint8_t  arp_div;             /* +0x0D */
    uint8_t  arp_gate;            /* +0x0E */
    uint8_t  arp_count;           /* +0x0F */
    uint8_t  arp_step_idx;        /* +0x10 */
    uint8_t  arp_dir_oct;         /* +0x11 */
    uint8_t  arp_active_note;     /* +0x12 */
    uint8_t  arp_tick_rem;        /* +0x13 */
    uint8_t  arp_notes[16];       /* +0x14..+0x23 */
    uint8_t  arp_sorted[16];      /* +0x24..+0x33 */
    uint8_t  vcf_adsr[4];         /* +0x34..+0x37 */
    uint8_t  vca_adsr[4];         /* +0x38..+0x3B */
    uint8_t  vel_cfg;             /* +0x3C */
    uint8_t  lfo_cfg;             /* +0x3D */
    uint8_t  lfo_cutoff_depth;    /* +0x3E */
    uint8_t  lfo_amp_depth;       /* +0x3F */
    uint8_t  lfo_phase_hi;        /* +0x40 */
    uint8_t  mod_wheel;           /* +0x41 */
    uint8_t  cutoff_cc74;         /* +0x42 */
    uint8_t  reso_cc71;           /* +0x43 */
    uint8_t  seq_swing;           /* +0x44 */
    uint8_t  seq_vel_default;     /* +0x45 */
    uint8_t  step_edit_idx;       /* +0x46 */
    uint8_t  glob_pending;        /* +0x47 */
    uint32_t ext_status;          /* +0x48..+0x4B */
    uint8_t  mk2_flags;           /* +0x4C: b0 MENU_OPEN, b1 FUNC_ARMED, b2 FUNC_COMBO, b3 SWALLOW_FUNC_REL, b4 PAD_PEEKED, b5 FUNC_HELD */
    uint8_t  mk2_func_t4ms;       /* +0x4D: 4ms tick of FUNC tap 1 (from TMRB9 0x20000214 >> 3) */
    uint8_t  mk2_held_pad;        /* +0x4E: 0..15 held pad inside Mk2 menu, or 0xFF none */
    uint8_t  mk2_hold_t4ms;       /* +0x4F: 4ms tick of pad press inside Mk2 menu */
    uint8_t  mk2_undo_snap[16];   /* +0x50..+0x5F: 16-byte pre-menu RAM snapshot for FUNC literal Undo */
    uint8_t  mk2_flags2;          /* +0x60: b0 LIVE_APPLY, b1 LIVE_DIRTY, b2 PEND_BAR_APPLY, b3 PEND_BAR_SAVE, b4 MEM_HELD, b5 MEM_COMBO, b6 FUNC_PASS, b7 FUNC_MENU_HELD */
    uint8_t  mk2_live_t16ms;      /* +0x61: 16ms tick of last draft edit (from 0x20000214 >> 5) */
    uint8_t  mk2_prev_step;       /* +0x62: last synth[0x0C] seq step (0..15), init 0xFF */
    uint8_t  mk2_pending_slot;    /* +0x63: memory slot (0..7) for pending bar-end save, init 0xFF */
    uint8_t  mk2_draft[16];       /* +0x64..+0x73: staged Mk2 draft buffer ('M','2'..XOR) */
} vb_reworkd_sram_t;

/* ------------------------------------------------------------------------- */
/* MIDI Types & Caller-Owned Handles (Zero Malloc)                           */
/* ------------------------------------------------------------------------- */

#define VB_MIDI_FLAG_COMPLETE   0x01u
#define VB_MIDI_FLAG_REALTIME   0x02u

typedef struct vb_midi_msg {
    uint8_t status;
    uint8_t data1;
    uint8_t data2;
    uint8_t flags;
} vb_midi_msg_t;

typedef struct vb_midi_ring {
    uint8_t          *buf;
    uint16_t          capacity;
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint16_t count;
    uint16_t          overflow_count;
} vb_midi_ring_t;

typedef struct vb_midi_parser {
    uint8_t running_status;
    uint8_t expected_len;
    uint8_t data_pos;
    uint8_t in_sysex;
    uint8_t data_buf[2];
    uint8_t reserved[2];
} vb_midi_parser_t;

/* ------------------------------------------------------------------------- */
/* Synth, Voice, Arpeggiator, Dual ADSR & LFO 2.0 Types                      */
/* ------------------------------------------------------------------------- */

typedef enum vb_voice_mode {
    VB_VOICE_UNISON    = 0,
    VB_VOICE_POLY3     = 1,
    VB_VOICE_OCTAVE    = 2,
    VB_VOICE_FIFTH     = 3,
    VB_VOICE_CHORD     = 4,
    VB_VOICE_VCO_CYCLE = 5,
    VB_VOICE_MULTI_3CH = 6
} vb_voice_mode_t;

typedef enum vb_trigger_mode {
    VB_TRIG_SINGLE = 0,
    VB_TRIG_MULTI  = 1
} vb_trigger_mode_t;

typedef enum vb_chord_type {
    VB_CHORD_MAJ  = 0,
    VB_CHORD_MIN  = 1,
    VB_CHORD_SUS2 = 2,
    VB_CHORD_SUS4 = 3,
    VB_CHORD_MAJ7 = 4,
    VB_CHORD_MIN7 = 5,
    VB_CHORD_DOM7 = 6,
    VB_CHORD_DIM  = 7
} vb_chord_type_t;

typedef enum vb_arp_mode {
    VB_ARP_UP      = 0,
    VB_ARP_DOWN    = 1,
    VB_ARP_UP_DOWN = 2,
    VB_ARP_ORDER   = 3,
    VB_ARP_RANDOM  = 4
} vb_arp_mode_t;

typedef enum vb_arp_div {
    VB_ARP_DIV_1_4   = 0,
    VB_ARP_DIV_1_8   = 1,
    VB_ARP_DIV_1_8T  = 2,
    VB_ARP_DIV_1_16  = 3,
    VB_ARP_DIV_1_16T = 4,
    VB_ARP_DIV_1_32  = 5
} vb_arp_div_t;

typedef enum vb_arp_state {
    VB_ARP_STATE_DISABLED = 0,
    VB_ARP_STATE_IDLE     = 1,
    VB_ARP_STATE_GATE_ON  = 2,
    VB_ARP_STATE_GATE_OFF = 3,
    VB_ARP_STATE_LATCHED  = 4
} vb_arp_state_t;

typedef struct vb_arp_config {
    uint8_t enable;
    uint8_t mode;       /* vb_arp_mode_t */
    uint8_t octaves;    /* 1..4 */
    uint8_t div;        /* vb_arp_div_t */
    uint8_t latch;      /* 0..1 */
    uint8_t tx_echo;    /* 0..1 */
    uint8_t gate_pct;   /* 5..100 */
    uint8_t swing_pct;  /* 50..75 */
} vb_arp_config_t;

typedef struct vb_arp_event {
    uint8_t has_note_off;
    uint8_t note_off;
    uint8_t has_note_on;
    uint8_t note_on;
    uint8_t velocity;
    uint8_t tx_echo;
    uint8_t step_index;
    uint8_t octave_offset;
} vb_arp_event_t;

typedef struct vb_arp_engine {
    vb_arp_config_t cfg;
    uint8_t         state;          /* vb_arp_state_t */
    uint8_t         count;          /* 0..16 in arp buffer */
    uint8_t         held_count;     /* 0..16 physical keys held */
    uint8_t         latched_holding;/* 1 if latched chord waiting replacement */
    uint8_t         step_idx;
    uint8_t         active_note;    /* 0xFF if none */
    uint8_t         last_velocity;
    uint8_t         gate_is_high;
    uint16_t        tick_in_step;
    uint16_t        step_ticks;
    uint16_t        gate_ticks;
    uint16_t        lfsr16;
    uint8_t         notes_order[VB_ARP_MAX_NOTES];
    uint8_t         notes_sorted[VB_ARP_MAX_NOTES];
    uint8_t         notes_vel[VB_ARP_MAX_NOTES];
    uint8_t         held_notes[VB_ARP_MAX_NOTES];
} vb_arp_engine_t;

typedef struct vb_voice_alloc {
    uint8_t           base_channel;      /* 0..15 */
    uint8_t           active_rx_channel; /* 0..15 for MULTI_3CH dispatch */
    uint8_t           trig_mode;         /* vb_trigger_mode_t */
    uint8_t           chord_type;        /* vb_chord_type_t */
    uint8_t           preserve_root;     /* 0..1 */
    uint8_t           cursor;            /* 0..2 round-robin */
    uint8_t           eg_retrigger;      /* 1 if last allocate triggered EG */
    uint8_t           vco_active_mask;   /* bits 0..2 */
    uint8_t           vco_notes[3];      /* 0..127 or 0xFF */
    uint8_t           vco_vels[3];
    uint32_t          vco_age[3];
    uint32_t          age_seq;
    uint16_t          drift_lfsr;
    uint16_t          reserved;
} vb_voice_alloc_t;

typedef enum vb_adsr_stage {
    VB_ADSR_IDLE    = 0,
    VB_ADSR_ATTACK  = 1,
    VB_ADSR_DECAY   = 2,
    VB_ADSR_SUSTAIN = 3,
    VB_ADSR_RELEASE = 4
} vb_adsr_stage_t;

typedef struct vb_adsr_channel {
    uint8_t  attack;   /* 0..127 */
    uint8_t  decay;    /* 0..127 */
    uint8_t  sustain;  /* 0..127 */
    uint8_t  release;  /* 0..127 */
    uint8_t  stage;    /* vb_adsr_stage_t */
    uint8_t  reserved;
    uint16_t level_q12;/* 0..4095 */
    uint16_t peak_q12; /* 0..4095 */
} vb_adsr_channel_t;

typedef struct vb_dual_adsr {
    vb_adsr_channel_t vcf;
    vb_adsr_channel_t vca;
    uint8_t           split_mode;       /* 0 = shared stock, 1 = split dual */
    uint8_t           accent_thresh;    /* 1..127, 127 = off */
    uint8_t           vel_to_cutoff;    /* 0..127 */
    uint8_t           vel_to_amp;       /* 0..127 */
    uint8_t           accent_active;
    uint8_t           last_velocity;
    uint16_t          accent_boost_q12;
} vb_dual_adsr_t;

typedef enum vb_lfo2_wave {
    VB_LFO2_TRI      = 0,
    VB_LFO2_SAW_DOWN = 1,
    VB_LFO2_SAW_UP   = 2,
    VB_LFO2_SQUARE   = 3,
    VB_LFO2_SAH      = 4
} vb_lfo2_wave_t;

typedef struct vb_lfo2 {
    uint8_t  wave;         /* vb_lfo2_wave_t */
    uint8_t  sync_div;     /* 0=Free, 1=1/4, 2=1/8, 3=1/8T, 4=1/16, 5=1/32 */
    uint8_t  cutoff_depth; /* 0..127 */
    uint8_t  amp_depth;    /* 0..127 */
    uint8_t  mod_wheel;    /* 0..127 (CC 1) */
    uint8_t  rate;         /* 0..127 (free-run increment) */
    uint16_t phase_q16;    /* 0..65535 phase accumulator */
    uint16_t lfsr16;       /* Galois LFSR for S&H */
    int16_t  sah_hold;     /* Latched S&H value -127..+127 */
    int16_t  last_value;   /* Last bipolar LFO output -127..+127 */
} vb_lfo2_t;

typedef struct vb_flash_store {
    vb_glob_record_t glob;
    uint16_t         next_free_page;   /* 0..254 */
    uint16_t         last_glob_page;   /* 0xFFFF if none */
    uint8_t          has_valid_glob;
    uint8_t          dirty;
    uint16_t         erase_count;
} vb_flash_store_t;

/* ------------------------------------------------------------------------- */
/* Safety Oracle Report (VB-SAFE-01..10)                                     */
/* ------------------------------------------------------------------------- */

#define VB_SAFE_BIT(n) (1u << ((n) - 1u))

typedef struct vb_safety_report {
    uint32_t size_bytes;
    uint32_t korg_magic;
    uint32_t device_id;
    uint16_t version_u16;
    uint16_t psoc_version_u16;
    uint16_t full_checksum_u16;
    uint16_t fsk_crc16;
    uint8_t  downgrade_unlocked;
    uint8_t  v201_cave_occupied;
    uint8_t  calib_ok;
    uint8_t  psoc_hash_ok;
    uint32_t violation_mask; /* Bit (k-1) set for VB-SAFE-k failure/warn */
    int32_t  first_error;    /* vb_status_t */
} vb_safety_report_t;

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_TYPES_H */
