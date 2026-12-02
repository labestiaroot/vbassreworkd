#include "vb_internal.h"

static uint8_t vb_gpio_port_valid(uint8_t port) {
    switch (port) {
        case VB_GPIO_PORT_PA:
        case VB_GPIO_PORT_PB:
        case VB_GPIO_PORT_PE:
        case VB_GPIO_PORT_PF:
        case VB_GPIO_PORT_PG:
        case VB_GPIO_PORT_PH:
        case VB_GPIO_PORT_PJ:
        case VB_GPIO_PORT_PK:
            return 1u;
        default:
            return 0u;
    }
}

uint32_t vb_gpio_bitband_addr(uint8_t port, uint8_t pin) {
    uint32_t port_offset;
    if (vb_gpio_port_valid(port) == 0u || pin >= 8u) {
        return 0u;
    }
    port_offset = (uint32_t)port * VB_GPIO_PORT_STRIDE;
    return VB_MMIO_BITBAND_BASE + (port_offset * 32u) + ((uint32_t)pin * 4u);
}

vb_status_t vb_gpio_write_pin(vb_hal_ctx_t *ctx, uint8_t port, uint8_t pin, uint8_t val) {
    uint32_t bb_addr;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_write32 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    bb_addr = vb_gpio_bitband_addr(port, pin);
    if (bb_addr == 0u) {
        return VB_ERR_INVALID_ARG;
    }
    ctx->ops->mmio_write32(ctx, bb_addr, (val != 0u) ? 1u : 0u);
    return VB_OK;
}

vb_status_t vb_gpio_read_pin(vb_hal_ctx_t *ctx, uint8_t port, uint8_t pin, uint8_t *out_val) {
    uint32_t bb_addr;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_read32 == NULL || out_val == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    bb_addr = vb_gpio_bitband_addr(port, pin);
    if (bb_addr == 0u) {
        return VB_ERR_INVALID_ARG;
    }
    *out_val = (uint8_t)(ctx->ops->mmio_read32(ctx, bb_addr) & 1u);
    return VB_OK;
}

vb_status_t vb_gpio_set_vco_gate(vb_hal_ctx_t *ctx, uint8_t mask) {
    vb_status_t st;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->mmio_write32 == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    st = vb_gpio_write_pin(ctx, VB_GPIO_VCO_GATE_PORT, VB_GPIO_VCO1_GATE_PIN, (uint8_t)(mask & 0x01u));
    if (st != VB_OK) {
        return st;
    }
    st = vb_gpio_write_pin(ctx, VB_GPIO_VCO_GATE_PORT, VB_GPIO_VCO2_GATE_PIN, (uint8_t)((mask >> 1u) & 0x01u));
    if (st != VB_OK) {
        return st;
    }
    return vb_gpio_write_pin(ctx, VB_GPIO_VCO_GATE_PORT, VB_GPIO_VCO3_GATE_PIN, (uint8_t)((mask >> 2u) & 0x01u));
}
