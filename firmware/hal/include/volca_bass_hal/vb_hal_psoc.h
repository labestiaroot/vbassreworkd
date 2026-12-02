#ifndef VOLCA_BASS_HAL_PSOC_H
#define VOLCA_BASS_HAL_PSOC_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* SBI0 I2C commands to Cypress PSoC 1 @ 7-bit addr 0x04 */
#define VB_PSOC_CMD_READ_VERSION 0x01u
#define VB_PSOC_CMD_POLL_TOUCH   0x02u

vb_status_t vb_psoc_reset_pulse(vb_hal_ctx_t *ctx);
vb_status_t vb_psoc_read_version(vb_hal_ctx_t *ctx, uint16_t *out_u16);
vb_status_t vb_psoc_poll_touch(vb_hal_ctx_t *ctx, uint16_t *out_touch_mask_u16,
                               uint8_t *out_panel_u8);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_PSOC_H */
