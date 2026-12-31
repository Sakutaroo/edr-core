#ifndef EDR_CORE_FAKE_HAL_H
#define EDR_CORE_FAKE_HAL_H

#include <stdint.h>

#include "edr/edr_hal.h"
#include "edr/edr_types.h"

#define FAKE_HAL_MAX_SLOTS 64U
#define FAKE_HAL_MAX_BYTES (FAKE_HAL_MAX_SLOTS * EDR_FRAME_SIZE)

typedef struct fake_hal_s {
    uint8_t storage[FAKE_HAL_MAX_BYTES];
    uint32_t size;
    uint32_t now_ms;
    uint32_t write_calls;
    uint32_t read_calls;
    int fail_write_after;
    int fail_read_after;
} fake_hal_t;

void fake_hal_init(fake_hal_t *fake, uint32_t total_slots);
void fake_hal_set_time(fake_hal_t *fake, uint32_t timestamp_ms);
void fake_hal_advance_time(fake_hal_t *fake, uint32_t delta_ms);
edr_hal_t fake_hal_interface(fake_hal_t *fake);

#endif //EDR_CORE_FAKE_HAL_H
