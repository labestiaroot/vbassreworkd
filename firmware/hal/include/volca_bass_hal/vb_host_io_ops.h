#ifndef VOLCA_BASS_HAL_HOST_IO_OPS_H
#define VOLCA_BASS_HAL_HOST_IO_OPS_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_HOST_MMIO_SLOT_COUNT 256u
#define VB_HOST_MIDI_TX_CAP     512u

typedef struct vb_host_mmio_slot {
    uint32_t addr;
    uint32_t value;
    uint8_t  valid;
    uint8_t  reserved[3];
} vb_host_mmio_slot_t;

typedef struct vb_host_sim {
    uint8_t             user_flash[VB_USER_FLASH_MAX_PAGES][VB_USER_FLASH_PAGE_SIZE];
    vb_host_mmio_slot_t mmio[VB_HOST_MMIO_SLOT_COUNT];
    uint8_t             midi_tx_buf[VB_HOST_MIDI_TX_CAP];
    uint16_t            midi_tx_len;
    uint16_t            psoc_version;
    uint16_t            psoc_touch_mask;
    uint8_t             psoc_panel_mask;
    uint8_t             psoc_reset_count;
    uint32_t            sim_tick_us;
    uint32_t            erase_count;
    uint32_t            irq_depth;
    uint8_t             force_i2c_timeout;
    uint8_t             force_flash_error;
    uint8_t             reserved[2];
} vb_host_sim_t;

vb_status_t vb_host_sim_reset(vb_host_sim_t *sim);
vb_status_t vb_host_init_io_ops(vb_host_sim_t *sim, vb_io_ops_t *out_ops);
uint32_t    vb_host_mmio_peek32(const vb_host_sim_t *sim, uint32_t addr);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_HOST_IO_OPS_H */
