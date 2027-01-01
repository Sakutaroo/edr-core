#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "edr/edr_core.h"
#include "edr_codec.h"

typedef struct recovery_state_s {
    edr_stats_t stats;
    uint32_t ring_write_idx;
    uint32_t crit_write_idx;
} recovery_state_t;

static edr_status_t recover_state(const edr_hal_t *hal, const uint32_t ring_capacity, const uint32_t crit_capacity,
                                  recovery_state_t *out_state
) {
    recovery_state_t state = {
        .stats = {.ring_capacity = ring_capacity, .crit_capacity = crit_capacity, .next_seq = 1U}
    };
    uint32_t max_seq = 0U;
    uint32_t max_ring_seq = 0U;
    uint32_t max_ring_slot = 0U;
    bool ring_has_valid = false;

    for (uint32_t slot = 0U; slot < ring_capacity; slot += 1U) {
        uint8_t raw[EDR_FRAME_SIZE] = {0U};
        const int storage_read_status = hal->storage_read(hal->ctx, slot * EDR_FRAME_SIZE, raw, EDR_FRAME_SIZE);
        if (storage_read_status != 0) {
            return EDR_ERR_IO;
        }
        if (edr_codec_is_blank(raw)) {
            continue;
        }

        edr_frame_t frame = {0};
        if (edr_codec_decode(raw, &frame) != EDR_OK || frame.severity == EDR_SEV_CRIT) {
            state.stats.corrupted_count += 1U;
            continue;
        }

        state.stats.ring_count += 1U;
        if (frame.seq_num > max_seq) {
            max_seq = frame.seq_num;
        }
        if (ring_has_valid == false || frame.seq_num > max_ring_seq) {
            max_ring_seq = frame.seq_num;
            max_ring_slot = slot;
            ring_has_valid = true;
        }
    }

    if (ring_has_valid) {
        state.ring_write_idx = (max_ring_slot + 1U) % ring_capacity;
    }

    for (uint32_t crit_idx = 0U; crit_idx < crit_capacity; crit_idx += 1U) {
        const uint32_t slot = ring_capacity + crit_idx;
        uint8_t raw[EDR_FRAME_SIZE] = {0U};
        const int read_status = hal->storage_read(hal->ctx, slot * EDR_FRAME_SIZE, raw, EDR_FRAME_SIZE);
        if (read_status != 0) {
            return EDR_ERR_IO;
        }
        if (edr_codec_is_blank(raw)) {
            continue;
        }

        state.crit_write_idx = crit_idx + 1U;

        edr_frame_t frame = {0};
        if (edr_codec_decode(raw, &frame) != EDR_OK || frame.severity != EDR_SEV_CRIT) {
            state.stats.corrupted_count += 1U;
            continue;
        }

        state.stats.crit_count += 1U;
        if (frame.seq_num > max_seq) {
            max_seq = frame.seq_num;
        }
    }

    if (max_seq == UINT32_MAX) {
        state.stats.next_seq = 0U;
    } else if (max_seq > 0U) {
        state.stats.next_seq = max_seq + 1U;
    }

    *out_state = state;
    return EDR_OK;
}

static edr_status_t select_target_slot(const edr_ctx_t *ctx, const edr_severity_t severity, uint32_t *out_slot_idx) {
    if (severity == EDR_SEV_CRIT) {
        if (ctx->stats.crit_capacity == 0U) {
            return EDR_ERR_DISABLED;
        }
        if (ctx->crit_write_idx >= ctx->stats.crit_capacity) {
            return EDR_ERR_FULL;
        }
        *out_slot_idx = ctx->stats.ring_capacity + ctx->crit_write_idx;
        return EDR_OK;
    }

    if (ctx->stats.ring_capacity == 0U) {
        return EDR_ERR_DISABLED;
    }
    *out_slot_idx = ctx->ring_write_idx;
    return EDR_OK;
}

static void commit_write_state(edr_ctx_t *ctx, const edr_severity_t severity) {
    ctx->stats.next_seq += 1U;
    if (severity == EDR_SEV_CRIT) {
        ctx->crit_write_idx += 1U;
        ctx->stats.crit_count += 1U;
        return;
    }

    if (ctx->stats.ring_count < ctx->stats.ring_capacity) {
        ctx->stats.ring_count += 1U;
    } else {
        ctx->stats.overwrite_count += 1U;
    }
    ctx->ring_write_idx = (ctx->ring_write_idx + 1U) % ctx->stats.ring_capacity;
}

static edr_status_t find_next_frame(const edr_ctx_t *ctx, const uint32_t total_slots, const uint32_t last_seq,
                                    edr_frame_t *out_frame
) {
    bool found = false;
    edr_frame_t best = {0};

    for (uint32_t slot = 0U; slot < total_slots; slot += 1U) {
        uint8_t raw[EDR_FRAME_SIZE] = {0U};
        const int storage_read_status = ctx->hal.storage_read(ctx->hal.ctx, slot * EDR_FRAME_SIZE, raw, EDR_FRAME_SIZE);
        if (storage_read_status != 0) {
            return EDR_ERR_IO;
        }

        if (edr_codec_is_blank(raw)) {
            continue;
        }

        edr_frame_t candidate = {0};
        if (edr_codec_decode(raw, &candidate) != EDR_OK) {
            continue;
        }

        const bool is_crit_slot = slot >= ctx->stats.ring_capacity;
        const bool is_crit_frame = candidate.severity == EDR_SEV_CRIT;
        if (is_crit_slot != is_crit_frame) {
            continue;
        }

        if (candidate.seq_num > last_seq && (found == false || candidate.seq_num < best.seq_num)) {
            best = candidate;
            found = true;
        }
    }

    if (found == false) {
        return EDR_ERR_OUT_OF_RANGE;
    }

    *out_frame = best;
    return EDR_OK;
}

edr_status_t edr_init(edr_ctx_t *ctx, const edr_hal_t *hal, const uint32_t ring_capacity, const uint32_t crit_capacity
) {
    if (ctx == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    ctx->initialized = false;

    if (hal == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (hal->get_timestamp_ms == NULL || hal->storage_write == NULL || hal->storage_read == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (ring_capacity == 0U && crit_capacity == 0U) {
        return EDR_ERR_INVALID_ARG;
    }
    if (ring_capacity > UINT32_MAX - crit_capacity) {
        return EDR_ERR_INVALID_ARG;
    }
    const uint32_t total_slots = ring_capacity + crit_capacity;
    if (total_slots > UINT32_MAX / EDR_FRAME_SIZE) {
        return EDR_ERR_INVALID_ARG;
    }

    recovery_state_t recovered = {0};
    const edr_status_t recover_state_status = recover_state(hal, ring_capacity, crit_capacity, &recovered);
    if (recover_state_status != EDR_OK) {
        return recover_state_status;
    }

    ctx->hal = *hal;
    ctx->stats = recovered.stats;
    ctx->ring_write_idx = recovered.ring_write_idx;
    ctx->crit_write_idx = recovered.crit_write_idx;
    ctx->initialized = true;

    return EDR_OK;
}

edr_status_t edr_log(edr_ctx_t *ctx, const edr_severity_t severity, const uint8_t subsystem_id,
                     const uint16_t event_code, const uint8_t *payload, const size_t payload_len
) {
    if (ctx == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (ctx->initialized == false) {
        return EDR_ERR_INVALID_ARG;
    }
    if ((uint32_t)severity > (uint32_t)EDR_SEV_CRIT) {
        return EDR_ERR_INVALID_ARG;
    }
    if (payload_len > EDR_PAYLOAD_SIZE) {
        return EDR_ERR_INVALID_ARG;
    }
    if (payload_len > 0U && payload == NULL) {
        return EDR_ERR_NULL_PTR;
    }

    uint32_t slot_idx = 0U;
    const edr_status_t slot_status = select_target_slot(ctx, severity, &slot_idx);
    if (slot_status != EDR_OK) {
        if (slot_status == EDR_ERR_FULL && severity == EDR_SEV_CRIT) {
            ctx->stats.dropped_crit_count += 1U;
        }
        return slot_status;
    }
    if (ctx->stats.next_seq == 0U) {
        return EDR_ERR_FULL;
    }

    edr_frame_t frame = {
        .version = EDR_FORMAT_VERSION,
        .severity = severity,
        .subsystem_id = subsystem_id,
        .event_code = event_code,
        .seq_num = ctx->stats.next_seq,
        .timestamp_ms = ctx->hal.get_timestamp_ms(ctx->hal.ctx),
        .payload = {0U},
        .crc16 = 0U
    };
    for (size_t i = 0U; i < payload_len; i += 1U) {
        frame.payload[i] = payload[i];
    }

    uint8_t raw[EDR_FRAME_SIZE] = {0U};
    const edr_status_t codec_encode_status = edr_codec_encode(&frame, raw);
    if (codec_encode_status != EDR_OK) {
        return codec_encode_status;
    }

    const int storage_write_status = ctx->hal.storage_write(
        ctx->hal.ctx, slot_idx * EDR_FRAME_SIZE, raw, EDR_FRAME_SIZE
    );
    if (storage_write_status != 0) {
        return EDR_ERR_IO;
    }

    commit_write_state(ctx, severity);
    return EDR_OK;
}

edr_status_t edr_read(const edr_ctx_t *ctx, const uint32_t index, edr_frame_t *out_frame) {
    if (ctx == NULL || out_frame == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (ctx->initialized == false) {
        return EDR_ERR_INVALID_ARG;
    }
    const uint32_t total_slots = ctx->stats.ring_capacity + ctx->stats.crit_capacity;
    if (index >= total_slots) {
        return EDR_ERR_OUT_OF_RANGE;
    }

    uint32_t last_seq = 0U;
    edr_frame_t next_frame = {0};
    for (uint32_t rank = 0U; rank <= index; rank += 1U) {
        const edr_status_t find_next_frame_status = find_next_frame(ctx, total_slots, last_seq, &next_frame);
        if (find_next_frame_status != EDR_OK) {
            return find_next_frame_status;
        }
        last_seq = next_frame.seq_num;
    }

    *out_frame = next_frame;
    return EDR_OK;
}

edr_status_t edr_get_stats(const edr_ctx_t *ctx, edr_stats_t *out_stats) {
    if (ctx == NULL || out_stats == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (ctx->initialized == false) {
        return EDR_ERR_INVALID_ARG;
    }

    *out_stats = ctx->stats;
    return EDR_OK;
}

edr_status_t edr_clear(edr_ctx_t *ctx) {
    if (ctx == NULL) {
        return EDR_ERR_NULL_PTR;
    }
    if (ctx->initialized == false) {
        return EDR_ERR_INVALID_ARG;
    }

    uint8_t blank[EDR_FRAME_SIZE] = {0U};
    for (size_t i = 0U; i < EDR_FRAME_SIZE; i += 1U) {
        blank[i] = (uint8_t)EDR_BLANK_BYTE;
    }

    const uint32_t ring_capacity = ctx->stats.ring_capacity;
    const uint32_t crit_capacity = ctx->stats.crit_capacity;
    const uint32_t total_slots = ring_capacity + crit_capacity;

    for (uint32_t slot = 0U; slot < total_slots; slot += 1U) {
        const int storage_write = ctx->hal.storage_write(ctx->hal.ctx, slot * EDR_FRAME_SIZE, blank, EDR_FRAME_SIZE);
        if (storage_write != 0) {
            return EDR_ERR_IO;
        }
    }

    ctx->stats = (edr_stats_t){.ring_capacity = ring_capacity, .crit_capacity = crit_capacity, .next_seq = 1U};
    ctx->ring_write_idx = 0U;
    ctx->crit_write_idx = 0U;

    return EDR_OK;
}
