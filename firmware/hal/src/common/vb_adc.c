#include "vb_internal.h"

uint16_t vb_adc_unpack_reg10(uint16_t raw_reg) {
    /* TMPM330 ADREGn (FUN_000010bc): bit 0 = ADRF valid flag, bits 6..15 = 10-bit result */
    if ((raw_reg & 0x0001u) == 0u) {
        return 0u;
    }
    return (uint16_t)((raw_reg >> 6u) & 0x03FFu);
}

uint16_t vb_adc_hysteresis_filter(uint16_t prev_val, uint16_t raw_val, uint16_t threshold) {
    uint16_t diff = (raw_val >= prev_val)
                    ? (uint16_t)(raw_val - prev_val)
                    : (uint16_t)(prev_val - raw_val);
    if (diff >= threshold) {
        return raw_val;
    }
    return prev_val;
}

uint16_t vb_adc_battery_mv(uint16_t raw_ch10) {
    uint32_t clamped = (raw_ch10 > VB_ADC_MAX_10BIT) ? VB_ADC_MAX_10BIT : raw_ch10;
    /* 6xAA battery rail scaled 1/3 onto 3.3 V AVDD -> 9900 mV full scale */
    return (uint16_t)((clamped * 9900u) / VB_ADC_MAX_10BIT);
}

vb_status_t vb_adc_read_channel(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t *out_val) {
    uint32_t reg_addr;
    uint32_t raw;

    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_read32 == NULL || out_val == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (channel >= VB_ADC_CHANNEL_COUNT) {
        return VB_ERR_INVALID_ARG;
    }
    reg_addr = VB_MMIO_ADC_BASE + VB_ADC_ADREG_BASE + ((uint32_t)channel * 4u);
    raw = ctx->ops->mmio_read32(ctx, reg_addr);
    *out_val = vb_adc_unpack_reg10((uint16_t)(raw & 0xFFFFu));
    return VB_OK;
}
