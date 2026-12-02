#include "vb_internal.h"

vb_status_t vb_midi_ring_init(vb_midi_ring_t *ring, uint8_t *storage_256b) {
    if (ring == NULL || storage_256b == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    ring->buf = storage_256b;
    ring->capacity = VB_MIDI_RING_CAPACITY;
    ring->head = 0u;
    ring->tail = 0u;
    ring->count = 0u;
    ring->overflow_count = 0u;
    return VB_OK;
}

vb_status_t vb_midi_ring_push(vb_midi_ring_t *ring, uint8_t byte) {
    if (ring == NULL || ring->buf == NULL || ring->capacity == 0u) {
        return VB_ERR_INVALID_ARG;
    }
    if (ring->count >= ring->capacity) {
        if (ring->overflow_count < 0xFFFFu) {
            ring->overflow_count = (uint16_t)(ring->overflow_count + 1u);
        }
        return VB_ERR_BUFFER_FULL;
    }
    ring->buf[ring->head] = byte;
    ring->head = (uint16_t)((ring->head + 1u) % ring->capacity);
    ring->count = (uint16_t)(ring->count + 1u);
    return VB_OK;
}

vb_status_t vb_midi_ring_pop(vb_midi_ring_t *ring, uint8_t *out_byte) {
    if (ring == NULL || ring->buf == NULL || ring->capacity == 0u || out_byte == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    if (ring->count == 0u) {
        return VB_ERR_BUFFER_EMPTY;
    }
    *out_byte = ring->buf[ring->tail];
    ring->tail = (uint16_t)((ring->tail + 1u) % ring->capacity);
    ring->count = (uint16_t)(ring->count - 1u);
    return VB_OK;
}

uint16_t vb_midi_ring_count(const vb_midi_ring_t *ring) {
    if (ring == NULL) {
        return 0u;
    }
    return ring->count;
}

vb_status_t vb_midi_parser_init(vb_midi_parser_t *parser) {
    if (parser == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    vb_memzero(parser, sizeof(*parser));
    return VB_OK;
}

static uint8_t vb_midi_expected_data_len(uint8_t status) {
    uint8_t hi = status & 0xF0u;
    if (hi == 0xC0u || hi == 0xD0u) {
        return 1u;
    }
    if (hi >= 0x80u && hi <= 0xE0u) {
        return 2u;
    }
    switch (status) {
        case 0xF1u: /* MTC Quarter Frame */
        case 0xF3u: /* Song Select */
            return 1u;
        case 0xF2u: /* Song Position Pointer */
            return 2u;
        default:
            return 0u;
    }
}

vb_status_t vb_midi_parse_byte(vb_midi_parser_t *parser, uint8_t byte, vb_midi_msg_t *out_msg) {
    if (parser == NULL || out_msg == NULL) {
        return VB_ERR_INVALID_ARG;
    }

    vb_memzero(out_msg, sizeof(*out_msg));

    /* System Real-Time (0xF8..0xFF): single byte, does not alter Running Status or SysEx */
    if (byte >= 0xF8u) {
        out_msg->status = byte;
        out_msg->flags = (uint8_t)(VB_MIDI_FLAG_COMPLETE | VB_MIDI_FLAG_REALTIME);
        return VB_OK;
    }

    /* Status byte (bit 7 set) */
    if ((byte & 0x80u) != 0u) {
        if (byte == 0xF0u) {
            parser->in_sysex = 1u;
            parser->running_status = 0u;
            parser->expected_len = 0u;
            parser->data_pos = 0u;
            return VB_OK;
        }
        if (byte == 0xF7u) {
            parser->in_sysex = 0u;
            parser->expected_len = 0u;
            parser->data_pos = 0u;
            return VB_OK;
        }

        parser->in_sysex = 0u;
        parser->data_pos = 0u;

        if (byte < 0xF0u) {
            /* Channel Voice Message: updates Running Status */
            parser->running_status = byte;
            parser->expected_len = vb_midi_expected_data_len(byte);
            return VB_OK;
        }

        /* System Common (0xF1..0xF6): clears Running Status */
        parser->running_status = 0u;
        parser->expected_len = vb_midi_expected_data_len(byte);
        if (parser->expected_len == 0u) {
            /* e.g. 0xF6 Tune Request */
            out_msg->status = byte;
            out_msg->flags = VB_MIDI_FLAG_COMPLETE;
            return VB_OK;
        }
        /* Store status temporarily in data_buf? Use running_status=0 and store in reserved[0] */
        parser->reserved[0] = byte;
        return VB_OK;
    }

    /* Data byte (0x00..0x7F) */
    if (parser->in_sysex != 0u) {
        return VB_OK;
    }

    if (parser->expected_len == 0u) {
        if (parser->running_status == 0u) {
            return VB_OK;
        }
        parser->expected_len = vb_midi_expected_data_len(parser->running_status);
        parser->data_pos = 0u;
    }

    parser->data_buf[parser->data_pos] = (uint8_t)(byte & 0x7Fu);
    parser->data_pos = (uint8_t)(parser->data_pos + 1u);

    if (parser->data_pos >= parser->expected_len) {
        uint8_t active_status = (parser->running_status != 0u)
                                ? parser->running_status
                                : parser->reserved[0];
        out_msg->status = active_status;
        out_msg->data1 = parser->data_buf[0];
        out_msg->data2 = (parser->expected_len >= 2u) ? parser->data_buf[1] : 0u;
        out_msg->flags = VB_MIDI_FLAG_COMPLETE;

        parser->data_pos = 0u;
        if (parser->running_status == 0u) {
            parser->expected_len = 0u;
            parser->reserved[0] = 0u;
        }
    }

    return VB_OK;
}

uint8_t vb_midi_clamp7(int32_t val) {
    if (val <= 0) {
        return 0u;
    }
    if (val >= 127 || (((uint32_t)val & 0x80u) != 0u && val > 127)) {
        return 0x7Fu;
    }
    return (uint8_t)((uint32_t)val & 0x7Fu);
}

vb_status_t vb_midi_tx_send(vb_hal_ctx_t *ctx, uint8_t byte) {
    int32_t rc;
    if (ctx == NULL || ctx->ops == NULL || ctx->ops->midi_tx_byte == NULL) {
        return VB_ERR_INVALID_ARG;
    }
    rc = ctx->ops->midi_tx_byte(ctx, byte);
    return (rc < 0) ? (vb_status_t)rc : VB_OK;
}
