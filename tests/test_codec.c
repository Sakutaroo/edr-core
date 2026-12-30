#include "unity.h"

#include "edr_codec.h"
#include "edr_crc.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

void setUp(void) {
}

void tearDown(void) {
}

static edr_frame_t make_valid_frame(void) {
    const edr_frame_t frame = {
        .version = EDR_FORMAT_VERSION,
        .severity = EDR_SEV_CRIT,
        .subsystem_id = 0x05U,
        .event_code = 0x0102U,
        .seq_num = 0x12345678U,
        .timestamp_ms = 0x89ABCDEFU,
        .payload = {0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U, 0x70U, 0x80U},
        .crc16 = 0xBEEFU
    };

    return frame;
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

static void assert_frame_equal(const edr_frame_t *expected, const edr_frame_t *actual) {
    TEST_ASSERT_EQUAL_UINT8(expected->version, actual->version);
    TEST_ASSERT_EQUAL_INT((int)expected->severity, (int)actual->severity);
    TEST_ASSERT_EQUAL_UINT8(expected->subsystem_id, actual->subsystem_id);
    TEST_ASSERT_EQUAL_HEX16(expected->event_code, actual->event_code);
    TEST_ASSERT_EQUAL_HEX32(expected->seq_num, actual->seq_num);
    TEST_ASSERT_EQUAL_HEX32(expected->timestamp_ms, actual->timestamp_ms);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected->payload, actual->payload, EDR_PAYLOAD_SIZE);
    TEST_ASSERT_EQUAL_HEX16(expected->crc16, actual->crc16);
}

static void rewrite_crc(uint8_t raw[EDR_FRAME_SIZE]) {
    const uint16_t crc = edr_crc16(raw, 22U);

    raw[22] = (uint8_t)((uint32_t)crc & 0xFFU);
    raw[23] = (uint8_t)(((uint32_t)crc >> 8U) & 0xFFU);
}

static void test_is_blank_all_ff_returns_true(void) {
    uint8_t raw[EDR_FRAME_SIZE];

    (void)memset(raw, (int)EDR_BLANK_BYTE, sizeof(raw));
    TEST_ASSERT_TRUE(edr_codec_is_blank(raw));
}

static void test_is_blank_single_modified_byte_returns_false(void) {
    uint8_t raw[EDR_FRAME_SIZE];

    for (size_t i = 0U; i < EDR_FRAME_SIZE; i += 1U) {
        (void)memset(raw, (int)EDR_BLANK_BYTE, sizeof(raw));
        raw[i] = 0xFEU;
        TEST_ASSERT_FALSE(edr_codec_is_blank(raw));
    }
}

static void test_is_blank_null_returns_false(void) {
    TEST_ASSERT_FALSE(edr_codec_is_blank(NULL));
}

static void test_encode_null_pointers_return_err(void) {
    const edr_frame_t frame = make_valid_frame();
    uint8_t raw[EDR_FRAME_SIZE] = {0};

    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_encode(NULL, raw));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_encode(&frame, NULL));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_encode(NULL, NULL));
}

static void test_encode_invalid_args_return_err(void) {
    edr_frame_t frame = make_valid_frame();
    uint8_t raw[EDR_FRAME_SIZE] = {0};

    frame.version = (uint8_t)(EDR_FORMAT_VERSION + 1U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_codec_encode(&frame, raw));

    frame = make_valid_frame();
    frame.severity = (edr_severity_t)((uint32_t)EDR_SEV_CRIT + 1U);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_codec_encode(&frame, raw));

    frame = make_valid_frame();
    frame.severity = (edr_severity_t)(-1);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_codec_encode(&frame, raw));

    frame = make_valid_frame();
    frame.seq_num = 0U;
    TEST_ASSERT_EQUAL_INT(EDR_ERR_INVALID_ARG, edr_codec_encode(&frame, raw));
}

static void test_encode_writes_little_endian_layout(void) {
    const edr_frame_t frame = make_valid_frame();
    const uint8_t expected_prefix[22] = {
        0x52U, 0xEDU,
        0x13U,
        0x05U,
        0x02U, 0x01U,
        0x78U, 0x56U, 0x34U, 0x12U,
        0xEFU, 0xCDU, 0xABU, 0x89U,
        0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U, 0x70U, 0x80U
    };
    uint8_t raw[EDR_FRAME_SIZE] = {0};

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame, raw));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_prefix, raw, sizeof(expected_prefix));

    const uint16_t expected_crc = edr_crc16(expected_prefix, sizeof(expected_prefix));
    TEST_ASSERT_EQUAL_HEX8((uint8_t)((uint32_t)expected_crc & 0xFFU), raw[22]);
    TEST_ASSERT_EQUAL_HEX8((uint8_t)(((uint32_t)expected_crc >> 8U) & 0xFFU), raw[23]);
}

static void test_encode_ignores_input_crc16(void) {
    edr_frame_t frame_a = make_valid_frame();
    edr_frame_t frame_b = make_valid_frame();
    uint8_t raw_a[EDR_FRAME_SIZE] = {0};
    uint8_t raw_b[EDR_FRAME_SIZE] = {0};

    frame_a.crc16 = 0x0000U;
    frame_b.crc16 = 0xFFFFU;

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame_a, raw_a));
    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame_b, raw_b));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw_a, raw_b, EDR_FRAME_SIZE);
}

static void test_encode_decode_roundtrip_all_severities(void) {
    for (uint32_t sev = (uint32_t)EDR_SEV_DEBUG; sev <= (uint32_t)EDR_SEV_CRIT; sev += 1U) {
        edr_frame_t input = make_valid_frame();
        uint8_t raw[EDR_FRAME_SIZE] = {0};
        edr_frame_t decoded = {0};

        input.severity = (edr_severity_t)sev;
        input.seq_num = 1U + sev;

        TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&input, raw));
        TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_decode(raw, &decoded));

        input.crc16 = edr_crc16(raw, 22U);
        assert_frame_equal(&input, &decoded);
    }
}

static void test_decode_null_pointers_return_err(void) {
    const edr_frame_t frame = make_valid_frame();
    uint8_t raw[EDR_FRAME_SIZE] = {0};
    edr_frame_t decoded = {0};

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame, raw));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_decode(NULL, &decoded));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_decode(raw, NULL));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_NULL_PTR, edr_codec_decode(NULL, NULL));
}

static void test_decode_corrupt_header_and_seq_preserve_out_frame(void) {
    const edr_frame_t frame = make_valid_frame();
    const edr_frame_t sentinel = make_sentinel_frame();
    uint8_t valid_raw[EDR_FRAME_SIZE] = {0};
    uint8_t mutated[EDR_FRAME_SIZE] = {0};
    edr_frame_t decoded = sentinel;

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame, valid_raw));

    (void)memcpy(mutated, valid_raw, sizeof(mutated));
    mutated[0] = (uint8_t)((uint32_t)mutated[0] ^ 0x01U);
    rewrite_crc(mutated);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(mutated, &decoded));
    assert_frame_equal(&sentinel, &decoded);

    (void)memcpy(mutated, valid_raw, sizeof(mutated));
    mutated[2] = (uint8_t)(((uint32_t)mutated[2] & 0x0FU) | (2U << 4U));
    rewrite_crc(mutated);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(mutated, &decoded));
    assert_frame_equal(&sentinel, &decoded);

    (void)memcpy(mutated, valid_raw, sizeof(mutated));
    mutated[2] = (uint8_t)(((uint32_t)mutated[2] & 0xF0U) | 4U);
    rewrite_crc(mutated);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(mutated, &decoded));
    assert_frame_equal(&sentinel, &decoded);

    (void)memcpy(mutated, valid_raw, sizeof(mutated));
    mutated[6] = 0U;
    mutated[7] = 0U;
    mutated[8] = 0U;
    mutated[9] = 0U;
    rewrite_crc(mutated);
    TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(mutated, &decoded));
    assert_frame_equal(&sentinel, &decoded);
}

static void test_decode_single_bit_flip_returns_corrupt_and_preserves_out_frame(void) {
    const edr_frame_t frame = make_valid_frame();
    const edr_frame_t sentinel = make_sentinel_frame();
    uint8_t valid_raw[EDR_FRAME_SIZE] = {0};
    uint8_t mutated[EDR_FRAME_SIZE] = {0};
    edr_frame_t decoded = sentinel;

    TEST_ASSERT_EQUAL_INT(EDR_OK, edr_codec_encode(&frame, valid_raw));

    for (size_t i = 0U; i < EDR_FRAME_SIZE; i += 1U) {
        for (uint32_t bit = 0U; bit < 8U; bit += 1U) {
            (void)memcpy(mutated, valid_raw, sizeof(mutated));
            mutated[i] = (uint8_t)((uint32_t)mutated[i] ^ (1U << bit));
            TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(mutated, &decoded));
            assert_frame_equal(&sentinel, &decoded);
        }
    }
}

static void test_decode_blank_frame_returns_corrupt(void) {
    const edr_frame_t sentinel = make_sentinel_frame();
    uint8_t raw[EDR_FRAME_SIZE];
    edr_frame_t decoded = sentinel;

    (void)memset(raw, (int)EDR_BLANK_BYTE, sizeof(raw));
    TEST_ASSERT_EQUAL_INT(EDR_ERR_CORRUPT, edr_codec_decode(raw, &decoded));
    assert_frame_equal(&sentinel, &decoded);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_is_blank_all_ff_returns_true);
    RUN_TEST(test_is_blank_single_modified_byte_returns_false);
    RUN_TEST(test_is_blank_null_returns_false);
    RUN_TEST(test_encode_null_pointers_return_err);
    RUN_TEST(test_encode_invalid_args_return_err);
    RUN_TEST(test_encode_writes_little_endian_layout);
    RUN_TEST(test_encode_ignores_input_crc16);
    RUN_TEST(test_encode_decode_roundtrip_all_severities);
    RUN_TEST(test_decode_null_pointers_return_err);
    RUN_TEST(test_decode_corrupt_header_and_seq_preserve_out_frame);
    RUN_TEST(test_decode_single_bit_flip_returns_corrupt_and_preserves_out_frame);
    RUN_TEST(test_decode_blank_frame_returns_corrupt);

    return UNITY_END();
}
