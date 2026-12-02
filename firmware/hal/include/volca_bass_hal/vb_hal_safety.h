#ifndef VOLCA_BASS_HAL_SAFETY_H
#define VOLCA_BASS_HAL_SAFETY_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

uint16_t    vb_safety_crc16_fsk(const uint8_t *data, uint32_t len);
vb_status_t vb_safety_validate_sram_addr(uint32_t addr, uint32_t size);
vb_status_t vb_safety_validate_cave_range(uint32_t addr, uint32_t size,
                                          uint8_t allow_v201_overlap);
vb_status_t vb_safety_validate_patch_range(uint32_t addr, uint32_t size);
vb_status_t vb_safety_check_downgrade_unlock(const uint8_t *fw_64k, uint32_t len,
                                             uint16_t baseline_version);
vb_status_t vb_safety_validate_image(const uint8_t *fw_64k, uint32_t len,
                                     const uint8_t *baseline_psoc_sha256,
                                     vb_safety_report_t *out_report);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_SAFETY_H */
