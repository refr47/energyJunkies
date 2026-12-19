#pragma once

#include <stddef.h>
#include <stdint.h>

// Every MQTT path and its transport policy is defined in mqttTopics.cpp.
// LoadState and LoadSet contain one %s placeholder for GridLoadConfig::id.
/** @brief Stabile Kennungen aller MQTT-Themen der Anwendung. */
enum class MqttTopicId : uint8_t {
    FroniusGridW,
    FroniusLoadW,
    FroniusPvW,
    FroniusBatteryW,
    FroniusSoc,
    HeatPumpOn,
    HeatPumpOff,
    EvuOn,
    EvuOff,
    BoilerPower,
    BoilerTemperature,
    EnergyPwm,
    EnergyAvailable,
    AlarmSensor1,
    AlarmSensor2,
    AlarmSensor3,
    ModbusReconnect,
    ModbusWrongProduction,
    LogWarning,
    LogError,
    LogDebug,
    LogInfo,
    LoadState,
    LoadSet,
    FroniusTelemetry,
    WeatherForecast,
    Count,
    None = 255
};

/** @brief Richtung eines MQTT-Themas aus Sicht des Geräts. */
enum class MqttDirection : uint8_t { Subscribe, Publish };
/** @brief Fachlicher Besitzer eines MQTT-Themas. */
enum class MqttOwner : uint8_t { Energy, GridLoads, Heating, Diagnostics };
/** @brief Erwartetes Format einer MQTT-Payload. */
enum class MqttPayload : uint8_t { Number, BooleanDigit, Json, Text };
/** @brief Versandart eines ausgehenden MQTT-Themas. */
enum class MqttDelivery : uint8_t { Queue, HeatingSnapshot, LoadCommand, EvuSnapshot };

/** @brief Pfad und Transportregeln eines MQTT-Themas. */
struct MqttTopicSpec {
    MqttTopicId id;
    const char *path;
    MqttDirection direction;
    MqttOwner owner;
    MqttPayload payload;
    MqttDelivery delivery;
    bool retained;
    uint32_t maxQueueAgeMs; // 0 means no age limit.
};

/** @brief Verweis auf ein MQTT-Thema mit optionaler Lastkennung.
 * Bei LoadState und LoadSet ersetzt instance den Platzhalter im Pfad.
 */
struct MqttTopicRef {
    MqttTopicId id;
    const char *instance = nullptr; // Load ID; required by templates, optional routing metadata otherwise.
};

/** @brief Sucht die Spezifikation einer Themenkennung.
 * @param id Themenkennung.
 * @return Zeiger auf die Spezifikation oder nullptr bei unbekannter Kennung.
 */
const MqttTopicSpec *mqttTopicSpec(MqttTopicId id);
/** @brief Formatiert einen festen oder lastbezogenen MQTT-Pfad.
 * @param ref Themenkennung und gegebenenfalls Lastkennung.
 * @param[out] out Zielpuffer für den nullterminierten Pfad.
 * @param outSize Größe des Zielpuffers in Byte.
 * @return Wahr bei gültigem Verweis und ausreichend großem Puffer.
 */
bool mqttTopicFormat(MqttTopicRef ref, char *out, size_t outSize);
/** @brief Liefert den Pfad eines Themas ohne Platzhalter.
 * @param id Themenkennung.
 * @return Fester Pfad oder nullptr bei unbekanntem oder parametrisiertem Thema.
 */
const char *mqttTopicPath(MqttTopicId id); // Fixed paths only; null for templates.
