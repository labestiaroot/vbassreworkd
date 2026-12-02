#ifndef VOLCA_BASS_HAL_MIDI_H
#define VOLCA_BASS_HAL_MIDI_H

#include "volca_bass_hal/vb_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* SIO0/UART0 registers (31,250 bps, SC0BRCR = 0x09) */
#define VB_SIO0_SC0EN_OFFSET   0x00u
#define VB_SIO0_SC0BUF_OFFSET  0x04u
#define VB_SIO0_SC0BRCR_OFFSET 0x0Cu

#define VB_MIDI_MSG_READY(msg_ptr) (((msg_ptr) != NULL) && (((msg_ptr)->flags & VB_MIDI_FLAG_COMPLETE) != 0u))

/* O(1) ISR-safe ring operations */
vb_status_t vb_midi_ring_init(vb_midi_ring_t *ring, uint8_t *storage_256b);
vb_status_t vb_midi_ring_push(vb_midi_ring_t *ring, uint8_t byte);
vb_status_t vb_midi_ring_pop(vb_midi_ring_t *ring, uint8_t *out_byte);
uint16_t    vb_midi_ring_count(const vb_midi_ring_t *ring);

/* Deterministic MIDI 1.0 byte parser with Running Status & Real-Time support */
vb_status_t vb_midi_parser_init(vb_midi_parser_t *parser);
vb_status_t vb_midi_parse_byte(vb_midi_parser_t *parser, uint8_t byte, vb_midi_msg_t *out_msg);
uint8_t     vb_midi_clamp7(int32_t val);

/* MIDI TX dispatch through vb_io_ops_t */
vb_status_t vb_midi_tx_send(vb_hal_ctx_t *ctx, uint8_t byte);

#ifdef __cplusplus
}
#endif

#endif /* VOLCA_BASS_HAL_MIDI_H */
