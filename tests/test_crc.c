#include "unity.h"

#include "edr_crc.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

void setUp(void) {
}

void tearDown(void) {
}

static void test_crc16_standard_check_vector(void) {
    const uint8_t data[] = "123456789";
    const size_t len = sizeof(data) - 1U;

    TEST_ASSERT_EQUAL_HEX16(0x29B1U, edr_crc16(data, len));
}

static void test_crc16_single_byte_matches_trace(void) {
    const uint8_t data[] = {0x31U};

    TEST_ASSERT_EQUAL_HEX16(0xC782U, edr_crc16(data, sizeof(data)));
}

static void test_crc16_two_bytes_matches_trace(void) {
    const uint8_t data[] = {0x31U, 0x32U};

    TEST_ASSERT_EQUAL_HEX16(0x3DBAU, edr_crc16(data, sizeof(data)));
}

static void test_crc16_single_zero_byte(void) {
    const uint8_t data[] = {0x00U};

    TEST_ASSERT_EQUAL_HEX16(0xE1F0U, edr_crc16(data, sizeof(data)));
}

static void test_crc16_empty_buffer_returns_init(void) {
    const uint8_t data[] = {0x42U};

    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, edr_crc16(data, 0U));
}

static void test_crc16_null_pointer_returns_init(void) {
    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, edr_crc16(NULL, 0U));
    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, edr_crc16(NULL, 16U));
}

static void test_crc16_does_not_stop_at_zero_byte(void) {
    const uint8_t first[] = {0x31U, 0x00U, 0x32U};
    const uint8_t second[] = {0x31U, 0x00U, 0x33U};

    TEST_ASSERT_NOT_EQUAL_HEX16(edr_crc16(first, sizeof(first)), edr_crc16(second, sizeof(second)));
}

static void test_crc16_single_bit_flip_changes_result(void) {
    const uint8_t data[] = "123456789";
    const size_t len = sizeof(data) - 1U;
    const uint16_t baseline = 0x29B1U;
    uint8_t mutated[sizeof(data) - 1U];

    for (size_t i = 0U; i < len; i += 1U) {
        for (uint32_t bit = 0U; bit < 8U; bit += 1U) {
            (void)memcpy(mutated, data, len);
            mutated[i] = (uint8_t)((uint32_t)mutated[i] ^ (1U << bit));
            TEST_ASSERT_NOT_EQUAL_HEX16(baseline, edr_crc16(mutated, len));
        }
    }
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_crc16_standard_check_vector);
    RUN_TEST(test_crc16_single_byte_matches_trace);
    RUN_TEST(test_crc16_two_bytes_matches_trace);
    RUN_TEST(test_crc16_single_zero_byte);
    RUN_TEST(test_crc16_empty_buffer_returns_init);
    RUN_TEST(test_crc16_null_pointer_returns_init);
    RUN_TEST(test_crc16_does_not_stop_at_zero_byte);
    RUN_TEST(test_crc16_single_bit_flip_changes_result);

    return UNITY_END();
}
