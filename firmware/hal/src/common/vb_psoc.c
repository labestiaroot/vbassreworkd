#include "vb_internal.h"

vb_status_t vb_psoc_reset_pulse(vb_hal_ctx_t *ctx) {
    vb_status_t st;
    if (ctx == NULL || ctx->ops == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }
    st = vb_gpio_write_pin(ctx, VB_GPIO_PSOC_RESET_PORT, VB_GPIO_PSOC_RESET_PIN, 0u);
    if (st != VB_OK) {
        return st;
    }
    if (ctx->ops->tick_us != NULL) {
        (void)ctx->ops->tick_us(ctx);
    }
    return vb_gpio_write_pin(ctx, VB_GPIO_PSOC_RESET_PORT, VB_GPIO_PSOC_RESET_PIN, 1u);
}

vb_status_t vb_psoc_read_version(vb_hal_ctx_t *ctx, uint16_t *out_u16) {
    uint8_t tx[1];
    uint8_t rx[2];
    int32_t rc;

    if (ctx == NULL || ctx->ops == NULL || out_u16 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }
    if (ctx->ops->psoc_i2c_xfer == NULL) {
        return VB_ERR_INVALID_ARG;
    }

    tx[0] = VB_PSOC_CMD_READ_VERSION;
    rx[0] = 0u;
    rx[1] = 0u;
    rc = ctx->ops->psoc_i2c_xfer(ctx, tx, 1u, rx, 2u);
    if (rc < 0) {
        return (vb_status_t)rc;
    }
    *out_u16 = vb_read_u16_be(rx);
    return VB_OK;
}

vb_status_t vb_psoc_poll_touch(vb_hal_ctx_t *ctx, uint16_t *out_touch_mask_u16,
                               uint8_t *out_panel_u8) {
    uint8_t tx[1];
    uint8_t rx[3];
    int32_t rc;

    if (ctx == NULL || ctx->ops == NULL ||
        out_touch_mask_u16 == NULL || out_panel_u8 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }
    if (ctx->ops->psoc_i2c_xfer == NULL) {
        return VB_ERR_INVALID_ARG;
    }

    tx[0] = VB_PSOC_CMD_POLL_TOUCH;
    rx[0] = 0u;
    rx[1] = 0u;
    rx[2] = 0u;
    rc = ctx->ops->psoc_i2c_xfer(ctx, tx, 1u, rx, 3u);
    if (rc < 0) {
        return (vb_status_t)rc;
    }
    *out_touch_mask_u16 = vb_read_u16_le(rx);
    *out_panel_u8 = rx[2];
    return VB_OK;
}
