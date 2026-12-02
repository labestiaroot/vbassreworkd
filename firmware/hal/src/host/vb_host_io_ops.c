#include "volca_bass_hal/vb_hal.h"
#include "volca_bass_hal/vb_host_io_ops.h"
#include "../common/vb_internal.h"

static vb_host_sim_t *vb_host_get_sim(vb_hal_ctx_t *ctx) {
    if (ctx == NULL || ctx->user_data == NULL) {
        return NULL;
    }
    return (vb_host_sim_t *)ctx->user_data;
}

static uint32_t vb_host_find_or_alloc_slot(vb_host_sim_t *sim, uint32_t aligned_addr, uint8_t create) {
    uint32_t i;
    for (i = 0u; i < VB_HOST_MMIO_SLOT_COUNT; ++i) {
        if (sim->mmio[i].valid != 0u && sim->mmio[i].addr == aligned_addr) {
            return i;
        }
    }
    if (create != 0u) {
        for (i = 0u; i < VB_HOST_MMIO_SLOT_COUNT; ++i) {
            if (sim->mmio[i].valid == 0u) {
                sim->mmio[i].addr = aligned_addr;
                sim->mmio[i].value = 0u;
                sim->mmio[i].valid = 1u;
                return i;
            }
        }
    }
    return VB_HOST_MMIO_SLOT_COUNT;
}

static uint32_t vb_host_mmio_read32(vb_hal_ctx_t *ctx, uint32_t addr) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    uint32_t idx;

    if (sim == NULL) {
        return 0u;
    }

    /* Translate Cortex-M3 peripheral bit-band alias (0x42000000..0x43FFFFFF) */
    if (addr >= 0x42000000u && addr < 0x44000000u) {
        uint32_t alias_off = addr - 0x42000000u;
        uint32_t byte_off = alias_off >> 5u;
        uint32_t bit = (alias_off >> 2u) & 0x07u;
        uint32_t word_addr = 0x40000000u + (byte_off & ~0x03u);
        uint32_t bit_pos = ((byte_off & 0x03u) * 8u) + bit;
        uint32_t word_val = vb_host_mmio_read32(ctx, word_addr);
        return (word_val >> bit_pos) & 1u;
    }

    idx = vb_host_find_or_alloc_slot(sim, addr & ~0x03u, 0u);
    if (idx >= VB_HOST_MMIO_SLOT_COUNT) {
        return 0u;
    }
    return sim->mmio[idx].value;
}

static void vb_host_mmio_write32(vb_hal_ctx_t *ctx, uint32_t addr, uint32_t val) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    uint32_t idx;

    if (sim == NULL) {
        return;
    }

    /* Track PSoC /RESET pulse on PG2 bit-band 0x42003008 */
    if (addr == 0x42003008u && (val & 1u) != 0u) {
        uint32_t prev = vb_host_mmio_read32(ctx, 0x42003008u);
        if (prev == 0u && sim->psoc_reset_count < 255u) {
            sim->psoc_reset_count = (uint8_t)(sim->psoc_reset_count + 1u);
        }
    }

    if (addr >= 0x42000000u && addr < 0x44000000u) {
        uint32_t alias_off = addr - 0x42000000u;
        uint32_t byte_off = alias_off >> 5u;
        uint32_t bit = (alias_off >> 2u) & 0x07u;
        uint32_t word_addr = 0x40000000u + (byte_off & ~0x03u);
        uint32_t bit_pos = ((byte_off & 0x03u) * 8u) + bit;
        uint32_t mask = 1u << bit_pos;

        idx = vb_host_find_or_alloc_slot(sim, word_addr, 1u);
        if (idx < VB_HOST_MMIO_SLOT_COUNT) {
            if ((val & 1u) != 0u) {
                sim->mmio[idx].value |= mask;
            } else {
                sim->mmio[idx].value &= ~mask;
            }
        }
        return;
    }

    idx = vb_host_find_or_alloc_slot(sim, addr & ~0x03u, 1u);
    if (idx < VB_HOST_MMIO_SLOT_COUNT) {
        sim->mmio[idx].value = val;
    }
}

static uint8_t vb_host_mmio_read8(vb_hal_ctx_t *ctx, uint32_t addr) {
    uint32_t word = vb_host_mmio_read32(ctx, addr & ~0x03u);
    uint32_t shift = (addr & 0x03u) * 8u;
    return (uint8_t)((word >> shift) & 0xFFu);
}

static void vb_host_mmio_write8(vb_hal_ctx_t *ctx, uint32_t addr, uint8_t val) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    uint32_t aligned = addr & ~0x03u;
    uint32_t shift = (addr & 0x03u) * 8u;
    uint32_t mask = 0xFFu << shift;
    uint32_t idx;

    if (sim == NULL) {
        return;
    }
    idx = vb_host_find_or_alloc_slot(sim, aligned, 1u);
    if (idx < VB_HOST_MMIO_SLOT_COUNT) {
        sim->mmio[idx].value = (sim->mmio[idx].value & ~mask) | ((uint32_t)val << shift);
    }
}

static int32_t vb_host_midi_tx_byte(vb_hal_ctx_t *ctx, uint8_t byte) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (sim->midi_tx_len >= VB_HOST_MIDI_TX_CAP) {
        return VB_ERR_BUFFER_FULL;
    }
    sim->midi_tx_buf[sim->midi_tx_len++] = byte;
    vb_host_mmio_write8(ctx, VB_MMIO_SIO0_BASE + VB_SIO0_SC0BUF_OFFSET, byte);
    return VB_OK;
}

static int32_t vb_host_flash_read_page(vb_hal_ctx_t *ctx, uint16_t page_idx, uint8_t *out_256b) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim == NULL || out_256b == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (page_idx >= VB_USER_FLASH_MAX_PAGES) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    vb_memcpy_u8(out_256b, sim->user_flash[page_idx], VB_USER_FLASH_PAGE_SIZE);
    return VB_OK;
}

static int32_t vb_host_flash_write_page(vb_hal_ctx_t *ctx, uint16_t page_idx, const uint8_t *in_256b) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    uint32_t i;
    if (sim == NULL || in_256b == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (sim->force_flash_error != 0u) {
        return VB_ERR_TIMEOUT;
    }
    if (page_idx >= VB_USER_FLASH_MAX_PAGES) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    /* NOR flash semantics: writes can only clear bits 1->0 */
    for (i = 0u; i < VB_USER_FLASH_PAGE_SIZE; ++i) {
        sim->user_flash[page_idx][i] &= in_256b[i];
    }
    return VB_OK;
}

static int32_t vb_host_flash_erase_user_sector(vb_hal_ctx_t *ctx) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (sim->force_flash_error != 0u) {
        return VB_ERR_TIMEOUT;
    }
    vb_memset_u8(sim->user_flash, 0xFFu, sizeof(sim->user_flash));
    sim->erase_count += 1u;
    return VB_OK;
}

static int32_t vb_host_psoc_i2c_xfer(vb_hal_ctx_t *ctx, const uint8_t *tx, uint8_t tx_len,
                                     uint8_t *rx, uint8_t rx_len) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (sim->force_i2c_timeout != 0u) {
        return VB_ERR_TIMEOUT;
    }
    if (tx == NULL || tx_len == 0u) {
        return VB_ERR_INVALID_ARG;
    }

    if (tx[0] == VB_PSOC_CMD_READ_VERSION && rx != NULL && rx_len >= 2u) {
        rx[0] = (uint8_t)((sim->psoc_version >> 8u) & 0xFFu);
        rx[1] = (uint8_t)(sim->psoc_version & 0xFFu);
        return VB_OK;
    }
    if (tx[0] == VB_PSOC_CMD_POLL_TOUCH && rx != NULL && rx_len >= 3u) {
        rx[0] = (uint8_t)(sim->psoc_touch_mask & 0xFFu);
        rx[1] = (uint8_t)((sim->psoc_touch_mask >> 8u) & 0xFFu);
        rx[2] = sim->psoc_panel_mask;
        return VB_OK;
    }
    return VB_ERR_INVALID_ARG;
}

static uint32_t vb_host_tick_us(vb_hal_ctx_t *ctx) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim == NULL) {
        return 0u;
    }
    sim->sim_tick_us += 10u;
    return sim->sim_tick_us;
}

static uint32_t vb_host_irq_lock(vb_hal_ctx_t *ctx) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    uint32_t prev = 0u;
    if (sim != NULL) {
        prev = sim->irq_depth;
        sim->irq_depth += 1u;
    }
    return prev;
}

static void vb_host_irq_unlock(vb_hal_ctx_t *ctx, uint32_t key) {
    vb_host_sim_t *sim = vb_host_get_sim(ctx);
    if (sim != NULL) {
        sim->irq_depth = key;
    }
}

vb_status_t vb_host_sim_reset(vb_host_sim_t *sim) {
    if (sim == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(sim, sizeof(*sim));
    vb_memset_u8(sim->user_flash, 0xFFu, sizeof(sim->user_flash));
    sim->psoc_version = VB_PSOC_EXPECTED_VER;
    return VB_OK;
}

vb_status_t vb_host_init_io_ops(vb_host_sim_t *sim, vb_io_ops_t *out_ops) {
    if (sim == NULL || out_ops == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    out_ops->mmio_read32 = vb_host_mmio_read32;
    out_ops->mmio_write32 = vb_host_mmio_write32;
    out_ops->mmio_read8 = vb_host_mmio_read8;
    out_ops->mmio_write8 = vb_host_mmio_write8;
    out_ops->midi_tx_byte = vb_host_midi_tx_byte;
    out_ops->flash_read_page = vb_host_flash_read_page;
    out_ops->flash_write_page = vb_host_flash_write_page;
    out_ops->flash_erase_user_sector = vb_host_flash_erase_user_sector;
    out_ops->psoc_i2c_xfer = vb_host_psoc_i2c_xfer;
    out_ops->tick_us = vb_host_tick_us;
    out_ops->irq_lock = vb_host_irq_lock;
    out_ops->irq_unlock = vb_host_irq_unlock;
    return VB_OK;
}

uint32_t vb_host_mmio_peek32(const vb_host_sim_t *sim, uint32_t addr) {
    uint32_t i;
    uint32_t aligned = addr & ~0x03u;
    if (sim == NULL) {
        return 0u;
    }
    for (i = 0u; i < VB_HOST_MMIO_SLOT_COUNT; ++i) {
        if (sim->mmio[i].valid != 0u && sim->mmio[i].addr == aligned) {
            return sim->mmio[i].value;
        }
    }
    return 0u;
}
