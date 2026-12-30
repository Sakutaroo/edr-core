#ifndef EDR_CORE_EDR_HAL_H
#define EDR_CORE_EDR_HAL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct edr_hal_s {
    void *ctx;
    uint32_t (*get_timestamp_ms)(void *ctx);
    int (*storage_write)(void *ctx, uint32_t offset, const uint8_t *data, size_t len);
    int (*storage_read)(void *ctx, uint32_t offset, uint8_t *data, size_t len);
} edr_hal_t;


#ifdef __cplusplus
}
#endif

#endif //EDR_CORE_EDR_HAL_H
