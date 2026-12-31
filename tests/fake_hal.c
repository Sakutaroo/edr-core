#include <stddef.h>
#include <string.h>

#include "fake_hal.h"

static uint32_t fake_get_timestamp_ms(void *ctx) {
    const fake_hal_t *fake = (const fake_hal_t *)ctx;

    if (fake == NULL) {
        return 0U;
    }

    return fake->now_ms;
}

static int fake_storage_write(void *ctx, const uint32_t offset, const uint8_t *data, const size_t len) {
    fake_hal_t *fake = (fake_hal_t *)ctx;

    if (fake == NULL || data == NULL) {
        return -1;
    }

    fake->write_calls += 1U;
    if (fake->fail_write_after == 0) {
        return -1;
    }
    if (fake->fail_write_after > 0) {
        fake->fail_write_after -= 1;
    }

    if (offset > fake->size || len > (size_t)(fake->size - offset)) {
        return -1;
    }

    (void)memcpy(&fake->storage[offset], data, len);
    return 0;
}

static int fake_storage_read(void *ctx, uint32_t offset, uint8_t *data, size_t len) {
    fake_hal_t *fake = (fake_hal_t *)ctx;

    if (fake == NULL || data == NULL) {
        return -1;
    }

    fake->read_calls += 1U;
    if (fake->fail_read_after == 0) {
        return -1;
    }
    if (fake->fail_read_after > 0) {
        fake->fail_read_after -= 1;
    }

    if (offset > fake->size || len > (size_t)(fake->size - offset)) {
        return -1;
    }

    (void)memcpy(data, &fake->storage[offset], len);
    return 0;
}

void fake_hal_init(fake_hal_t *fake, const uint32_t total_slots) {
    if (fake == NULL) {
        return;
    }

    (void)memset(fake, 0, sizeof(*fake));
    (void)memset(fake->storage, (int)EDR_BLANK_BYTE, sizeof(fake->storage));
    if (total_slots <= FAKE_HAL_MAX_SLOTS) {
        fake->size = total_slots * EDR_FRAME_SIZE;
    } else {
        fake->size = FAKE_HAL_MAX_BYTES;
    }
    fake->fail_write_after = -1;
    fake->fail_read_after = -1;
}

void fake_hal_set_time(fake_hal_t *fake, const uint32_t timestamp_ms) {
    if (fake == NULL) {
        return;
    }

    fake->now_ms = timestamp_ms;
}

void fake_hal_advance_time(fake_hal_t *fake, const uint32_t delta_ms) {
    if (fake == NULL) {
        return;
    }

    fake->now_ms += delta_ms;
}

edr_hal_t fake_hal_interface(fake_hal_t *fake) {
    const edr_hal_t hal = {
        .ctx = fake,
        .get_timestamp_ms = fake_get_timestamp_ms,
        .storage_write = fake_storage_write,
        .storage_read = fake_storage_read
    };

    return hal;
}
