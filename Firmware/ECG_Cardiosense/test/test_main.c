#include <unity.h>
#include "config.h"
#include "filters.h"
#include "ring_buffer.h"

void setUp(void) {
    // Runs before each test
}

void tearDown(void) {
    // Runs after each test
}

void test_ring_buffer_init(void) {
    TEST_ASSERT_TRUE(ring_buffer_init());
}

void test_filters_init(void) {
    TEST_ASSERT_TRUE(filters_init());
}

void app_main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ring_buffer_init);
    RUN_TEST(test_filters_init);
    UNITY_END();
}