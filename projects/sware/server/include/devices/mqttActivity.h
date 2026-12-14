#pragma once

#include <stdint.h>

#ifdef FEATURE_MQTT

constexpr unsigned MQTT_ACTIVITY_CAPACITY = 8;

/** @brief Gekürzter Datensatz einer gesendeten oder empfangenen MQTT-Nachricht. */
struct MqttActivityEvent {
    uint32_t sequence;
    uint32_t recordedAtMs;
    bool received;
    char topic[49];
    char payload[33];
};

/** @brief Momentaufnahme des begrenzten MQTT-Aktivitätspuffers. */
struct MqttActivitySnapshot {
    MqttActivityEvent events[MQTT_ACTIVITY_CAPACITY];
    unsigned count;
    bool hasPublished;
    bool hasReceived;
    MqttActivityEvent lastPublished;
    MqttActivityEvent lastReceived;
};

/** @brief Merkt eine MQTT-Aktivität im threadsicheren Ringpuffer.
 * @param received Wahr für Empfang, falsch für Versand.
 * @param topic MQTT-Pfad; nullptr wird ignoriert.
 * @param payload Nachrichteninhalt; nullptr wird ignoriert.
 * @note Pfad und Payload werden auf die Feldgrößen von MqttActivityEvent gekürzt.
 */
void mqttActivity_record(bool received, const char *topic, const char *payload);
/** @brief Leert den Verlauf und setzt die Kennzeichen letzter Aktivitäten zurück. */
void mqttActivity_clear();
/** @brief Kopiert den Aktivitätsverlauf in absteigender zeitlicher Reihenfolge.
 * @param[out] snapshot Zielstruktur für den aktuellen Verlauf.
 */
void mqttActivity_snapshot(MqttActivitySnapshot &snapshot);

#endif
