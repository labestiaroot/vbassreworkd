#include "vb_internal.h"

/* ------------------------------------------------------------------------- */
/* Self-Contained Freestanding SHA-256 (for VB-SAFE-02 PSoC Image Check)     */
/* ------------------------------------------------------------------------- */

static const uint32_t vb_sha256_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t vb_rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

typedef struct vb_sha256_ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  buf[64];
    uint32_t buflen;
} vb_sha256_ctx_t;

static void vb_sha256_transform(vb_sha256_ctx_t *ctx, const uint8_t block[64]) {
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    uint32_t i;

    for (i = 0u; i < 16u; ++i) {
        w[i] = ((uint32_t)block[i * 4u] << 24u) |
               ((uint32_t)block[i * 4u + 1u] << 16u) |
               ((uint32_t)block[i * 4u + 2u] << 8u) |
               ((uint32_t)block[i * 4u + 3u]);
    }
    for (i = 16u; i < 64u; ++i) {
        uint32_t s0 = vb_rotr32(w[i - 15u], 7u) ^ vb_rotr32(w[i - 15u], 18u) ^ (w[i - 15u] >> 3u);
        uint32_t s1 = vb_rotr32(w[i - 2u], 17u) ^ vb_rotr32(w[i - 2u], 19u) ^ (w[i - 2u] >> 10u);
        w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }

    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];
    e = ctx->state[4];
    f = ctx->state[5];
    g = ctx->state[6];
    h = ctx->state[7];

    for (i = 0u; i < 64u; ++i) {
        uint32_t S1 = vb_rotr32(e, 6u) ^ vb_rotr32(e, 11u) ^ vb_rotr32(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + vb_sha256_k[i] + w[i];
        uint32_t S0 = vb_rotr32(a, 2u) ^ vb_rotr32(a, 13u) ^ vb_rotr32(a, 22u);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

static void vb_sha256_compute(const uint8_t *data, uint32_t len, uint8_t out_hash[32]) {
    vb_sha256_ctx_t ctx;
    uint32_t i;

    ctx.state[0] = 0x6a09e667u;
    ctx.state[1] = 0xbb67ae85u;
    ctx.state[2] = 0x3c6ef372u;
    ctx.state[3] = 0xa54ff53au;
    ctx.state[4] = 0x510e527fu;
    ctx.state[5] = 0x9b05688cu;
    ctx.state[6] = 0x1f83d9abu;
    ctx.state[7] = 0x5be0cd19u;
    ctx.bitlen = 0u;
    ctx.buflen = 0u;

    for (i = 0u; i < len; ++i) {
        ctx.buf[ctx.buflen++] = data[i];
        if (ctx.buflen == 64u) {
            vb_sha256_transform(&ctx, ctx.buf);
            ctx.bitlen += 512u;
            ctx.buflen = 0u;
        }
    }

    ctx.bitlen += (uint64_t)ctx.buflen * 8u;
    ctx.buf[ctx.buflen++] = 0x80u;
    if (ctx.buflen > 56u) {
        while (ctx.buflen < 64u) {
            ctx.buf[ctx.buflen++] = 0x00u;
        }
        vb_sha256_transform(&ctx, ctx.buf);
        ctx.buflen = 0u;
    }
    while (ctx.buflen < 56u) {
        ctx.buf[ctx.buflen++] = 0x00u;
    }
    for (i = 0u; i < 8u; ++i) {
        ctx.buf[56u + i] = (uint8_t)((ctx.bitlen >> ((7u - i) * 8u)) & 0xFFu);
    }
    vb_sha256_transform(&ctx, ctx.buf);

    for (i = 0u; i < 8u; ++i) {
        out_hash[i * 4u]      = (uint8_t)((ctx.state[i] >> 24u) & 0xFFu);
        out_hash[i * 4u + 1u] = (uint8_t)((ctx.state[i] >> 16u) & 0xFFu);
        out_hash[i * 4u + 2u] = (uint8_t)((ctx.state[i] >> 8u) & 0xFFu);
        out_hash[i * 4u + 3u] = (uint8_t)(ctx.state[i] & 0xFFu);
    }
}

/* ------------------------------------------------------------------------- */
/* FSK CRC-16 (poly 0x8408 reflected, init 0xFFFF — matches SyroFunc_CRC16_rev) */
/* ------------------------------------------------------------------------- */

uint16_t vb_safety_crc16_fsk(const uint8_t *data, uint32_t len) {
    uint16_t crc = 0xFFFFu;
    uint32_t i;
    uint8_t bit;

    if (data == NULL && len > 0u) {
        return 0u;
    }

    for (i = 0u; i < len; ++i) {
        crc ^= (uint16_t)data[i];
        for (bit = 0u; bit < 8u; ++bit) {
            if ((crc & 0x0001u) != 0u) {
                crc = (uint16_t)((crc >> 1u) ^ 0x8408u);
            } else {
                crc = (uint16_t)(crc >> 1u);
            }
        }
    }
    return crc;
}

static uint8_t vb_ranges_overlap(uint32_t a_start, uint32_t a_end_excl,
                                 uint32_t b_start, uint32_t b_end_excl) {
    return (a_start < b_end_excl && b_start < a_end_excl) ? 1u : 0u;
}

vb_status_t vb_safety_validate_sram_addr(uint32_t addr, uint32_t size) {
    uint32_t end;
    if (size == 0u || addr > (0xFFFFFFFFu - size)) {
        return VB_ERR_INVALID_ARG;
    }
    end = addr + size;

    /* VB-SAFE-06: volatile RAM Flash overlay 0x20000000..0x200001FF */
    if (vb_ranges_overlap(addr, end, VB_SRAM_OVERLAY_START, VB_SRAM_OVERLAY_END) != 0u) {
        return VB_ERR_SAFETY_SRAM_OVERLAY;
    }

    /* VB-SAFE-07: REWORKD SRAM must stay within 0x20001BB4..0x20001C7F */
    if (addr < VB_REWORKD_SRAM_BASE || end > VB_REWORKD_SRAM_EXT_END) {
        return VB_ERR_SAFETY_SRAM_STACK;
    }

    return VB_OK;
}

vb_status_t vb_safety_validate_cave_range(uint32_t addr, uint32_t size,
                                          uint8_t allow_v201_overlap) {
    uint32_t end;
    uint32_t min_start = (allow_v201_overlap != 0u)
                         ? VB_REWORKD_CAVE_START
                         : VB_REWORKD_CAVE_V201_START;

    if (size == 0u || addr > (0xFFFFFFFFu - size)) {
        return VB_ERR_INVALID_ARG;
    }
    end = addr + size;

    /* VB-SAFE-02: PSoC 1 image 0xE000..0xFFFF is strictly forbidden */
    if (vb_ranges_overlap(addr, end, VB_PSOC_IMAGE_START, VB_PSOC_IMAGE_END + 1u) != 0u) {
        return VB_ERR_SAFETY_PSOC_IMAGE;
    }

    /* VB-SAFE-03: code cave bounds */
    if (addr < min_start || end > (VB_REWORKD_CAVE_END + 1u)) {
        return VB_ERR_SAFETY_CAVE_BOUNDS;
    }

    return VB_OK;
}

vb_status_t vb_safety_validate_patch_range(uint32_t addr, uint32_t size) {
    uint32_t end;
    if (size == 0u || addr > (0xFFFFFFFFu - size)) {
        return VB_ERR_INVALID_ARG;
    }
    end = addr + size;

    /* VB-SAFE-01: < 0x0400 forbidden except exact version header 0x01FC..0x01FD */
    if (addr < VB_BOOT_PROTECTED_END) {
        if (!(addr >= VB_VERSION_OFFSET && end <= (VB_VERSION_OFFSET + 2u))) {
            return VB_ERR_SAFETY_VECTOR_BOOT;
        }
    }

    /* VB-SAFE-10: VCO calibration region 0x6794..0x6F4B */
    if (vb_ranges_overlap(addr, end, VB_CALIB_START, VB_CALIB_END + 1u) != 0u) {
        return VB_ERR_CALIB_INTEGRITY;
    }

    /* VB-SAFE-02: PSoC 1 image 0xE000..0xFFFF */
    if (vb_ranges_overlap(addr, end, VB_PSOC_IMAGE_START, VB_PSOC_IMAGE_END + 1u) != 0u) {
        return VB_ERR_SAFETY_PSOC_IMAGE;
    }

    return VB_OK;
}

vb_status_t vb_safety_check_downgrade_unlock(const uint8_t *fw_64k, uint32_t len,
                                             uint16_t baseline_version) {
    uint16_t ver;
    uint8_t unlocked;

    if (fw_64k == NULL || len != VB_MAIN_FLASH_SIZE) {
        return VB_ERR_SAFETY_BIN_FORMAT;
    }
    ver = vb_read_u16_be(fw_64k + VB_VERSION_OFFSET);
    unlocked = (fw_64k[VB_DOWNGRADE_GUARD_ADDR] == 0x00u &&
                fw_64k[VB_DOWNGRADE_GUARD_ADDR + 1u] == 0xBFu) ? 1u : 0u;

    if (ver <= baseline_version && unlocked == 0u) {
        return VB_ERR_SAFETY_DOWNGRADE;
    }
    return VB_OK;
}

vb_status_t vb_safety_validate_image(const uint8_t *fw_64k, uint32_t len,
                                     const uint8_t *baseline_psoc_sha256,
                                     vb_safety_report_t *out_report) {
    vb_safety_report_t rep;
    uint32_t i;
    uint16_t word_sum = 0u;
    uint8_t v201_nonzero = 0u;
    uint8_t psoc_hash[32];

    vb_memzero(&rep, sizeof(rep));
    rep.size_bytes = len;
    rep.first_error = VB_OK;

    if (fw_64k == NULL || len != VB_MAIN_FLASH_SIZE) {
        rep.violation_mask |= VB_SAFE_BIT(4u);
        rep.first_error = VB_ERR_SAFETY_BIN_FORMAT;
        if (out_report != NULL) {
            *out_report = rep;
        }
        return VB_ERR_SAFETY_BIN_FORMAT;
    }

    rep.korg_magic = vb_read_u32_le(fw_64k + VB_KORG_HEADER_OFFSET);
    rep.device_id = vb_read_u32_le(fw_64k + VB_KORG_HEADER_OFFSET + 4u);
    rep.version_u16 = vb_read_u16_be(fw_64k + VB_VERSION_OFFSET);
    rep.psoc_version_u16 = vb_read_u16_be(fw_64k + VB_PSOC_VERSION_OFFSET);
    rep.downgrade_unlocked = (fw_64k[VB_DOWNGRADE_GUARD_ADDR] == 0x00u &&
                              fw_64k[VB_DOWNGRADE_GUARD_ADDR + 1u] == 0xBFu) ? 1u : 0u;
    rep.fsk_crc16 = vb_safety_crc16_fsk(fw_64k, VB_MAIN_FLASH_SIZE);

    for (i = 0u; i < VB_MAIN_FLASH_SIZE; i += 2u) {
        word_sum = (uint16_t)(word_sum + vb_read_u16_le(fw_64k + i));
    }
    rep.full_checksum_u16 = word_sum;

    for (i = VB_REWORKD_CAVE_START; i < VB_REWORKD_CAVE_V201_START; ++i) {
        if (fw_64k[i] != 0x00u) {
            v201_nonzero = 1u;
            break;
        }
    }
    rep.v201_cave_occupied = v201_nonzero;

    /* VB-SAFE-04: KORG header & DevID validation */
    if (rep.korg_magic != VB_KORG_MAGIC_U32 || rep.device_id != VB_DEVICE_ID_FSK_LE) {
        rep.violation_mask |= VB_SAFE_BIT(4u);
        if (rep.first_error == VB_OK) {
            rep.first_error = VB_ERR_SAFETY_BIN_FORMAT;
        }
    }

    /* VB-SAFE-02: PSoC image version & optional baseline SHA-256 */
    rep.psoc_hash_ok = 1u;
    if (rep.psoc_version_u16 != VB_PSOC_EXPECTED_VER) {
        rep.psoc_hash_ok = 0u;
        rep.violation_mask |= VB_SAFE_BIT(2u);
        if (rep.first_error == VB_OK) {
            rep.first_error = VB_ERR_SAFETY_PSOC_IMAGE;
        }
    } else if (baseline_psoc_sha256 != NULL) {
        vb_sha256_compute(fw_64k + VB_PSOC_IMAGE_START, VB_PSOC_IMAGE_SIZE, psoc_hash);
        if (vb_memcmp_u8(psoc_hash, baseline_psoc_sha256, 32u) != 0) {
            rep.psoc_hash_ok = 0u;
            rep.violation_mask |= VB_SAFE_BIT(2u);
            if (rep.first_error == VB_OK) {
                rep.first_error = VB_ERR_SAFETY_PSOC_IMAGE;
            }
        }
    }

    /* VB-SAFE-05: Downgrade guard check against v1.02 baseline */
    if (rep.version_u16 <= 0x0102u && rep.downgrade_unlocked == 0u) {
        rep.violation_mask |= VB_SAFE_BIT(5u);
    }

    rep.calib_ok = 1u;

    if (out_report != NULL) {
        *out_report = rep;
    }
    return (vb_status_t)rep.first_error;
}
