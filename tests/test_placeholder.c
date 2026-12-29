#include "edr/edr_core.h"
#include "unity.h"

void setUp(void) {
}

void tearDown(void) {
}

static void test_placeholder_returns_positive_value(void) {
    TEST_ASSERT_EQUAL_INT(42, edr_placeholder(42U));
}

static void test_placeholder_returns_zero(void) {
    TEST_ASSERT_EQUAL_INT(0, edr_placeholder(0U));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_placeholder_returns_positive_value);
    RUN_TEST(test_placeholder_returns_zero);
    return UNITY_END();
}
