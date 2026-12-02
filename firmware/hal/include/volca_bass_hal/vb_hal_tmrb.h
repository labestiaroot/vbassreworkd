#ifndef VOLCA_BASS_HAL_TMRB_H
#define VOLCA_BASS_HAL_TMRB_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_TMRB_CHANNEL_COUNT  10u
#define VB_TMRB_CHANNEL_STRIDE 0x40u
#define VB_TMRB_UC_OFFSET      0x1Cu
#define VB_TMRB_RG0_OFFSET     0x20u
#define VB_TMRB_RG1_OFFSET     0x24u

#define VB_TMRB_CH_VCO1_COARSE 0u
#define VB_TMRB_CH_VCO1_FINE   1u
#define VB_TMRB_CH_VCO2_COARSE 2u
#define VB_TMRB_CH_VCO2_FINE   3u
#define VB_TMRB_CH_VCO3_COARSE 4u
#define VB_TMRB_CH_VCO3_FINE   5u
#define VB_TMRB_CH_DSP_AUDIO   6u
#define VB_TMRB_CH_CAPTURE     7u
#define VB_TMRB_CH_FILTER_CV   8u
#define VB_TMRB_CH_SYS_TICK    9u

#define VB_VCO_CALIB_BANDS     4u

vb_status_t vb_tmrb_set_pwm(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t duty_u16);
vb_status_t vb_tmrb_read_capture(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t *out_u16);
vb_status_t vb_tmrb_pitch_to_dac_band(uint16_t note_q8, const uint16_t *cal_lut,
                                      uint16_t *out_coarse, uint16_t *out_fine);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_TMRB_H */
