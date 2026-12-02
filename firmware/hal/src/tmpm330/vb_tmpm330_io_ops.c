#include "volca_bass_hal/vb_hal.h"
#include "volca_bass_hal/vb_tmpm330_io_ops.h"
#include "../common/vb_internal.h"

/* Verified TMPM330 MMIO Offsets */
#define VB_REG_PTR32(addr) ((volatile uint32_t *)(uintptr_t)(addr))
#define VB_REG_PTR8(addr)  ((volatile uint8_t *)(uintptr_t)(addr))

#define VB_SBI0_CR0        (VB_MMIO_SBI0_BASE + 0x00u)
#define VB_SBI0_CR1        (VB_MMIO_SBI0_BASE + 0x04u)
#define VB_SBI0_DBR        (VB_MMIO_SBI0_BASE + 0x08u)
#define VB_SBI0_SR         (VB_MMIO_SBI0_BASE + 0x10u)

#define VB_SIO0_BUF        (VB_MMIO_SIO0_BASE + 0x04u)
#define VB_SIO0_MOD1       (VB_MMIO_SIO0_BASE + 0x10u)

#define VB_TMRB7_UC        (VB_MMIO_TMRB_BASE + (7u * 0x40u) + 0x1Cu)

#define VB_FC_STATUS       VB_MMIO_FC_BASE
#define VB_FC_KEY1_ADDR    0x0000AA00u
#define VB_FC_KEY2_ADDR    0x00005400u
#define VB_USER_FLASH_BASE 0x00010000u

#define VB_IO_POLL_LIMIT   100000u

static uint32_t vb_tmpm330_mmio_read32(vb_hal_ctx_t *ctx, uint32_t addr) {
    (void)ctx;
    return *VB_REG_PTR32(addr);
}

static void vb_tmpm330_mmio_write32(vb_hal_ctx_t *ctx, uint32_t addr, uint32_t val) {
    (void)ctx;
    *VB_REG_PTR32(addr) = val;
}

static uint8_t vb_tmpm330_mmio_read8(vb_hal_ctx_t *ctx, uint32_t addr) {
    (void)ctx;
    return *VB_REG_PTR8(addr);
}

static void vb_tmpm330_mmio_write8(vb_hal_ctx_t *ctx, uint32_t addr, uint8_t val) {
    (void)ctx;
    *VB_REG_PTR8(addr) = val;
}

static int32_t vb_tmpm330_midi_tx_byte(vb_hal_ctx_t *ctx, uint8_t byte) {
    (void)ctx;
    *VB_REG_PTR8(VB_SIO0_BUF) = byte;
    return VB_OK;
}

static int32_t vb_tmpm330_flash_wait_ready(void) {
    uint32_t spins = 0u;
    while ((*VB_REG_PTR32(VB_FC_STATUS) & 0x01u) == 0u) {
        spins += 1u;
        if (spins >= VB_IO_POLL_LIMIT) {
            return VB_ERR_TIMEOUT;
        }
    }
    return VB_OK;
}

static int32_t vb_tmpm330_flash_read_page(vb_hal_ctx_t *ctx, uint16_t page_idx, uint8_t *out_256b) {
    uint32_t src_addr;
    const volatile uint8_t *flash_ptr;
    uint32_t i;

    (void)ctx;
    if (out_256b == NULL || page_idx >= VB_USER_FLASH_MAX_PAGES) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    src_addr = VB_USER_FLASH_BASE + ((uint32_t)page_idx * VB_USER_FLASH_PAGE_SIZE);
    flash_ptr = (const volatile uint8_t *)(uintptr_t)src_addr;
    for (i = 0u; i < VB_USER_FLASH_PAGE_SIZE; ++i) {
        out_256b[i] = flash_ptr[i];
    }
    return VB_OK;
}

static int32_t vb_tmpm330_flash_write_page(vb_hal_ctx_t *ctx, uint16_t page_idx, const uint8_t *in_256b) {
    uint32_t dst_addr;
    uint32_t i;
    int32_t st;

    if (ctx != NULL && ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }
    if (in_256b == NULL || page_idx >= VB_USER_FLASH_MAX_PAGES) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }

    dst_addr = VB_USER_FLASH_BASE + ((uint32_t)page_idx * VB_USER_FLASH_PAGE_SIZE);
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xAAu;
    *VB_REG_PTR32(VB_FC_KEY2_ADDR) = 0x55u;
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xA0u;

    for (i = 0u; i < VB_USER_FLASH_PAGE_SIZE; i += 4u) {
        uint32_t word = vb_read_u32_le(in_256b + i);
        *VB_REG_PTR32(dst_addr + i) = word;
    }

    st = vb_tmpm330_flash_wait_ready();
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xF0u;
    return st;
}

static int32_t vb_tmpm330_flash_erase_user_sector(vb_hal_ctx_t *ctx) {
    int32_t st;

    if (ctx != NULL && ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }

    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xAAu;
    *VB_REG_PTR32(VB_FC_KEY2_ADDR) = 0x55u;
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0x80u;
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xAAu;
    *VB_REG_PTR32(VB_FC_KEY2_ADDR) = 0x55u;
    *VB_REG_PTR32(VB_USER_FLASH_BASE) = 0x30u;

    st = vb_tmpm330_flash_wait_ready();
    *VB_REG_PTR32(VB_FC_KEY1_ADDR) = 0xF0u;
    return st;
}

static int32_t vb_tmpm330_sbi_wait_pin(void) {
    uint32_t spins = 0u;
    while ((*VB_REG_PTR8(VB_SBI0_SR) & 0x10u) != 0u) {
        spins += 1u;
        if (spins >= VB_IO_POLL_LIMIT) {
            return VB_ERR_TIMEOUT;
        }
    }
    return VB_OK;
}

static int32_t vb_tmpm330_psoc_i2c_xfer(vb_hal_ctx_t *ctx, const uint8_t *tx, uint8_t tx_len,
                                        uint8_t *rx, uint8_t rx_len) {
    uint8_t i;
    int32_t st;

    if (ctx != NULL && ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }

    if (tx != NULL && tx_len > 0u) {
        *VB_REG_PTR8(VB_SBI0_DBR) = (uint8_t)(VB_PSOC_I2C_ADDR << 1u);
        *VB_REG_PTR8(VB_SBI0_SR) = 0xF8u; /* START + TX */
        st = vb_tmpm330_sbi_wait_pin();
        if (st < 0) {
            *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u; /* STOP */
            return st;
        }
        for (i = 0u; i < tx_len; ++i) {
            *VB_REG_PTR8(VB_SBI0_DBR) = tx[i];
            st = vb_tmpm330_sbi_wait_pin();
            if (st < 0) {
                *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u;
                return st;
            }
        }
        if (rx == NULL || rx_len == 0u) {
            *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u;
        }
    }

    if (rx != NULL && rx_len > 0u) {
        *VB_REG_PTR8(VB_SBI0_DBR) = (uint8_t)((VB_PSOC_I2C_ADDR << 1u) | 0x01u);
        *VB_REG_PTR8(VB_SBI0_SR) = 0xC8u; /* RESTART + RX */
        st = vb_tmpm330_sbi_wait_pin();
        if (st < 0) {
            *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u;
            return st;
        }
        for (i = 0u; i < rx_len; ++i) {
            st = vb_tmpm330_sbi_wait_pin();
            if (st < 0) {
                *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u;
                return st;
            }
            rx[i] = *VB_REG_PTR8(VB_SBI0_DBR);
        }
        *VB_REG_PTR8(VB_SBI0_SR) = 0xD8u;
    }

    return VB_OK;
}

static uint32_t vb_tmpm330_tick_us(vb_hal_ctx_t *ctx) {
    (void)ctx;
    return *VB_REG_PTR32(VB_TMRB7_UC);
}

static uint32_t vb_tmpm330_irq_lock(vb_hal_ctx_t *ctx) {
    uint32_t primask = 0u;
    (void)ctx;
#if defined(__arm__)
    __asm__ volatile ("mrs %0, primask\n\tcpsid i" : "=r"(primask) :: "memory");
#endif
    return primask;
}

static void vb_tmpm330_irq_unlock(vb_hal_ctx_t *ctx, uint32_t key) {
    (void)ctx;
#if defined(__arm__)
    __asm__ volatile ("msr primask, %0" :: "r"(key) : "memory");
#else
    (void)key;
#endif
}

static const vb_io_ops_t vb_tmpm330_ops_table = {
    vb_tmpm330_mmio_read32,
    vb_tmpm330_mmio_write32,
    vb_tmpm330_mmio_read8,
    vb_tmpm330_mmio_write8,
    vb_tmpm330_midi_tx_byte,
    vb_tmpm330_flash_read_page,
    vb_tmpm330_flash_write_page,
    vb_tmpm330_flash_erase_user_sector,
    vb_tmpm330_psoc_i2c_xfer,
    vb_tmpm330_tick_us,
    vb_tmpm330_irq_lock,
    vb_tmpm330_irq_unlock
};

const vb_io_ops_t *vb_tmpm330_default_io_ops(void) {
    return &vb_tmpm330_ops_table;
}
