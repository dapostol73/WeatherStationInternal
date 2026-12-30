#ifndef _APP_HELPER_H_
#define _APP_HELPER_H_

#include <stdint.h>

//******************************//
// Calculations                 //
//******************************//
// No Arduino or hardware dependency, so test/test_logic can run them on a PC.
// Use fixed width types only: int and long differ between AVR and PC.

/// @brief True once more than intervalSecs has passed. Safe across millis() rollover.
extern bool intervalElapsed(uint32_t nowMillis, uint32_t lastMillis, uint32_t intervalSecs);

/// @brief Value for a "last run" timer so that it is due again in retrySecs, not intervalSecs.
extern uint32_t retryTimer(uint32_t nowMillis, uint32_t intervalSecs, uint32_t retrySecs);

/// @brief First of `shown` consecutive forecasts to display: skips forecasts that are past or less
///        than an hour away, but never so many that fewer than `shown` are left.
template <typename T>
uint8_t firstUpcomingForecast(const T *forecasts, uint8_t count, uint8_t shown, uint32_t nowUtc)
{
	uint8_t first = 0;
	while (first + shown < count && forecasts[first].observationTime < nowUtc + 3600UL)
	{
		first++;
	}
	return first;
}

extern float clampPercent(float value);

#ifdef ARDUINO // The rest needs the board

#include <Arduino.h>
#include <limits.h>
#include <TimeLib.h>
#include <WiFiEspAT.h>
#include <Timezone.h> 
#ifdef HTTP_TIME_CLIENT
	#include <HTTPTimeClient.h>
#else
	#include <NTPClient.h>
#endif

#define LCDWIKITOUCH
#ifdef LCDWIKITOUCH
	#include <LCDWIKI_TOUCH.h>
#else
	#include <TFT_Touch.h>
#endif

enum TouchState
{
	NONE,
	UPDATE,
	FORWARD,
	BACKWARD
};

struct TouchResult
{
	bool IsTouched;
	uint16_t X;
	uint16_t Y;
	TouchState State;
};

extern void initHelpers();

extern TouchResult touchTest();

extern void updateSystemTime();

/// @brief now() is local time, use this to compare with timestamps from web services.
extern time_t utcNow();

/// @brief Convert a UTC timestamp for display, in the configured time zone.
extern time_t toLocalTime(time_t utc);

extern void printCurrentTime();

extern String formatTimeISO8601UTC(time_t time);

#endif // ARDUINO

#endif
