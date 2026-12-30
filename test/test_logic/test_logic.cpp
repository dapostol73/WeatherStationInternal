// Runs on the PC: pio test -e native
#include <unity.h>
#include "ApplicationHelper.h"

void setUp() {}
void tearDown() {}

struct Slot { uint32_t observationTime; };

const uint32_t HOUR = 3600UL;

void test_interval()
{
	TEST_ASSERT_FALSE(intervalElapsed(60000, 0, 60));
	TEST_ASSERT_TRUE(intervalElapsed(60001, 0, 60));
	TEST_ASSERT_TRUE(intervalElapsed(60001, 0xFFFFFFFFUL, 60));
	// timers start at LONG_MIN, which must be due straight after boot
	TEST_ASSERT_TRUE(intervalElapsed(10, 0x80000000UL, 125UL * 60));
}

void test_failed_fetch_is_retried_early()
{
	const uint32_t interval = 125UL * 60, retry = 5UL * 60;
	const uint32_t starts[] = { 1000UL, 50000000UL, 0xFFFFFF00UL };
	for (uint8_t i = 0; i < 3; i++)
	{
		uint32_t last = retryTimer(starts[i], interval, retry);
		TEST_ASSERT_FALSE(intervalElapsed(starts[i] + retry * 1000UL, last, interval));
		TEST_ASSERT_TRUE(intervalElapsed(starts[i] + retry * 1000UL + 1, last, interval));
	}
}

void test_upcoming_forecasts()
{
	const Slot slots[] = { { 100 * HOUR }, { 106 * HOUR }, { 112 * HOUR }, { 118 * HOUR } };
	TEST_ASSERT_EQUAL_UINT8(0, firstUpcomingForecast(slots, 4, 3, 98 * HOUR));
	TEST_ASSERT_EQUAL_UINT8(0, firstUpcomingForecast(slots, 4, 3, 99 * HOUR));
	TEST_ASSERT_EQUAL_UINT8(1, firstUpcomingForecast(slots, 4, 3, 99 * HOUR + 1));
	// never runs past the end, however late it is
	TEST_ASSERT_EQUAL_UINT8(1, firstUpcomingForecast(slots, 4, 3, 500 * HOUR));
	TEST_ASSERT_EQUAL_UINT8(0, firstUpcomingForecast(slots, 3, 3, 500 * HOUR));
	TEST_ASSERT_EQUAL_UINT8(0, firstUpcomingForecast(slots, 0, 3, 500 * HOUR));
}

void test_clamp_percent()
{
	TEST_ASSERT_EQUAL_FLOAT(100.0f, clampPercent(108.4f));
	TEST_ASSERT_EQUAL_FLOAT(0.0f, clampPercent(-3.0f));
	TEST_ASSERT_EQUAL_FLOAT(42.5f, clampPercent(42.5f));
}

int main()
{
	UNITY_BEGIN();
	RUN_TEST(test_interval);
	RUN_TEST(test_failed_fetch_is_retried_early);
	RUN_TEST(test_upcoming_forecasts);
	RUN_TEST(test_clamp_percent);
	return UNITY_END();
}
