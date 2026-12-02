#include "vb_internal.h"

vb_status_t vb_hal_init(vb_hal_ctx_t *ctx, const vb_io_ops_t *ops, void *user_data) {
    if (ctx == NULL || ops == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ops->mmio_read32 == NULL || ops->mmio_write32 == NULL ||
        ops->mmio_read8 == NULL || ops->mmio_write8 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    ctx->ops = ops;
    ctx->user_data = user_data;
    ctx->in_isr = 0u;
    ctx->initialized = 1u;
    ctx->reserved[0] = 0u;
    ctx->reserved[1] = 0u;
    return VB_OK;
}

vb_status_t vb_soc_wdt_disable(vb_hal_ctx_t *ctx) {
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_write8 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    ctx->ops->mmio_write8(ctx, VB_MMIO_WDT_BASE + VB_WDT_MOD_OFFSET, 0x00u);
    ctx->ops->mmio_write8(ctx, VB_MMIO_WDT_BASE + VB_WDT_CR_OFFSET, VB_WDT_DISABLE_KEY);
    return VB_OK;
}

vb_status_t vb_soc_enter_isr(vb_hal_ctx_t *ctx) {
    if (ctx == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr < 255u) {
        ctx->in_isr = (uint8_t)(ctx->in_isr + 1u);
    }
    return VB_OK;
}

vb_status_t vb_soc_leave_isr(vb_hal_ctx_t *ctx) {
    if (ctx == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr > 0u) {
        ctx->in_isr = (uint8_t)(ctx->in_isr - 1u);
    }
    return VB_OK;
}

vb_status_t vb_soc_set_isr_flag(vb_hal_ctx_t *ctx, uint8_t in_isr) {
    if (ctx == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    ctx->in_isr = (in_isr != 0u) ? 1u : 0u;
    return VB_OK;
}

uint8_t vb_soc_is_in_isr(const vb_hal_ctx_t *ctx) {
    if (ctx == NULL) {
        return 0u;
    }
    return ctx->in_isr;
}
