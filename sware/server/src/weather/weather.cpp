#include "weather.h"
#include "utils.h"
#include "debugConsole.h"
#if defined(WEATHER_API) && defined(FEATURE_MQTT)
#include <ArduinoJson.h>
#include "mqtt.h"
#endif

#ifdef WEATHER_API
// Hourly radiation is the mean of the preceding hour. Request an extra day
// so the interval ending at midnight after day 3 is available as well.
// Installation: tilt 30 degrees; azimuth +35 degrees west of south
// (Open-Meteo convention: south=0, west=+90, east=-90).
static const char *PARAM = WEATHER_API "/v1/forecast?"
    "latitude=48.24&longitude=13.3208"
    "&hourly=cloud_cover,global_tilted_irradiance,temperature_2m"
    "&tilt=30&azimuth=35"
    "&timezone=Europe%2FVienna&timeformat=unixtime&forecast_days=4";

bool weather_fetch(PROGNOSE &forecast)
{
    forecast = PROGNOSE{};
    int status = 0;
    String payload = util_GET_Request(PARAM, &status);
    if (status != 200 || !weather_parse(payload.c_str(), time(nullptr), forecast)) {
        LOG_ERROR(TAG_WEATHER, "Weather unavailable or invalid (HTTP %d)", status);
        return false;
    }
    LOG_INFO(TAG_WEATHER, "PV today=%dWh remaining=%dWh tomorrow=%dWh dayAfter=%dWh ratio=%.2f bonus=%dC",
             forecast.forecastToday, forecast.forecastRemainingToday,
             forecast.forecastTomorrow, forecast.forecastDayAfterTomorrow,
             forecast.pvRatio, forecast.preheatBonus);
    return true;
}

#ifdef FEATURE_MQTT
bool weather_publishPart(const PROGNOSE &forecast, unsigned part)
{
    if (!forecast.valid || part >= WEATHER_PART_COUNT ||
        forecast.hourCount != WEATHER_PUBLISHED_HOURS || !forecast.issuedAt) return false;
    JsonDocument doc;
    doc["issued_at"] = static_cast<int64_t>(forecast.issuedAt);
    doc["part"] = part;
    doc["parts"] = WEATHER_PART_COUNT;
    JsonArray hours = doc["hours"].to<JsonArray>();
    constexpr unsigned hoursPerPart = WEATHER_PUBLISHED_HOURS / WEATHER_PART_COUNT;
    for (unsigned i = part * hoursPerPart; i < (part + 1) * hoursPerPart; ++i) {
        const auto &h = forecast.hours[i];
        JsonArray row = hours.add<JsonArray>();
        row.add(static_cast<int64_t>(h.end));
        row.add(h.irradiation);
        row.add(h.cloud);
        row.add(h.temperature);
        row.add(h.pvPower);
    }
    char payload[384];
    const size_t size = serializeJson(doc, payload, sizeof(payload));
    if (!size || size >= sizeof(payload) - 1 || doc.overflowed()) {
        LOG_ERROR(TAG_WEATHER, "Weather MQTT part %u exceeds payload limit", part);
        return false;
    }
    if (!mqtt_publish(MqttTopicId::WeatherForecast, payload)) return false;
    LOG_INFO(TAG_WEATHER, "Weather MQTT part %u/%u queued, %u bytes",
             part + 1, WEATHER_PART_COUNT, static_cast<unsigned>(size));
    return true;
}
#endif
#endif
