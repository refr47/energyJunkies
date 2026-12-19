#pragma once
#include <ctime>
#include <cstdint>

// Common limits also apply when WEATHER_API is disabled.
constexpr int WEATHER_PREHEAT_MAX_BONUS = 20;
constexpr int WEATHER_PREHEAT_MAX_SAFE = 80;
constexpr time_t WEATHER_DATA_MAX_AGE_SEC = 6 * 3600;
constexpr uint32_t WEATHER_FETCH_INTERVAL_MS = 60UL * 60 * 1000;
constexpr uint32_t WEATHER_RETRY_INTERVAL_MS = 5UL * 60 * 1000;
constexpr unsigned WEATHER_PUBLISHED_HOURS = 24;

struct FORECAST_HOUR {
    time_t end = 0; // UTC end of the preceding hourly interval
    float irradiation = 0; // W/m2 on the module plane
    float cloud = 0; // percent
    float temperature = 0; // degrees Celsius
    int pvPower = 0; // watts, same model as the daily forecast
};

struct PROGNOSE {
    time_t issuedAt = 0;
    unsigned hourCount = 0;
    FORECAST_HOUR hours[WEATHER_PUBLISHED_HOURS]{};
    int preheatBonus = 0;
    int forecastToday = 0;          // Full local day, Wh; used only for trend
    int forecastRemainingToday = 0; // Only future part of today's intervals, Wh
    int forecastTomorrow = 0;
    int forecastDayAfterTomorrow = 0;
    bool valid = false;
    time_t validUntil = 0;
    float cloudAverage = 0.5f;      // Tomorrow + day after tomorrow, [0,1]
    float tempOutside = 20.0f;
    float pvRatio = 1.0f;           // Today / weaker of next two days, [0,4]
};

// Pure parser/model, independent of network and GPIO; uses local timezone.
bool weather_parse(const char *payload, time_t now, PROGNOSE &forecast);
int weather_preheatBonus(int today, int remaining, int tomorrow, int dayAfter,
                         float &ratio);
#ifdef WEATHER_API
bool weather_fetch(PROGNOSE &forecast);
#ifdef FEATURE_MQTT
bool weather_publishPart(const PROGNOSE &forecast, unsigned part);
constexpr unsigned WEATHER_PART_COUNT = 4;
#endif
#endif
