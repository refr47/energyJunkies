#pragma once
#include <stdint.h>
#include <stddef.h>
#include "mqttTopics.h"

constexpr unsigned GRID_LOAD_COUNT = 4;

// EvuBlock requests an external inhibit; it does not switch the appliance's
// own controller or imply that the appliance was running.
/** @brief Art der Ansteuerung einer externen Last. */
enum class GridLoadControl : uint8_t { Switch, Adjustable, EvuBlock };

/** @brief Feste MQTT-Themen, Leistung und Abwurfpriorität einer externen Last. */
struct GridLoadConfig {
    char id[10];
    char name[40];
    uint32_t nominalW; // planning estimate; individual power telemetry is optional for EVU loads
    uint8_t priority; // 1 is shed first
    GridLoadControl control;
    uint32_t minBlockSeconds; // minimum time after broker accepts EVU block before release
    MqttTopicId runningOnTopic = MqttTopicId::None;
    MqttTopicId runningOffTopic = MqttTopicId::None;
    MqttTopicId blockOnTopic = MqttTopicId::None;
    MqttTopicId blockOffTopic = MqttTopicId::None;
};

/** @brief Bekannter Zustand einer EVU-Sperre. */
enum class GridLoadEvuFeedback : uint8_t { Unknown, Released, Blocked };

/** @brief Laufzustand einer EVU-Sperranforderung.
 * Eine publizierte Sperre wurde vom MQTT-Broker angenommen; der Zustand am
 * EVU-Eingang ist dadurch noch nicht bestätigt.
 */
struct GridLoadEvuRuntime {
    bool blockRequested = false;
    GridLoadEvuFeedback feedback = GridLoadEvuFeedback::Unknown;
    uint32_t lastFeedbackMs = 0;
    uint32_t blockedSinceMs = 0;
    bool blockPublished = false;
    uint32_t revision = 0;
    uint32_t publishedRevision = 0;
    uint32_t releaseReadySinceMs = 0;
};
 
/** @brief Mess-, Befehls- und EVU-Zustand einer externen Last. */
struct GridLoadRuntime {
    // Legacy MQTT load state. EVU loads must not infer their block state from on.
    bool fresh = false;
    bool on = false;
    bool available = false;
    bool shedByUs = false;
    bool pending = false;
    bool desiredOn = true;
    uint32_t actualW = 0;
    uint32_t shedPowerW = 0;
    uint32_t lastSeenMs = 0;
    uint32_t lastCommandMs = 0;
    uint32_t commandId = 0;
    GridLoadEvuRuntime evu;
};

/** @brief Gemeinsamer Laufzustand aller konfigurierten externen Lasten. */
struct GridLoadsState {
    GridLoadRuntime loads[GRID_LOAD_COUNT];
};

/** @brief Liefert die Konfiguration der externen Lasten.
 * @return Zeiger auf GRID_LOAD_COUNT Einträge; nullptr ohne MQTT-Unterstützung.
 */
const GridLoadConfig *gridLoadConfigs();
/** @brief Registriert die MQTT-Statusrückmeldungen der Lasten.
 * @return Wahr bei erfolgreicher Registrierung.
 */
bool gridLoadsInit();
/** @brief Wertet das Netzlastbudget aus und schaltet externe Lasten.
 * @pre Der Aufrufer hält die Anwendungssperre für DATA.
 */
void gridLoadsEvaluate(); // called with application DATA lock held
/** @brief Prüft, ob ein MQTT-Schaltbefehl noch aktuell ist.
 * @param topic MQTT-Thema des Befehls.
 * @param instance Lastkennung im Thema.
 * @param payload JSON-Payload des Befehls.
 * @return Wahr, wenn der Befehl noch zur aktuellen Anforderung passt.
 */
bool gridLoadsCommandCurrent(MqttTopicId topic, const char *instance, const char *payload);
/** @brief Holt den nächsten noch nicht publizierten EVU-Befehl.
 * @param[out] topic MQTT-Thema des Befehls.
 * @param[out] payload Zielpuffer für die Payload.
 * @param payloadSize Größe des Zielpuffers in Byte.
 * @param[out] index Index der betroffenen Last.
 * @param[out] revision Versionsnummer der Anforderung.
 * @return Wahr, wenn ein Befehl bereitsteht.
 * @note Nur von der MQTT-Task aufzurufen.
 */
bool gridLoadsNextEvuCommand(MqttTopicId &topic, char *payload, size_t payloadSize,
                             unsigned &index, uint32_t &revision);
/** @brief Bestätigt die Annahme eines EVU-Befehls durch den MQTT-Broker.
 * @param index Index der betroffenen Last.
 * @param revision Publizierte Versionsnummer.
 * @param blocked Wahr für Sperre, falsch für Freigabe.
 */
void gridLoadsEvuPublished(unsigned index, uint32_t revision, bool blocked);
