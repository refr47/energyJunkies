#include "mqttTopics.h"

#include <cstdio>
#include <cstring>

// Build flags may override the Fronius-compatible Loxone topic names.
#ifndef LOXONE_TOPIC_P_GRID
#define LOXONE_TOPIC_P_GRID "fronius/p_grid_watt"
#endif
#ifndef LOXONE_TOPIC_P_LOAD
#define LOXONE_TOPIC_P_LOAD "fronius/p_load_watt"
#endif
#ifndef LOXONE_TOPIC_P_PV
#define LOXONE_TOPIC_P_PV "fronius/p_pv_watt"
#endif
#ifndef LOXONE_TOPIC_P_AKKU
#define LOXONE_TOPIC_P_AKKU "fronius/p_batt_watt"
#endif
#ifndef LOXONE_TOPIC_SOC
#define LOXONE_TOPIC_SOC "fronius/p_socc_prozent"
#endif


#ifndef ESP_HEAT_PUMP_TOPIC_ON
#define ESP_HEAT_PUMP_TOPIC_ON "wp/on"
#endif
#ifndef ESP_HEAT_PUMP_TOPIC_OFF
#define ESP_HEAT_PUMP_TOPIC_OFF "wp/off"
#endif
#ifndef ESP_EVU_TOPIC_ON
#define ESP_EVU_TOPIC_ON "evu/on"
#endif
#ifndef ESP_EVU_TOPIC_OFF
#define ESP_EVU_TOPIC_OFF "evu/off"
#endif

#ifndef ESP_BOILER_TOPIC_POWER
#define ESP_BOILER_TOPIC_POWER "boiler/watt"
#endif
#ifndef ESP_BOILER_TOPIC_TEMP
#define ESP_BOILER_TOPIC_TEMP "boiler/temp"
#endif

#ifndef ESP_ALARM_SENSOR1_TOPIC
#define ESP_ALARM_SENSOR1_TOPIC "alarm/sensor/s1"       
#endif 
#ifndef ESP_ALARM_SENSOR2_TOPIC
#define ESP_ALARM_SENSOR2_TOPIC "alarm/sensor/s2"
#endif  
#ifndef ESP_ALARM_SENSOR3_TOPIC
#define ESP_ALARM_SENSOR3_TOPIC "alarm/sensor/s3"
#endif
#ifndef ESP_MODBUS_RECONNECT_TOPIC
#define ESP_MODBUS_RECONNECT_TOPIC "modbus/connection/reconnect"
#endif
#ifndef ESP_MODBUS_WRONG_PRODUCTION_TOPIC
#define ESP_MODBUS_WRONG_PRODUCTION_TOPIC "modbus/error/currentProduction"
#endif         

namespace {
constexpr MqttTopicSpec topics[] = {
    {MqttTopicId::FroniusGridW, LOXONE_TOPIC_P_GRID, MqttDirection::Subscribe, MqttOwner::Energy, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::FroniusLoadW, LOXONE_TOPIC_P_LOAD, MqttDirection::Subscribe, MqttOwner::Energy, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::FroniusPvW, LOXONE_TOPIC_P_PV, MqttDirection::Subscribe, MqttOwner::Energy, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::FroniusBatteryW, LOXONE_TOPIC_P_AKKU, MqttDirection::Subscribe, MqttOwner::Energy, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::FroniusSoc, LOXONE_TOPIC_SOC, MqttDirection::Subscribe, MqttOwner::Energy, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::HeatPumpOn, ESP_HEAT_PUMP_TOPIC_ON, MqttDirection::Subscribe, MqttOwner::GridLoads, MqttPayload::BooleanDigit, MqttDelivery::Queue, false, 0},
    {MqttTopicId::HeatPumpOff, ESP_HEAT_PUMP_TOPIC_OFF, MqttDirection::Subscribe, MqttOwner::GridLoads, MqttPayload::BooleanDigit, MqttDelivery::Queue, false, 0},
    {MqttTopicId::EvuOn, ESP_EVU_TOPIC_ON, MqttDirection::Publish, MqttOwner::GridLoads, MqttPayload::BooleanDigit, MqttDelivery::EvuSnapshot, false, 0},
    {MqttTopicId::EvuOff, ESP_EVU_TOPIC_OFF, MqttDirection::Publish, MqttOwner::GridLoads, MqttPayload::BooleanDigit, MqttDelivery::EvuSnapshot, false, 0},
    {MqttTopicId::BoilerPower, ESP_BOILER_TOPIC_POWER, MqttDirection::Publish, MqttOwner::Heating, MqttPayload::Number, MqttDelivery::HeatingSnapshot, true, 0},
    {MqttTopicId::BoilerTemperature, ESP_BOILER_TOPIC_TEMP, MqttDirection::Publish, MqttOwner::Heating, MqttPayload::Number, MqttDelivery::HeatingSnapshot, true, 0},
    {MqttTopicId::EnergyPwm, "energy/pwm", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::EnergyAvailable, "energy/available", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::AlarmSensor1, ESP_ALARM_SENSOR1_TOPIC, MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::AlarmSensor2, ESP_ALARM_SENSOR2_TOPIC, MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::AlarmSensor3, ESP_ALARM_SENSOR3_TOPIC, MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::ModbusReconnect, "modbus/connection/reconnect", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Text, MqttDelivery::Queue, false, 0},
    {MqttTopicId::ModbusWrongProduction, "modbus/error/currentProduction", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Number, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LogWarning, "log/logw", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Text, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LogError, "log/loge", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Text, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LogDebug, "log/logd", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Text, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LogInfo, "log/logi", MqttDirection::Publish, MqttOwner::Diagnostics, MqttPayload::Text, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LoadState, "energy/loads/%s/state", MqttDirection::Subscribe, MqttOwner::GridLoads, MqttPayload::Json, MqttDelivery::Queue, false, 0},
    {MqttTopicId::LoadSet, "energy/loads/%s/set", MqttDirection::Publish, MqttOwner::GridLoads, MqttPayload::Json, MqttDelivery::LoadCommand, false, 10000},
    {MqttTopicId::FroniusTelemetry, "energy/fronius/telemetry", MqttDirection::Publish, MqttOwner::Energy, MqttPayload::Json, MqttDelivery::Queue, false, 120000},
    {MqttTopicId::WeatherForecast, "energy/weather/forecast", MqttDirection::Publish, MqttOwner::Energy, MqttPayload::Json, MqttDelivery::Queue, false, 300000},
};

static_assert(sizeof(topics) / sizeof(topics[0]) == static_cast<unsigned>(MqttTopicId::Count),
              "MQTT topic table must match MqttTopicId");

/** @brief Erkennt MQTT-Pfade mit Lastkennungs-Platzhalter.
 * @param id Themenkennung.
 * @return Wahr für LoadState oder LoadSet.
 */
bool isLoadTemplate(MqttTopicId id)
{
    return id == MqttTopicId::LoadState || id == MqttTopicId::LoadSet;
}

/** @brief Prüft eine Lastkennung auf zulässige Pfadzeichen.
 * @param id Nullterminierte Lastkennung.
 * @return Wahr für eine nichtleere Kennung aus Buchstaben, Ziffern, _ und -.
 */
bool validInstance(const char *id)
{
    if (!id || !*id) return false;
    for (const char *p = id; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')) return false;
    return true;
}
}

const MqttTopicSpec *mqttTopicSpec(MqttTopicId id)
{
    for (const auto &topic : topics)
        if (topic.id == id) return &topic;
    return nullptr;
}

const char *mqttTopicPath(MqttTopicId id)
{
    const auto *spec = mqttTopicSpec(id);
    return spec && !isLoadTemplate(id) ? spec->path : nullptr;
}

bool mqttTopicFormat(MqttTopicRef ref, char *out, size_t outSize)
{
    const auto *spec = mqttTopicSpec(ref.id);
    if (!spec || !out || !outSize) return false;
    if (isLoadTemplate(ref.id)) {
        if (!validInstance(ref.instance)) return false;
        const int length = snprintf(out, outSize, spec->path, ref.instance);
        return length > 0 && static_cast<size_t>(length) < outSize;
    }
    // A fixed subscription may carry an instance as routing metadata.
    const size_t length = strlen(spec->path);
    if (length >= outSize) return false;
    memcpy(out, spec->path, length + 1);
    return true;
}
