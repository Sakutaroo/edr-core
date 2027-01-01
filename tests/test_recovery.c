#include "unity.h"

#include "edr/edr_core.h"
#include "edr_codec.h"
#include "fake_hal.h"

#include <stddef.h>
#include <stdint.h>

void setUp(void) {}

void tearDown(void) {}

static void assert_stats_equal(const edr_stats_t *expected, const edr_stats_t *actual) {
    TEST_ASSERT_EQUAL_UINT32(expected->ring_capacity, actual->ring_capacity);
    TEST_ASSERT_EQUAL_UINT32(expected->crit_capacity, actual->crit_capacity);
    TEST_ASSERT_EQUAL_UINT32(expected->ring_count, actual->ring_count);
    TEST_ASSERT_EQUAL_UINT32(expected->crit_count, actual->crit_count);
    TEST_ASSERT_EQUAL_UINT32(expected->next_seq, actual->next_seq);
    TEST_ASSERT_EQUAL_UINT32(expected->overwrite_count, actual->overwrite_count);
    TEST_ASSERT_EQUAL_UINT32(expected->dropped_crit_count, actual->dropped_crit_count);
    TEST_ASSERT_EQUAL_UINT32(expected->corrupted_count, actual->corrupted_count);
}

static void assert_frame_summary(const edr_frame_t *actual, const edr_severity_t severity, const uint32_t seq_num,
                                 const uint32_t timestamp_ms
) {
    TEST_ASSERT_EQUAL_UINT8(EDR_FORMAT_VERSION, actual->version);
    TEST_ASSERT_EQUAL_INT((int)severity, (int)actual->severity);
    TEST_ASSERT_EQUAL_UINT32(seq_num, actual->seq_num);
    TEST_ASSERT_EQUAL_UINT32(timestamp_ms, actual->timestamp_ms);
}

static void corrupt_byte(fake_hal_t *fake, const uint32_t slot, const uint32_t byte_offset) {
    const size_t idx = (slot * EDR_FRAME_SIZE) + byte_offset;
    fake->storage[idx] = (uint8_t)((uint32_t)fake->storage[idx] ^ 0x01U);
}

static void write_encoded_frame(fake_hal_t *fake, const uint32_t slot, const edr_severity_t severity,
                                const uint32_t seq_num, const uint32_t timestamp_ms
) {
    const edr_frame_t frame = {
        .version = EDR_FORMAT_VERSION,
        .severity = severity,
        .subsystem_id = 1U,
        .event_code = 0x0100U,
        .seq_num = seq_num,
        .timestamp_ms = timestamp_ms,
        .payload = {0U},
        .crc16 = 0U
    };
    uint8_t raw[EDR_FRAME_SIZE] = {0U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame, raw));
    for (size_t i = 0U; i < EDR_FRAME_SIZE; i += 1U) {
        fake->storage[(slot * EDR_FRAME_SIZE) + i] = raw[i];
    }
}

static void test_recover_empty_storage(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 5U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 3U, 2U));

    const edr_stats_t expected = {.ring_capacity = 3U, .crit_capacity = 2U, .next_seq = 1U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 0U, &out));
}

static void test_recover_after_ring_wrap_and_crit_full(void) {
    fake_hal_t fake = {0};
    edr_ctx_t first = {0};
    edr_ctx_t rebooted = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 5U);
    const edr_hal_t hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 3U, 2U));

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_WARN, 1U, 2U, NULL, 0U));
    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 2U, 3U, NULL, 0U));
    fake_hal_set_time(&fake, 40U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_DEBUG, 1U, 4U, NULL, 0U));
    fake_hal_set_time(&fake, 50U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_INFO, 1U, 5U, NULL, 0U));
    fake_hal_set_time(&fake, 60U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 2U, 6U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 3U, 2U));

    const edr_stats_t expected_after_reboot = {
        .ring_capacity = 3U,
        .crit_capacity = 2U,
        .ring_count = 3U,
        .crit_count = 2U,
        .next_seq = 7U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_after_reboot, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_WARN, 2U, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 4U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 6U, 60U);

    fake_hal_set_time(&fake, 70U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&rebooted, EDR_SEV_WARN, 1U, 7U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&rebooted, EDR_SEV_CRIT, 2U, 8U, NULL, 0U));

    const edr_stats_t expected_after_logs = {
        .ring_capacity = 3U,
        .crit_capacity = 2U,
        .ring_count = 3U,
        .crit_count = 2U,
        .next_seq = 8U,
        .overwrite_count = 1U,
        .dropped_crit_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_after_logs, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 3U, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 4U, &out));
    assert_frame_summary(&out, EDR_SEV_WARN, 7U, 70U);
}

static void test_recover_ring_partial_write_repaired_by_next_log(void) {
    fake_hal_t fake = {0};
    edr_ctx_t first = {0};
    edr_ctx_t rebooted = {0};
    edr_ctx_t rebooted_twice = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 6U);
    const edr_hal_t hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 4U, 2U));

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_WARN, 1U, 2U, NULL, 0U));
    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_DEBUG, 1U, 3U, NULL, 0U));

    corrupt_byte(&fake, 2U, 4U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 4U, 2U));
    const edr_stats_t expected_damaged = {
        .ring_capacity = 4U,
        .crit_capacity = 2U,
        .ring_count = 2U,
        .next_seq = 3U,
        .corrupted_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_damaged, &stats);

    fake_hal_set_time(&fake, 40U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&rebooted, EDR_SEV_INFO, 1U, 4U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted_twice, &hal, 4U, 2U));
    const edr_stats_t expected_repaired = {
        .ring_capacity = 4U,
        .crit_capacity = 2U,
        .ring_count = 3U,
        .next_seq = 4U,
        .corrupted_count = 0U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted_twice, &stats));
    assert_stats_equal(&expected_repaired, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted_twice, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 1U, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted_twice, 1U, &out));
    assert_frame_summary(&out, EDR_SEV_WARN, 2U, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted_twice, 2U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 3U, 40U);
}

static void test_recover_ring_all_corrupted_restarts_at_slot_zero(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_ctx_t rebooted = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 3U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    corrupt_byte(&fake, 0U, 0U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 2U, 1U));
    const edr_stats_t expected_damaged = {
        .ring_capacity = 2U,
        .crit_capacity = 1U,
        .next_seq = 1U,
        .corrupted_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_damaged, &stats);

    fake_hal_set_time(&fake, 55U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 2U, 1U));
    const edr_stats_t expected_repaired = {
        .ring_capacity = 2U,
        .crit_capacity = 1U,
        .ring_count = 1U,
        .next_seq = 2U,
        .corrupted_count = 0U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_repaired, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 1U, 55U);
}

static void test_recover_crit_last_slot_corrupted_blocks_out_of_bounds_write(void) {
    fake_hal_t fake = {0};
    edr_ctx_t first = {0};
    edr_ctx_t rebooted = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 5U);
    const edr_hal_t hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 2U, 3U));

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 1U, 1U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 1U, 2U, NULL, 0U));
    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 1U, 3U, NULL, 0U));

    corrupt_byte(&fake, 4U, 5U);
    const uint8_t corrupted_marker = fake.storage[(4U * EDR_FRAME_SIZE) + 5U];

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 2U, 3U));
    const edr_stats_t expected_after_reboot = {
        .ring_capacity = 2U,
        .crit_capacity = 3U,
        .crit_count = 2U,
        .next_seq = 3U,
        .corrupted_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_after_reboot, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&rebooted, EDR_SEV_CRIT, 1U, 4U, NULL, 0U));
    TEST_ASSERT_EQUAL_UINT32(3U, fake.write_calls);
    TEST_ASSERT_EQUAL_HEX8(corrupted_marker, fake.storage[(4U * EDR_FRAME_SIZE) + 5U]);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    TEST_ASSERT_EQUAL_UINT32(1U, stats.dropped_crit_count);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 1U, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 1U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 2U, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&rebooted, 2U, &out));
}

static void test_recover_crit_middle_corruption_preserves_slot(void) {
    fake_hal_t fake = {0};
    edr_ctx_t first = {0};
    edr_ctx_t rebooted = {0};
    edr_ctx_t rebooted_twice = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 4U);
    const edr_hal_t hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 1U, 3U));

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 1U, 1U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 1U, 2U, NULL, 0U));

    corrupt_byte(&fake, 2U, 5U);
    const uint8_t corrupted_marker = fake.storage[(2U * EDR_FRAME_SIZE) + 5U];

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 1U, 3U));
    const edr_stats_t expected_after_reboot = {
        .ring_capacity = 1U,
        .crit_capacity = 3U,
        .crit_count = 1U,
        .next_seq = 2U,
        .corrupted_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_after_reboot, &stats);

    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&rebooted, EDR_SEV_CRIT, 1U, 3U, NULL, 0U));
    TEST_ASSERT_EQUAL_HEX8(corrupted_marker, fake.storage[(2U * EDR_FRAME_SIZE) + 5U]);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&rebooted, EDR_SEV_CRIT, 1U, 4U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 1U, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 1U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 2U, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&rebooted, 2U, &out));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted_twice, &hal, 1U, 3U));
    const edr_stats_t expected_final = {
        .ring_capacity = 1U,
        .crit_capacity = 3U,
        .crit_count = 2U,
        .next_seq = 3U,
        .corrupted_count = 1U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted_twice, &stats));
    assert_stats_equal(&expected_final, &stats);
}

static void test_recover_wrong_partition_frames_counted_as_corrupted(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 4U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    write_encoded_frame(&fake, 0U, EDR_SEV_CRIT, 10U, 100U);
    write_encoded_frame(&fake, 1U, EDR_SEV_INFO, 2U, 20U);
    write_encoded_frame(&fake, 2U, EDR_SEV_WARN, 20U, 200U);
    write_encoded_frame(&fake, 3U, EDR_SEV_CRIT, 4U, 40U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 2U, 2U));

    const edr_stats_t expected = {
        .ring_capacity = 2U,
        .crit_capacity = 2U,
        .ring_count = 1U,
        .crit_count = 1U,
        .next_seq = 5U,
        .corrupted_count = 2U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 2U, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 4U, 40U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 2U, &out));
}

static void test_recover_max_seq_blocks_new_logs(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 3U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    write_encoded_frame(&fake, 0U, EDR_SEV_INFO, UINT32_MAX, 999U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 2U, 1U));

    const edr_stats_t expected = {.ring_capacity = 2U, .crit_capacity = 1U, .ring_count = 1U, .next_seq = 0U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&ctx, EDR_SEV_CRIT, 1U, 2U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, UINT32_MAX, 999U);
}

static void test_recover_io_error_leaves_ctx_uninitialized(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};

    fake_hal_init(&fake, 3U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 2U, 1U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));

    fake.fail_read_after = 0;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_init(&ctx, &hal, 2U, 1U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_log(&ctx, EDR_SEV_INFO, 1U, 2U, NULL, 0U));

    fake.fail_read_after = 2;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_init(&ctx, &hal, 2U, 1U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));

    fake.fail_read_after = -1;
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 2U, 1U));
    const edr_stats_t expected = {.ring_capacity = 2U, .crit_capacity = 1U, .ring_count = 1U, .next_seq = 2U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);
}

static void test_recover_disabled_partitions(void) {
    fake_hal_t fake = {0};
    edr_ctx_t first = {0};
    edr_ctx_t rebooted = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};

    fake_hal_init(&fake, 3U);
    edr_hal_t hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 3U, 0U));

    fake_hal_set_time(&fake, 1U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_DEBUG, 1U, 1U, NULL, 0U));
    fake_hal_set_time(&fake, 2U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_INFO, 1U, 2U, NULL, 0U));
    fake_hal_set_time(&fake, 3U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_WARN, 1U, 3U, NULL, 0U));
    fake_hal_set_time(&fake, 4U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_INFO, 1U, 4U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 3U, 0U));
    const edr_stats_t expected_ring_only = {.ring_capacity = 3U, .crit_capacity = 0U, .ring_count = 3U, .next_seq = 5U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_ring_only, &stats);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&rebooted, EDR_SEV_CRIT, 1U, 5U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 2U, 2U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 2U, &out));
    assert_frame_summary(&out, EDR_SEV_INFO, 4U, 4U);

    fake_hal_init(&fake, 2U);
    hal = fake_hal_interface(&fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&first, &hal, 0U, 2U));
    fake_hal_set_time(&fake, 99U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&first, EDR_SEV_CRIT, 2U, 1U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&rebooted, &hal, 0U, 2U));
    const edr_stats_t expected_crit_only = {.ring_capacity = 0U, .crit_capacity = 2U, .crit_count = 1U, .next_seq = 2U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&rebooted, &stats));
    assert_stats_equal(&expected_crit_only, &stats);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&rebooted, EDR_SEV_INFO, 2U, 2U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&rebooted, 0U, &out));
    assert_frame_summary(&out, EDR_SEV_CRIT, 1U, 99U);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_recover_empty_storage);
    RUN_TEST(test_recover_after_ring_wrap_and_crit_full);
    RUN_TEST(test_recover_ring_partial_write_repaired_by_next_log);
    RUN_TEST(test_recover_ring_all_corrupted_restarts_at_slot_zero);
    RUN_TEST(test_recover_crit_last_slot_corrupted_blocks_out_of_bounds_write);
    RUN_TEST(test_recover_crit_middle_corruption_preserves_slot);
    RUN_TEST(test_recover_wrong_partition_frames_counted_as_corrupted);
    RUN_TEST(test_recover_max_seq_blocks_new_logs);
    RUN_TEST(test_recover_io_error_leaves_ctx_uninitialized);
    RUN_TEST(test_recover_disabled_partitions);

    return UNITY_END();
}
