#include "unity.h"
#include "edr/edr_core.h"
#include "fake_hal.h"

#include <stddef.h>
#include <stdint.h>

void setUp(void) {}

void tearDown(void) {}

static uint32_t dummy_get_timestamp(void *ctx) {
    (void)ctx;
    return 1234U;
}

static int dummy_storage_write(void *ctx, uint32_t offset, const uint8_t *data, size_t len) {
    (void)ctx;
    (void)offset;
    (void)data;
    (void)len;
    return 0;
}

static int dummy_storage_read(void *ctx, uint32_t offset, uint8_t *data, size_t len) {
    (void)ctx;
    (void)offset;
    (void)data;
    (void)len;
    return 0;
}

static edr_frame_t make_sentinel_frame(void) {
    const edr_frame_t sentinel = {
        .version = 0xA5U,
        .severity = EDR_SEV_DEBUG,
        .subsystem_id = 0x5AU,
        .event_code = 0xCAFEU,
        .seq_num = 0xDEAD0001U,
        .timestamp_ms = 0x01020304U,
        .payload = {0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU, 0xF0U, 0x0FU, 0x55U},
        .crc16 = 0x1357U
    };

    return sentinel;
}

static edr_stats_t make_sentinel_stats(void) {
    const edr_stats_t sentinel = {
        .ring_capacity = 0x11111111U,
        .crit_capacity = 0x22222222U,
        .ring_count = 0x33333333U,
        .crit_count = 0x44444444U,
        .next_seq = 0x55555555U,
        .overwrite_count = 0x66666666U,
        .dropped_crit_count = 0x77777777U,
        .corrupted_count = 0x88888888U
    };

    return sentinel;
}

static void assert_frame_equal(const edr_frame_t *expected, const edr_frame_t *actual) {
    TEST_ASSERT_EQUAL_UINT8(expected->version, actual->version);
    TEST_ASSERT_EQUAL_INT((int)expected->severity, (int)actual->severity);
    TEST_ASSERT_EQUAL_UINT8(expected->subsystem_id, actual->subsystem_id);
    TEST_ASSERT_EQUAL_HEX16(expected->event_code, actual->event_code);
    TEST_ASSERT_EQUAL_UINT32(expected->seq_num, actual->seq_num);
    TEST_ASSERT_EQUAL_UINT32(expected->timestamp_ms, actual->timestamp_ms);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected->payload, actual->payload, EDR_PAYLOAD_SIZE);
    TEST_ASSERT_EQUAL_HEX16(expected->crc16, actual->crc16);
}

static void assert_frame_fields(const edr_frame_t *actual, const edr_severity_t severity, const uint8_t subsystem_id,
                                const uint16_t event_code, const uint32_t seq_num, const uint32_t timestamp_ms,
                                const uint8_t expected_payload[EDR_PAYLOAD_SIZE]
) {
    TEST_ASSERT_EQUAL_UINT8(EDR_FORMAT_VERSION, actual->version);
    TEST_ASSERT_EQUAL_INT((int)severity, (int)actual->severity);
    TEST_ASSERT_EQUAL_UINT8(subsystem_id, actual->subsystem_id);
    TEST_ASSERT_EQUAL_HEX16(event_code, actual->event_code);
    TEST_ASSERT_EQUAL_UINT32(seq_num, actual->seq_num);
    TEST_ASSERT_EQUAL_UINT32(timestamp_ms, actual->timestamp_ms);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_payload, actual->payload, EDR_PAYLOAD_SIZE);
}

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

static void setup_recorder(fake_hal_t *fake, edr_ctx_t *ctx, const uint32_t ring_capacity, const uint32_t crit_capacity
) {
    fake_hal_init(fake, ring_capacity + crit_capacity);
    const edr_hal_t hal = fake_hal_interface(fake);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(ctx, &hal, ring_capacity, crit_capacity));
}

static void test_init_null_and_hal_guards(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};

    fake_hal_init(&fake, 4U);
    edr_hal_t hal = fake_hal_interface(&fake);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_init(NULL, &hal, 2U, 2U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_init(&ctx, NULL, 2U, 2U));

    hal = fake_hal_interface(&fake);
    hal.get_timestamp_ms = NULL;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_init(&ctx, &hal, 2U, 2U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));

    hal = fake_hal_interface(&fake);
    hal.storage_write = NULL;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_init(&ctx, &hal, 2U, 2U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));

    hal = fake_hal_interface(&fake);
    hal.storage_read = NULL;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_init(&ctx, &hal, 2U, 2U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));

    const edr_hal_t null_ctx_hal = {
        .ctx = NULL,
        .get_timestamp_ms = dummy_get_timestamp,
        .storage_write = dummy_storage_write,
        .storage_read = dummy_storage_read
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &null_ctx_hal, 1U, 1U));
}

static void test_init_capacity_guards_and_overflow(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    const uint32_t max_slots = UINT32_MAX / EDR_FRAME_SIZE;

    fake_hal_init(&fake, 5U);
    const edr_hal_t hal = fake_hal_interface(&fake);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_init(&ctx, &hal, 0U, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_init(&ctx, &hal, UINT32_MAX, 1U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_init(&ctx, &hal, 1U, UINT32_MAX));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_init(&ctx, &hal, max_slots + 1U, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_init(&ctx, &hal, max_slots, 1U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));

    const edr_stats_t expected = {.ring_capacity = 3U, .crit_capacity = 2U, .next_seq = 1U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_init(&ctx, &hal, 3U, 2U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);
}

static void test_uninitialized_ctx_returns_invalid_arg(void) {
    edr_ctx_t ctx = {0};
    const edr_frame_t frame_sentinel = make_sentinel_frame();
    const edr_stats_t stats_sentinel = make_sentinel_stats();
    edr_frame_t frame = frame_sentinel;
    edr_stats_t stats = stats_sentinel;

    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_read(&ctx, 0U, &frame));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_get_stats(&ctx, &stats));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_clear(&ctx));

    assert_frame_equal(&frame_sentinel, &frame);
    assert_stats_equal(&stats_sentinel, &stats);
}

static void test_log_validation_guards(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    const uint8_t too_big[EDR_PAYLOAD_SIZE + 1U] = {0U};

    setup_recorder(&fake, &ctx, 2U, 2U);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_log(NULL, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(
        EDR_ERR_INVALID_ARG, edr_log(&ctx, (edr_severity_t)((uint32_t)EDR_SEV_CRIT + 1U), 1U, 1U, NULL, 0U)
    );
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_log(&ctx, (edr_severity_t)(-1), 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, too_big, sizeof(too_big)));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 1U));

    TEST_ASSERT_EQUAL_UINT32(0U, fake.write_calls);
    const edr_stats_t expected = {.ring_capacity = 2U, .crit_capacity = 2U, .next_seq = 1U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected, &stats);
}

static void test_log_payload_empty_partial_and_full(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};
    const uint8_t partial_in[3] = {0x11U, 0x22U, 0x33U};
    const uint8_t partial_expected[EDR_PAYLOAD_SIZE] = {0x11U, 0x22U, 0x33U, 0U, 0U, 0U, 0U, 0U};
    const uint8_t full_in[EDR_PAYLOAD_SIZE] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};

    setup_recorder(&fake, &ctx, 4U, 1U);

    fake_hal_set_time(&fake, 100U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_DEBUG, 0x01U, 0x0010U, NULL, 0U));

    fake_hal_advance_time(&fake, 150U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 0x02U, 0x0020U, partial_in, sizeof(partial_in)));

    fake_hal_set_time(&fake, 400U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_WARN, 0x03U, 0x0030U, full_in, sizeof(full_in)));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_DEBUG, 0x01U, 0x0010U, 1U, 100U, zero_payload);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 0x02U, 0x0020U, 2U, 250U, partial_expected);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 2U, &out));
    assert_frame_fields(&out, EDR_SEV_WARN, 0x03U, 0x0030U, 3U, 400U, full_in);
}

static void test_disabled_partitions(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 3U, 0U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_DEBUG, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 2U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_WARN, 1U, 3U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&ctx, EDR_SEV_CRIT, 1U, 4U, NULL, 0U));

    const edr_stats_t expected_ring_only = {
        .ring_capacity = 3U,
        .crit_capacity = 0U,
        .ring_count = 3U,
        .crit_count = 0U,
        .next_seq = 4U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_ring_only, &stats);

    setup_recorder(&fake, &ctx, 0U, 2U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&ctx, EDR_SEV_DEBUG, 2U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&ctx, EDR_SEV_INFO, 2U, 2U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_DISABLED, edr_log(&ctx, EDR_SEV_WARN, 2U, 3U, NULL, 0U));
    fake_hal_set_time(&fake, 77U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 2U, 4U, NULL, 0U));

    const edr_stats_t expected_crit_only = {
        .ring_capacity = 0U,
        .crit_capacity = 2U,
        .ring_count = 0U,
        .crit_count = 1U,
        .next_seq = 2U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_crit_only, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 2U, 4U, 1U, 77U, zero_payload);
}

static void test_ring_overwrite_preserves_crit_and_chronological_order(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    const edr_frame_t sentinel = make_sentinel_frame();
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 3U, 2U);

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 0x0101U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_WARN, 2U, 0x0102U, NULL, 0U));
    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 3U, 0x0103U, NULL, 0U));
    fake_hal_set_time(&fake, 40U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_DEBUG, 4U, 0x0104U, NULL, 0U));
    fake_hal_set_time(&fake, 50U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 5U, 0x0105U, NULL, 0U));
    fake_hal_set_time(&fake, 60U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 6U, 0x0106U, NULL, 0U));

    const edr_stats_t expected_stats = {
        .ring_capacity = 3U,
        .crit_capacity = 2U,
        .ring_count = 3U,
        .crit_count = 2U,
        .next_seq = 7U,
        .overwrite_count = 1U,
        .dropped_crit_count = 0U,
        .corrupted_count = 0U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_stats, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_WARN, 2U, 0x0102U, 2U, 20U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 3U, 0x0103U, 3U, 30U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 2U, &out));
    assert_frame_fields(&out, EDR_SEV_DEBUG, 4U, 0x0104U, 4U, 40U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 3U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 5U, 0x0105U, 5U, 50U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 4U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 6U, 0x0106U, 6U, 60U, zero_payload);

    out = sentinel;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 5U, &out));
    assert_frame_equal(&sentinel, &out);
}

static void test_crit_full_drops_without_overwriting(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 2U, 2U);

    fake_hal_set_time(&fake, 1U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 1U, 0x0011U, NULL, 0U));
    fake_hal_set_time(&fake, 2U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 1U, 0x0022U, NULL, 0U));
    fake_hal_set_time(&fake, 3U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&ctx, EDR_SEV_CRIT, 1U, 0x0033U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&ctx, EDR_SEV_CRIT, 1U, 0x0044U, NULL, 0U));
    fake_hal_set_time(&fake, 5U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 2U, 0x0055U, NULL, 0U));

    const edr_stats_t expected_stats = {
        .ring_capacity = 2U,
        .crit_capacity = 2U,
        .ring_count = 1U,
        .crit_count = 2U,
        .next_seq = 4U,
        .overwrite_count = 0U,
        .dropped_crit_count = 2U,
        .corrupted_count = 0U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_stats, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 1U, 0x0011U, 1U, 1U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 1U, 0x0022U, 2U, 2U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 2U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 2U, 0x0055U, 3U, 5U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 3U, &out));
}

static void test_read_null_and_bounds_preserve_out_frame(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    const edr_frame_t sentinel = make_sentinel_frame();
    edr_frame_t out = sentinel;

    setup_recorder(&fake, &ctx, 2U, 1U);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_read(NULL, 0U, &out));
    assert_frame_equal(&sentinel, &out);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_read(&ctx, 0U, NULL));

    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 0U, &out));
    assert_frame_equal(&sentinel, &out);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 3U, &out));
    assert_frame_equal(&sentinel, &out);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));

    out = sentinel;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 1U, &out));
    assert_frame_equal(&sentinel, &out);
}

static void test_read_skips_corrupted_slot(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    const edr_frame_t sentinel = make_sentinel_frame();
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 3U, 2U);

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 0x01U, NULL, 0U));
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_WARN, 2U, 0x02U, NULL, 0U));
    fake_hal_set_time(&fake, 30U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 3U, 0x03U, NULL, 0U));
    fake_hal_set_time(&fake, 40U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_DEBUG, 4U, 0x04U, NULL, 0U));
    fake_hal_set_time(&fake, 50U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 5U, 0x05U, NULL, 0U));

    const uint32_t corrupt_offset = (2U * EDR_FRAME_SIZE) + 5U;
    fake.storage[corrupt_offset] = (uint8_t)((uint32_t)fake.storage[corrupt_offset] ^ 0x01U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_WARN, 2U, 0x02U, 2U, 20U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_fields(&out, EDR_SEV_CRIT, 3U, 0x03U, 3U, 30U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 2U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 5U, 0x05U, 5U, 50U, zero_payload);

    out = sentinel;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 3U, &out));
    assert_frame_equal(&sentinel, &out);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    TEST_ASSERT_EQUAL_UINT32(0U, stats.corrupted_count);
}

static void test_log_io_error_keeps_state_unchanged(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    edr_frame_t out = {0};
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 2U, 2U);

    fake_hal_set_time(&fake, 10U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 0x01U, NULL, 0U));

    fake.fail_write_after = 0;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_log(&ctx, EDR_SEV_INFO, 1U, 0x02U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_log(&ctx, EDR_SEV_CRIT, 1U, 0x03U, NULL, 0U));

    const edr_stats_t expected_after_first_fail = {
        .ring_capacity = 2U,
        .crit_capacity = 2U,
        .ring_count = 1U,
        .crit_count = 0U,
        .next_seq = 2U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_after_first_fail, &stats);

    fake.fail_write_after = -1;
    fake_hal_set_time(&fake, 20U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 0x04U, NULL, 0U));

    fake.fail_write_after = 0;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_log(&ctx, EDR_SEV_WARN, 1U, 0x05U, NULL, 0U));

    const edr_stats_t expected_after_overwrite_fail = {
        .ring_capacity = 2U,
        .crit_capacity = 2U,
        .ring_count = 2U,
        .crit_count = 0U,
        .next_seq = 3U,
        .overwrite_count = 0U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_after_overwrite_fail, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 1U, 0x01U, 1U, 10U, zero_payload);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 1U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 1U, 0x04U, 2U, 20U, zero_payload);
}

static void test_read_io_error_preserves_out_frame(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    const edr_frame_t sentinel = make_sentinel_frame();
    edr_frame_t out = sentinel;

    setup_recorder(&fake, &ctx, 2U, 1U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 2U, 2U, NULL, 0U));

    fake.fail_read_after = 0;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_read(&ctx, 0U, &out));
    assert_frame_equal(&sentinel, &out);

    fake.fail_read_after = 4;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_read(&ctx, 1U, &out));
    assert_frame_equal(&sentinel, &out);
}

static void test_get_stats_null_guard(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    const edr_stats_t sentinel = make_sentinel_stats();
    edr_stats_t stats = sentinel;

    setup_recorder(&fake, &ctx, 1U, 1U);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_get_stats(NULL, &stats));
    assert_stats_equal(&sentinel, &stats);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_get_stats(&ctx, NULL));
}

static void test_clear_erases_storage_resets_stats_and_preserves_capacity(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};
    const edr_frame_t sentinel = make_sentinel_frame();
    edr_frame_t out = sentinel;
    const uint8_t zero_payload[EDR_PAYLOAD_SIZE] = {0U};

    setup_recorder(&fake, &ctx, 2U, 1U);

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_WARN, 1U, 2U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_DEBUG, 1U, 3U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 2U, 4U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_FULL, edr_log(&ctx, EDR_SEV_CRIT, 2U, 5U, NULL, 0U));

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_clear(&ctx));

    for (size_t i = 0U; i < 3U * EDR_FRAME_SIZE; i += 1U) {
        TEST_ASSERT_EQUAL_HEX8(EDR_BLANK_BYTE, fake.storage[i]);
    }

    const edr_stats_t expected_reset = {.ring_capacity = 2U, .crit_capacity = 1U, .next_seq = 1U};
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_reset, &stats);

    TEST_ASSERT_EQUAL_INT(EDR_ERR_OUT_OF_RANGE, edr_read(&ctx, 0U, &out));
    assert_frame_equal(&sentinel, &out);

    fake_hal_set_time(&fake, 999U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 9U, 0x99U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_read(&ctx, 0U, &out));
    assert_frame_fields(&out, EDR_SEV_INFO, 9U, 0x99U, 1U, 999U, zero_payload);
}

static void test_clear_null_and_io_error(void) {
    fake_hal_t fake = {0};
    edr_ctx_t ctx = {0};
    edr_stats_t stats = {0};

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_clear(NULL));

    setup_recorder(&fake, &ctx, 2U, 1U);
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_INFO, 1U, 1U, NULL, 0U));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_log(&ctx, EDR_SEV_CRIT, 2U, 2U, NULL, 0U));

    fake.fail_write_after = 1;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_IO, edr_clear(&ctx));

    const edr_stats_t expected_unchanged = {
        .ring_capacity = 2U,
        .crit_capacity = 1U,
        .ring_count = 1U,
        .crit_count = 1U,
        .next_seq = 3U
    };
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_get_stats(&ctx, &stats));
    assert_stats_equal(&expected_unchanged, &stats);

    fake.fail_write_after = -1;
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_clear(&ctx));
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_init_null_and_hal_guards);
    RUN_TEST(test_init_capacity_guards_and_overflow);
    RUN_TEST(test_uninitialized_ctx_returns_invalid_arg);
    RUN_TEST(test_log_validation_guards);
    RUN_TEST(test_log_payload_empty_partial_and_full);
    RUN_TEST(test_disabled_partitions);
    RUN_TEST(test_ring_overwrite_preserves_crit_and_chronological_order);
    RUN_TEST(test_crit_full_drops_without_overwriting);
    RUN_TEST(test_read_null_and_bounds_preserve_out_frame);
    RUN_TEST(test_read_skips_corrupted_slot);
    RUN_TEST(test_log_io_error_keeps_state_unchanged);
    RUN_TEST(test_read_io_error_preserves_out_frame);
    RUN_TEST(test_get_stats_null_guard);
    RUN_TEST(test_clear_erases_storage_resets_stats_and_preserves_capacity);
    RUN_TEST(test_clear_null_and_io_error);

    return UNITY_END();
}
