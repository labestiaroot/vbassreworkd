#include "vb_internal.h"

vb_status_t vb_tmrb_set_pwm(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t duty_u16) {
    uint32_t addr;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_write32 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (channel >= VB_TMRB_CHANNEL_COUNT) {
        return VB_ERR_INVALID_ARG;
    }
    addr = VB_MMIO_TMRB_BASE + ((uint32_t)channel * VB_TMRB_CHANNEL_STRIDE) + VB_TMRB_RG0_OFFSET;
    ctx->ops->mmio_write32(ctx, addr, (uint32_t)duty_u16);
    return VB_OK;
}

vb_status_t vb_tmrb_read_capture(vb_hal_ctx_t *ctx, uint8_t channel, uint16_t *out_u16) {
    uint32_t addr;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_read32 == NULL || out_u16 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (channel >= VB_TMRB_CHANNEL_COUNT) {
        return VB_ERR_INVALID_ARG;
    }
    addr = VB_MMIO_TMRB_BASE + ((uint32_t)channel * VB_TMRB_CHANNEL_STRIDE) + VB_TMRB_UC_OFFSET;
    *out_u16 = (uint16_t)(ctx->ops->mmio_read32(ctx, addr) & 0xFFFFu);
    return VB_OK;
}

vb_status_t vb_tmrb_pitch_to_dac_band(uint16_t note_q8, const uint16_t *cal_lut,
                                      uint16_t *out_coarse, uint16_t *out_fine) {
    uint32_t clamped_q8;
    uint32_t band;
    uint32_t base_dac;
    uint32_t next_dac;
    uint32_t frac_q8;
    uint32_t total_dac;

    if (cal_lut == NULL || out_coarse == NULL || out_fine == NULL) {
        return VB_ERR_INVALID_ARG;
    }

    /* note_q8 covers MIDI 0.00..127.99 in 8.8 fixed point */
    clamped_q8 = (note_q8 > (127u << 8u)) ? (127u << 8u) : (uint32_t)note_q8;

    /* 4 calibration bands across 128 semitones (32 semitones per band = 8192 q8 units) */
    band = clamped_q8 >> 13u;
    if (band >= (VB_VCO_CALIB_BANDS - 1u)) {
        band = VB_VCO_CALIB_BANDS - 2u;
    }

    base_dac = (uint32_t)cal_lut[band];
    next_dac = (uint32_t)cal_lut[band + 1u];
    frac_q8 = clamped_q8 - (band << 13u);

    /* Linear interpolation within band preserving stock CV monotonicity */
    if (next_dac >= base_dac) {
        total_dac = base_dac + (((next_dac - base_dac) * frac_q8) >> 13u);
    } else {
        total_dac = base_dac - (((base_dac - next_dac) * frac_q8) >> 13u);
    }

    if (total_dac > 0xFFFFu) {
        total_dac = 0xFFFFu;
    }

    *out_coarse = (uint16_t)(total_dac >> 8u);
    *out_fine   = (uint16_t)(total_dac & 0xFFu);
    return VB_OK;
}
