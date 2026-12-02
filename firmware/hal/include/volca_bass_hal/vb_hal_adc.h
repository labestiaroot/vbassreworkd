#ifndef VOLCA_BASS_HAL_ADC_H
#define VOLCA_BASS_HAL_ADC_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_ADC_CHANNEL_COUNT  12u
#define VB_ADC_BATTERY_CH     10u
#define VB_ADC_ADMOD0_OFFSET  0x00u
#define VB_ADC_ADMOD1_OFFSET  0x04u
#define VB_ADC_ADMOD2_OFFSET  0x08u
#define VB_ADC_ADREG_BASE     0x30u
#define VB_ADC_MAX_10BIT      1023u

uint16_t    vb_adc_unpack_reg10(uint16_t raw_reg);
uint16_t    vb_adc_hysteresis_filter(uint16_t prev_val, uint16_t raw_val, uint16_t threshold);
uint16_t    vb_adc_battery_mv(uint16_t raw_ch10);
vb_status_t vb_adc_read_channel(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t *out_val);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_ADC_H */
