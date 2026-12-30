#ifndef EDR_CORE_EDR_CORE_H
#define EDR_CORE_EDR_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "edr/edr_hal.h"
#include "edr/edr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct edr_ctx_s {
    edr_hal_t hal;
    edr_stats_t stats;
    uint32_t ring_write_idx;
    uint32_t crit_write_idx;
    bool initialized;
} edr_ctx_t;

edr_status_t edr_init(edr_ctx_t *ctx, const edr_hal_t *hal, uint32_t ring_capacity, uint32_t crit_capacity);

edr_status_t edr_log(edr_ctx_t *ctx, edr_severity_t severity, uint8_t subsystem_id, uint16_t event_code,
                     const uint8_t *payload, size_t payload_len
);

edr_status_t edr_read(const edr_ctx_t *ctx, uint32_t index, edr_frame_t *out_frame);

edr_status_t edr_get_stats(const edr_ctx_t *ctx, edr_stats_t *out_stats);

edr_status_t edr_clear(edr_ctx_t *ctx);

int edr_placeholder(uint32_t value);

#ifdef __cplusplus
}
#endif

#endif //EDR_CORE_EDR_CORE_H
