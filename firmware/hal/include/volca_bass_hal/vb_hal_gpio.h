#ifndef VOLCA_BASS_HAL_GPIO_H
#define VOLCA_BASS_HAL_GPIO_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VB_GPIO_PORT_PA 0u
#define VB_GPIO_PORT_PB 1u
#define VB_GPIO_PORT_PE 4u
#define VB_GPIO_PORT_PF 5u
#define VB_GPIO_PORT_PG 6u
#define VB_GPIO_PORT_PH 7u
#define VB_GPIO_PORT_PJ 9u
#define VB_GPIO_PORT_PK 10u

#define VB_GPIO_PORT_STRIDE 0x40u
#define VB_GPIO_DATA_OFFSET 0x00u

/* Canonical hardware pins (hardware-truth-reconciled.json) */
#define VB_GPIO_PSOC_RESET_PORT VB_GPIO_PORT_PG
#define VB_GPIO_PSOC_RESET_PIN  2u

/* VCO 1..3 gate outputs on Port B pins 1..3 (mask bits 0..2) */
#define VB_GPIO_VCO_GATE_PORT   VB_GPIO_PORT_PB
#define VB_GPIO_VCO1_GATE_PIN   1u
#define VB_GPIO_VCO2_GATE_PIN   2u
#define VB_GPIO_VCO3_GATE_PIN   3u

uint32_t    vb_gpio_bitband_addr(uint8_t port, uint8_t pin);
vb_status_t vb_gpio_write_pin(vb_hal_ctx_t *ctx, uint8_t port, uint8_t pin, uint8_t val);
vb_status_t vb_gpio_read_pin(vb_hal_ctx_t *ctx, uint8_t port, uint8_t pin, uint8_t *out_val);
vb_status_t vb_gpio_set_vco_gate(vb_hal_ctx_t *ctx, uint8_t mask);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_GPIO_H */
