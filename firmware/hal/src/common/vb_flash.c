#include "vb_internal.h"

vb_status_t vb_flash_glob_validate(const vb_glob_record_t *rec) {
    if (rec == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (rec->header != VB_GLOB_MAGIC_U32 || rec->trailer != VB_GLOB_MAGIC_U32) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    if (rec->midi_channel >= 16u) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    return VB_OK;
}

uint8_t vb_flash_glob_get_reworkd_flags(uint16_t flags_u16) {
    return (uint8_t)((flags_u16 & VB_GLOB_REWORKD_MASK) >> 8u);
}

uint16_t vb_flash_glob_set_reworkd_flags(uint16_t flags_u16, uint8_t reworkd_u8) {
    /* VB-SAFE-08: preserve stock bits 0..7 verbatim, write only bits 8..15 */
    uint16_t stock_bits = (uint16_t)(flags_u16 & VB_GLOB_STOCK_MASK);
    uint16_t reworkd_bits = (uint16_t)(((uint16_t)reworkd_u8 << 8u) & VB_GLOB_REWORKD_MASK);
    return (uint16_t)(stock_bits | reworkd_bits);
}

vb_status_t vb_flash_pattern_set_step_vel(vb_pattern_slot_t *slot, uint8_t step, uint8_t vel) {
    uint8_t clamped;
    if (slot == NULL || step >= 16u) {
        return VB_ERR_INVALID_ARG;
    }
    clamped = vb_midi_clamp7((int32_t)vel);
    if (clamped == 0u) {
        clamped = 1u;
    }
    slot->step_velocity[step] = clamped;
    return VB_OK;
}

uint8_t vb_flash_pattern_get_step_vel(const vb_pattern_slot_t *slot, uint8_t step) {
    if (slot == NULL || step >= 16u) {
        return 0u;
    }
    return (uint8_t)(slot->step_velocity[step] & 0x7Fu);
}

vb_status_t vb_flash_write_user_page(vb_hal_ctx_t *ctx, uint16_t page_idx, const uint8_t *in_256b) {
    int32_t rc;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->flash_write_page == NULL || in_256b == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }
    if (page_idx >= VB_USER_FLASH_MAX_PAGES) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }
    rc = ctx->ops->flash_write_page(ctx, page_idx, in_256b);
    return (rc < 0) ? (vb_status_t)rc : VB_OK;
}

vb_status_t vb_flash_store_init(vb_flash_store_t *store, vb_hal_ctx_t *ctx) {
    uint8_t page_buf[VB_USER_FLASH_PAGE_SIZE];
    uint16_t page;
    uint16_t first_blank = VB_USER_FLASH_MAX_PAGES;
    uint16_t last_glob_page = 0xFFFFu;

    if (store == NULL || ctx == NULL || ctx->ops == NULL || ctx->ops->flash_read_page == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }

    vb_memzero(store, sizeof(*store));
    store->glob.header = VB_GLOB_MAGIC_U32;
    store->glob.flags = VB_GLOB_DEFAULT_FLAGS;
    store->glob.midi_channel = 0u;
    store->glob.trailer = VB_GLOB_MAGIC_U32;
    store->last_glob_page = 0xFFFFu;

    for (page = 0u; page < VB_USER_FLASH_MAX_PAGES; ++page) {
        int32_t rc = ctx->ops->flash_read_page(ctx, page, page_buf);
        uint32_t hdr;
        uint32_t trl;
        if (rc < 0) {
            return (vb_status_t)rc;
        }
        hdr = vb_read_u32_le(page_buf);
        if (hdr == 0xFFFFFFFFu) {
            if (first_blank == VB_USER_FLASH_MAX_PAGES) {
                first_blank = page;
            }
            continue;
        }
        if (hdr == VB_GLOB_MAGIC_U32) {
            trl = vb_read_u32_le(page_buf + 0xFCu);
            if (trl == VB_GLOB_MAGIC_U32 && page_buf[0x0Au] < 16u) {
                vb_memcpy_u8(&store->glob, page_buf, sizeof(vb_glob_record_t));
                last_glob_page = page;
                store->has_valid_glob = 1u;
            }
        }
    }

    store->next_free_page = first_blank;
    store->last_glob_page = last_glob_page;
    return VB_OK;
}

vb_status_t vb_flash_store_commit_glob(vb_flash_store_t *store, vb_hal_ctx_t *ctx) {
    uint8_t page_buf[VB_USER_FLASH_PAGE_SIZE];
    int32_t rc;

    if (store == NULL || ctx == NULL || ctx->ops == NULL ||
        ctx->ops->flash_write_page == NULL || ctx->ops->flash_erase_user_sector == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ctx->in_isr != 0u) {
        return VB_ERR_SAFETY_ISR_LATENCY;
    }

    store->glob.header = VB_GLOB_MAGIC_U32;
    store->glob.trailer = VB_GLOB_MAGIC_U32;
    if (vb_flash_glob_validate(&store->glob) != VB_OK) {
        return VB_ERR_SAFETY_GLOB_BITS;
    }

    if (store->next_free_page >= VB_USER_FLASH_MAX_PAGES) {
        rc = ctx->ops->flash_erase_user_sector(ctx);
        if (rc < 0) {
            return (vb_status_t)rc;
        }
        store->next_free_page = 0u;
        store->erase_count = (uint16_t)(store->erase_count + 1u);
    }

    vb_memcpy_u8(page_buf, &store->glob, sizeof(vb_glob_record_t));
    rc = ctx->ops->flash_write_page(ctx, store->next_free_page, page_buf);
    if (rc < 0) {
        return (vb_status_t)rc;
    }

    store->last_glob_page = store->next_free_page;
    store->next_free_page = (uint16_t)(store->next_free_page + 1u);
    store->has_valid_glob = 1u;
    store->dirty = 0u;
    return VB_OK;
}
