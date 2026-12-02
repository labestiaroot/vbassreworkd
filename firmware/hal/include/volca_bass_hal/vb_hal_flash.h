#ifndef VOLCA_BASS_HAL_FLASH_H
#define VOLCA_BASS_HAL_FLASH_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_GLOB_DEFAULT_FLAGS 0x0061u

vb_status_t vb_flash_glob_validate(const vb_glob_record_t *rec);
uint8_t     vb_flash_glob_get_reworkd_flags(uint16_t flags_u16);
uint16_t    vb_flash_glob_set_reworkd_flags(uint16_t flags_u16, uint8_t reworkd_u8);
vb_status_t vb_flash_pattern_set_step_vel(vb_pattern_slot_t *slot, uint8_t step, uint8_t vel);
uint8_t     vb_flash_pattern_get_step_vel(const vb_pattern_slot_t *slot, uint8_t step);

vb_status_t vb_flash_store_init(vb_flash_store_t *store, vb_hal_ctx_t *ctx);
vb_status_t vb_flash_store_commit_glob(vb_flash_store_t *store, vb_hal_ctx_t *ctx);
vb_status_t vb_flash_write_user_page(vb_hal_ctx_t *ctx, uint16_t page_idx, const uint8_t *in_256b);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_FLASH_H */
