#ifndef VOLCA_BASS_HAL_SOC_H
#define VOLCA_BASS_HAL_SOC_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* WDT register offsets from VB_MMIO_WDT_BASE (0x40040000) */
#define VB_WDT_MOD_OFFSET  0x00u
#define VB_WDT_CR_OFFSET   0x04u
#define VB_WDT_DISABLE_KEY 0xB1u

/* CG register offsets from VB_MMIO_CG_BASE (0x40040200) */
#define VB_CG_SYSCR_OFFSET 0x00u
#define VB_CG_OSCCR_OFFSET 0x04u
#define VB_CG_PLLSEL_OFFSET 0x0Cu
#define VB_CG_ICRCG_OFFSET 0x14u

vb_status_t vb_hal_init(vb_hal_ctx_t *ctx, const vb_io_ops_t *ops, void *user_data);
vb_status_t vb_soc_wdt_disable(vb_hal_ctx_t *ctx);
vb_status_t vb_soc_enter_isr(vb_hal_ctx_t *ctx);
vb_status_t vb_soc_leave_isr(vb_hal_ctx_t *ctx);
vb_status_t vb_soc_set_isr_flag(vb_hal_ctx_t *ctx, uint8_t in_isr);
uint8_t     vb_soc_is_in_isr(const vb_hal_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_SOC_H */
