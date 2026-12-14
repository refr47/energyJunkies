#include "gridLoads.h"

#ifdef FEATURE_MQTT
#include "app_state.h"
#include "curTime.h"
#include "mqtt.h"
#include "utils.h"
#include "debugConsole.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <time.h>




/*



wp/on wird an zwei Stellen verarbeitet:

1. In der MQTT-Logik abonniert der ESP das Thema. Eine eingehende Nachricht wird vom MQTT-Callback an die Verbraucherlogik weitergegeben.
2. In gridLoads.cpp akzeptiert onStatus() auf wp/on nur die Payload 1. Danach setzt es für die Wärmepumpe on = true, available = true und fresh = true.

Das bedeutet zunächst nur: Loxone meldet „WP läuft“. Es löst keine sofortige EVU-Sperre aus. Bei der nächsten PID-Auswertung prüft gridLoadsEvaluate(), ob das Viertelstundenbudget Entlastung verlangt. Nur dann kann die laufende WP ausgewählt werden; der ESP fordert anschließend über evu/on mit 1 die Sperre an. Für die erwartete Entlastung verwendet er derzeit die eingetragenen 3600 W, weil wp/on keinen Verbrauchswert enthält.

wp/off mit 0 meldet entsprechend „WP steht“. Keines der beiden WP-Themen bestätigt, ob der EVU-Eingang tatsächlich gesperrt ist.

*/

namespace {
constexpr uint32_t STATUS_MAX_AGE_MS = 90000;
constexpr uint32_t COMMAND_RETRY_MS = 10000;
constexpr uint32_t RESTORE_HOLD_MS = 60000;

/** @brief Verwaltet MQTT-Lasten, EVU-Sperren und die Lastabwurf-Reihenfolge. */
class GridLoadController {
public:
    /** @brief Erstellt die feste Konfiguration der externen Lasten. */
    GridLoadController() : loads_{
        {"wp", "Wärmepumpe", 3600, 1, GridLoadControl::EvuBlock, 900,
         MqttTopicId::HeatPumpOn, MqttTopicId::HeatPumpOff,
         MqttTopicId::EvuOn, MqttTopicId::EvuOff},
        {"load2", "Verbraucher 2", 0, 2, GridLoadControl::Switch, 0},
        {"load3", "Verbraucher 3", 0, 3, GridLoadControl::Switch, 0},
        {"load4", "Verbraucher 4", 0, 4, GridLoadControl::Switch, 0},
    } {}
    /** @brief Liefert die Konfiguration aller externen Lasten. */
    const GridLoadConfig *configs() const { return loads_; }
    /** @brief Registriert Status- und Verbindungsrückmeldungen bei MQTT. */
    bool init();
    /** @brief Wertet Messwerte aus und aktualisiert Lastanforderungen.
     * @pre Der Aufrufer hält die Anwendungssperre für DATA.
     */
    void evaluate(); // caller holds the application DATA lock
    /** @brief Prüft die Gültigkeit eines ausstehenden Schaltbefehls. */
    bool commandCurrent(MqttTopicId topic, const char *instance, const char *payload);
    /** @brief Liefert den nächsten ausstehenden EVU-Befehl an die MQTT-Task. */
    bool nextEvuCommand(MqttTopicId &topic, char *payload, size_t payloadSize,
                        unsigned &index, uint32_t &revision);
    /** @brief Vermerkt die Annahme einer EVU-Publikation durch den Broker. */
    void evuPublished(unsigned index, uint32_t revision, bool blocked);

private:
    const GridLoadConfig loads_[GRID_LOAD_COUNT];
    /** @brief Leitet eine MQTT-Statusmeldung an die Instanz weiter. */
    static void statusCallback(void *context, MqttTopicRef topic,
                               const uint8_t *payload, unsigned length);
    /** @brief Leitet einen MQTT-Verbindungswechsel an die Instanz weiter. */
    static void connectionCallback(void *context, bool connected, bool brokerChanged);
    /** @brief Aktualisiert den Laufzustand einer Last aus ihrer MQTT-Meldung. */
    void onStatus(MqttTopicRef topic, const uint8_t *payload, unsigned length);
    /** @brief Markiert Statuswerte nach Verbindungsverlust als veraltet. */
    void onConnection(bool connected);
    /** @brief Ändert die angeforderte EVU-Sperre und erhöht ihre Revision. */
    void requestEvu(GridLoadRuntime &state, bool block);
    /** @brief Sendet oder wiederholt einen Schaltbefehl für eine Last. */
    bool sendCommand(unsigned i, GridLoadRuntime &state, bool on, bool retry = false);
    /** @brief Lässt alte Statusmeldungen gewöhnlicher Lasten verfallen. */
    void expireFreshness(WEBSOCK_DATA &data, uint32_t now);
    /** @brief Gibt eigene Lastsperren bei inaktiver Begrenzung wieder frei. */
    void restoreWhenInactive(WEBSOCK_DATA &data, uint32_t now);
    /** @brief Wiederholt ausstehende Schaltbefehle nach Ablauf der Wartezeit. */
    void retryPending(WEBSOCK_DATA &data, uint32_t now);
    /** @brief Berechnet den verbleibenden Bedarf nach schon angeforderten Abwürfen. */
    int remainingReduction(const WEBSOCK_DATA &data);
    /** @brief Zieht eine noch nicht publizierte EVU-Freigabe zurück. */
    bool cancelQueuedRelease(WEBSOCK_DATA &data);
    /** @brief Wirft verfügbare Lasten nach Priorität ab. */
    void shed(WEBSOCK_DATA &data, int needed, uint32_t now);
    /** @brief Gibt Lasten bei ausreichender Reserve schrittweise frei. */
    void restore(WEBSOCK_DATA &data, uint32_t now);

    MqttTopicRef statusTopics_[GRID_LOAD_COUNT * 2]{};
    unsigned statusTopicCount_ = 0;
    uint32_t nextCommandId_ = 1;
    uint32_t lastShedAt_ = 0;
};

GridLoadController controller;

void GridLoadController::requestEvu(GridLoadRuntime &state, bool block)
{
    auto &e = state.evu;
    if (e.blockRequested == block) return;
    e.blockRequested = block;
    e.releaseReadySinceMs = 0;
    ++e.revision;
    if (!e.revision) ++e.revision;
    if (!block) state.shedPowerW = 0;
    state.lastCommandMs = millis();
}

/** @brief Prüft die Mindestdauer einer vom Broker angenommenen EVU-Sperre.
 * @param cfg Konfiguration der Last.
 * @param e Laufzustand ihrer EVU-Sperre.
 * @param now Aktueller Zeitstempel in Millisekunden.
 * @return Wahr, wenn die Sperre publiziert wurde und die Mindestdauer abgelaufen ist.
 */
bool evuMinimumElapsed(const GridLoadConfig &cfg, const GridLoadEvuRuntime &e, uint32_t now)
{
    return e.blockPublished && uint32_t(now - e.blockedSinceMs) >= cfg.minBlockSeconds * 1000UL;
}

bool GridLoadController::sendCommand(unsigned i, GridLoadRuntime &state, bool on, bool retry)
{
    if (!retry) state.commandId = ++nextCommandId_;
    const time_t now = time(nullptr);
    char payload[96];
    snprintf(payload, sizeof(payload), "{\"on\":%s,\"commandId\":%u,\"validUntil\":%lld}",
             on ? "true" : "false", state.commandId, static_cast<long long>(now + 15));
    if (!mqtt_publish(MqttTopicId::LoadSet, payload, loads_[i].id)) return false;
    state.desiredOn = on;
    state.pending = true;
    state.lastCommandMs = millis();
    return true;
}

void GridLoadController::statusCallback(void *context, MqttTopicRef topic,
                                        const uint8_t *payload, unsigned length)
{
    static_cast<GridLoadController *>(context)->onStatus(topic, payload, length);
}

void GridLoadController::connectionCallback(void *context, bool connected, bool)
{
    static_cast<GridLoadController *>(context)->onConnection(connected);
}

void GridLoadController::onStatus(MqttTopicRef topic, const uint8_t *payload, unsigned length)
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        if (loads_[i].control != GridLoadControl::EvuBlock) continue;
        const bool on = topic.id == loads_[i].runningOnTopic &&
                        topic.id != MqttTopicId::None && topic.instance &&
                        !strcmp(topic.instance, loads_[i].id);
        const bool off = topic.id == loads_[i].runningOffTopic &&
                         topic.id != MqttTopicId::None && topic.instance &&
                         !strcmp(topic.instance, loads_[i].id);
        if (!on && !off) continue;
        if (!payload || length != 1 || payload[0] != (on ? '1' : '0')) return;
        if (!appLockData(50)) return;
        auto &s = g_app.webSockData.gridLoads.loads[i];
        s.on = on;
        s.available = true;
        s.fresh = true;
        s.lastSeenMs = millis();
        appUnlockData();
        return;
    }
    unsigned i = 0;
    for (; i < GRID_LOAD_COUNT && !(topic.id == MqttTopicId::LoadState &&
          topic.instance && !strcmp(topic.instance, loads_[i].id)); ++i) {}
    if (i == GRID_LOAD_COUNT || !time_isSynchronized() || !payload || length > 192) return;
    JsonDocument doc;
    if (deserializeJson(doc, payload, length) || !doc["on"].is<bool>() ||
        !doc["available"].is<bool>() || !doc["powerW"].is<uint32_t>() ||
        (!doc["ts"].is<int64_t>() && !doc["ts"].is<int>())) return;
    const int64_t now = time(nullptr);
    const int64_t stamp = doc["ts"].as<int64_t>();
    if (stamp < now - 90 || stamp > now + 10) return;
    const uint32_t watts = doc["powerW"].as<uint32_t>();
    if (watts > 1000000) return;
    if (!appLockData(50)) return;
    auto &s = g_app.webSockData.gridLoads.loads[i];
    s.on = doc["on"].as<bool>();
    s.available = doc["available"].as<bool>();
    s.actualW = s.on ? watts : 0;
    s.lastSeenMs = millis();
    s.fresh = true;
    const uint32_t ack = doc["commandId"] | 0U;
    if (s.pending && ack == s.commandId && s.on == s.desiredOn) {
        s.pending = false;
        if (!s.desiredOn) s.shedByUs = true;
        else { s.shedByUs = false; s.shedPowerW = 0; }
    }
    if (!s.pending && s.shedByUs && s.on) {
        s.shedByUs = false;
        s.shedPowerW = 0;
    }
    appUnlockData();
}

void GridLoadController::onConnection(bool connected)
{
    if (connected || !appLockData(50)) return;
    for (auto &s : g_app.webSockData.gridLoads.loads) {
        s.fresh = false;
        s.evu.publishedRevision = 0;
    }
    appUnlockData();
}
bool GridLoadController::init()
{
    statusTopicCount_ = 0;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        if (loads_[i].control == GridLoadControl::EvuBlock) {
            if (loads_[i].runningOnTopic != MqttTopicId::None)
                statusTopics_[statusTopicCount_++] = {loads_[i].runningOnTopic, loads_[i].id};
            if (loads_[i].runningOffTopic != MqttTopicId::None)
                statusTopics_[statusTopicCount_++] = {loads_[i].runningOffTopic, loads_[i].id};
        } else statusTopics_[statusTopicCount_++] = {MqttTopicId::LoadState, loads_[i].id};
    }
    return mqtt_register_load_receiver(statusTopics_, statusTopicCount_,
                                       this, statusCallback, connectionCallback);
}

bool GridLoadController::nextEvuCommand(MqttTopicId &topic, char *payload,
                                        size_t payloadSize, unsigned &index, uint32_t &revision)
{
    if (!payload || payloadSize < 2 || !appLockData(50)) return false;
    bool found = false;
    auto &data = g_app.webSockData;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        const auto &cfg = loads_[i];
        const auto &e = data.gridLoads.loads[i].evu;
        if (cfg.control != GridLoadControl::EvuBlock || !e.revision ||
            e.revision == e.publishedRevision) continue;
        const MqttTopicId selected = e.blockRequested ? cfg.blockOnTopic : cfg.blockOffTopic;
        if (selected == MqttTopicId::None) continue;
        topic = selected;
        payload[0] = e.blockRequested ? '1' : '0';
        payload[1] = '\0';
        index = i;
        revision = e.revision;
        found = true;
        break;
    }
    appUnlockData();
    return found;
}

void GridLoadController::evuPublished(unsigned index, uint32_t revision, bool blocked)
{
    if (index >= GRID_LOAD_COUNT || !appLockData(50)) return;
    auto &e = g_app.webSockData.gridLoads.loads[index].evu;
    if (e.revision == revision && e.blockRequested == blocked) {
        e.publishedRevision = revision;
        if (blocked && !e.blockPublished) {
            e.blockedSinceMs = millis();
            e.blockPublished = true;
            g_app.webSockData.gridLoads.loads[index].lastCommandMs = e.blockedSinceMs;
        } else if (!blocked) e.blockPublished = false;
        LOG_INFO(TAG_MQTT, "EVU %s broker accepted: %s", loads_[index].id,
                 blocked ? "blocked" : "released");
    }
    appUnlockData();
}

bool GridLoadController::commandCurrent(MqttTopicId topic, const char *instance, const char *payload)
{
    unsigned i = 0;
    for (; i < GRID_LOAD_COUNT && !(topic == MqttTopicId::LoadSet &&
          instance && !strcmp(instance, loads_[i].id)); ++i) {}
    if (i == GRID_LOAD_COUNT || !time_isSynchronized()) return false;
    JsonDocument doc;
    if (deserializeJson(doc, payload) || !doc["on"].is<bool>() ||
        !doc["commandId"].is<uint32_t>() ||
        (!doc["validUntil"].is<int64_t>() && !doc["validUntil"].is<int>())) return false;
    if (doc["validUntil"].as<int64_t>() < time(nullptr)) return false;
    if (!appLockData(50)) return false;
    const auto &data = g_app.webSockData;
    const auto &s = data.gridLoads.loads[i];
    const bool on = doc["on"].as<bool>();
    const bool measured = !strcmp(data.gridDemand.status, "ready") ||
                          !strcmp(data.gridDemand.status, "collecting");
    const bool current = s.fresh && s.pending && s.commandId == doc["commandId"].as<uint32_t>() &&
        s.desiredOn == on && (on || (data.setupData.gridDemand.enabled &&
        data.setupData.gridDemand.enforceLimit && measured && data.energyState.valid &&
        !isEnergyNight(data.setupData.energyPolling)));
    appUnlockData();
    return current;
}

void GridLoadController::expireFreshness(WEBSOCK_DATA &data, uint32_t now)
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (loads_[i].control != GridLoadControl::EvuBlock)
            s.fresh = s.fresh && uint32_t(now - s.lastSeenMs) <= STATUS_MAX_AGE_MS;
    }
}

void GridLoadController::restoreWhenInactive(WEBSOCK_DATA &data, uint32_t now)
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (loads_[i].control == GridLoadControl::EvuBlock) {
            if (s.evu.blockRequested && evuMinimumElapsed(loads_[i], s.evu, now))
                requestEvu(s, false);
            continue;
        }
        if (!s.fresh) continue;
        if ((s.shedByUs || (s.pending && !s.desiredOn)) &&
            (!s.pending || !s.desiredOn)) sendCommand(i, s, true);
        else if (s.pending && s.desiredOn &&
                 uint32_t(now - s.lastCommandMs) >= COMMAND_RETRY_MS)
            sendCommand(i, s, true, true);
    }
}

void GridLoadController::retryPending(WEBSOCK_DATA &data, uint32_t now)
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (s.pending && s.fresh && uint32_t(now - s.lastCommandMs) >= COMMAND_RETRY_MS)
            sendCommand(i, s, s.desiredOn, true);
    }
}

int GridLoadController::remainingReduction(const WEBSOCK_DATA &data)
{
    int needed = data.gridDemand.externalReductionW;
    // The grid sample can predate a just-issued command. Do not shed another
    // load against that same old measurement while its response is pending.
    for (const auto &s : data.gridLoads.loads)
        if ((s.pending && !s.desiredOn) ||
            (s.shedByUs && int32_t(s.lastCommandMs - data.energyState.sampledAt) > 0))
            needed = std::max(0, needed - static_cast<int>(s.shedPowerW));
    // A block request can only be credited against a sample taken before it
    // was sent. A newer grid sample already includes its effect.
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        const auto &s = data.gridLoads.loads[i];
        if (loads_[i].control == GridLoadControl::EvuBlock && s.evu.blockRequested &&
            (s.evu.revision != s.evu.publishedRevision ||
             int32_t(s.lastCommandMs - data.energyState.sampledAt) > 0))
            needed = std::max(0, needed - static_cast<int>(s.shedPowerW));
    }
    return needed;
}

bool GridLoadController::cancelQueuedRelease(WEBSOCK_DATA &data)
{
    // A release still waiting for the broker can be withdrawn when the
    // measured budget deteriorates again.
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (loads_[i].control != GridLoadControl::EvuBlock || !s.evu.blockPublished ||
            s.evu.blockRequested || s.evu.revision == s.evu.publishedRevision) continue;
        requestEvu(s, true);
        s.shedPowerW = loads_[i].nominalW;
        return true;
    }
    return false;
}

void GridLoadController::shed(WEBSOCK_DATA &data, int needed, uint32_t now)
{
    // Use configured priority, independent of table position.
    bool selected[GRID_LOAD_COUNT] = {};
    for (unsigned n = 0; n < GRID_LOAD_COUNT && needed > 0; ++n) {
        int best = -1;
        for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
            const auto &s = data.gridLoads.loads[i];
            if (selected[i] || !s.fresh || !s.available || !s.on || s.pending) continue;
            if (loads_[i].control == GridLoadControl::EvuBlock) {
                if (s.evu.blockRequested || !loads_[i].nominalW) continue;
            } else if (loads_[i].control != GridLoadControl::Switch || !s.actualW) continue;
            if (best < 0 || loads_[i].priority < loads_[best].priority) best = i;
        }
        if (best < 0) break;
        selected[best] = true;
        auto &s = data.gridLoads.loads[best];
        const uint32_t power = loads_[best].control == GridLoadControl::EvuBlock
            ? (s.actualW ? s.actualW : loads_[best].nominalW) : s.actualW;
        if (loads_[best].control == GridLoadControl::EvuBlock) {
            requestEvu(s, true);
            s.shedPowerW = power;
            lastShedAt_ = now;
            needed -= static_cast<int>(power);
            // Observe a fresh aggregate grid sample before another request.
            break;
        }
        if (sendCommand(best, s, false)) {
            s.shedPowerW = power;
            lastShedAt_ = now;
            needed -= static_cast<int>(power);
        }
    }
}

void GridLoadController::restore(WEBSOCK_DATA &data, uint32_t now)
{
    // Restore at most one load per hold period, in reverse priority order.
    if (uint32_t(now - lastShedAt_) < RESTORE_HOLD_MS) return;
    const double headroom = data.gridDemand.allowedRemainingImportW - data.energyState.p_grid;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        if (loads_[i].control != GridLoadControl::EvuBlock) continue;
        auto &s = data.gridLoads.loads[i];
        const double required = s.shedPowerW + data.setupData.gridDemand.limitW * 0.05 + 500;
        if (!s.evu.blockRequested || headroom <= required) s.evu.releaseReadySinceMs = 0;
        else if (!s.evu.releaseReadySinceMs) s.evu.releaseReadySinceMs = now;
    }
    int best = -1;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        const auto &s = data.gridLoads.loads[i];
        if (loads_[i].control == GridLoadControl::EvuBlock) {
            if (!s.evu.blockRequested || !evuMinimumElapsed(loads_[i], s.evu, now) ||
                !s.evu.releaseReadySinceMs ||
                uint32_t(now - s.evu.releaseReadySinceMs) < RESTORE_HOLD_MS) continue;
            if (best < 0 || loads_[i].priority > loads_[best].priority) best = i;
            continue;
        }
        if (!s.fresh || !s.shedByUs || s.pending || !s.available) continue;
        if (best < 0 || loads_[i].priority > loads_[best].priority) best = i;
    }
    if (best >= 0) {
        auto &s = data.gridLoads.loads[best];
        if (headroom > s.shedPowerW + data.setupData.gridDemand.limitW * 0.05 + 500) {
            if (loads_[best].control == GridLoadControl::EvuBlock) {
                requestEvu(s, false);
                lastShedAt_ = now;
            } else if (sendCommand(best, s, true)) lastShedAt_ = now;
        }
    }
}

void GridLoadController::evaluate()
{
    auto &data = g_app.webSockData;
    const uint32_t now = millis();
    expireFreshness(data, now);
    if (!data.setupData.mqttEnabled || !data.states.mqtt || !time_isSynchronized()) {
        for (auto &s : data.gridLoads.loads) s.evu.releaseReadySinceMs = 0;
        return;
    }

    const auto &d = data.gridDemand;
    const bool night = !strcmp(d.status, "night");
    const bool disabled = !data.setupData.gridDemand.enabled || !data.setupData.gridDemand.enforceLimit;
    const bool measured = !strcmp(d.status, "ready") || !strcmp(d.status, "collecting");
    if (night || disabled) {
        restoreWhenInactive(data, now);
        return;
    }
    if (!measured || !data.energyState.valid) {
        for (auto &s : data.gridLoads.loads) s.evu.releaseReadySinceMs = 0;
        return;
    }

    retryPending(data, now);
    const int needed = remainingReduction(data);
    if (needed > 0) {
        for (auto &s : data.gridLoads.loads) s.evu.releaseReadySinceMs = 0;
        if (!cancelQueuedRelease(data)) shed(data, needed, now);
        return;
    }
    restore(data, now);
}

} // namespace

const GridLoadConfig *gridLoadConfigs() { return controller.configs(); }
bool gridLoadsInit() { return controller.init(); }
void gridLoadsEvaluate() { controller.evaluate(); }
bool gridLoadsCommandCurrent(MqttTopicId topic, const char *instance, const char *payload)
{
    return controller.commandCurrent(topic, instance, payload);
}
bool gridLoadsNextEvuCommand(MqttTopicId &topic, char *payload, size_t payloadSize,
                             unsigned &index, uint32_t &revision)
{
    return controller.nextEvuCommand(topic, payload, payloadSize, index, revision);
}
void gridLoadsEvuPublished(unsigned index, uint32_t revision, bool blocked)
{
    controller.evuPublished(index, revision, blocked);
}

#else
const GridLoadConfig *gridLoadConfigs() { return nullptr; }
bool gridLoadsInit() { return false; }
void gridLoadsEvaluate() {}
bool gridLoadsCommandCurrent(MqttTopicId, const char *, const char *) { return false; }
bool gridLoadsNextEvuCommand(MqttTopicId &, char *, size_t, unsigned &, uint32_t &) { return false; }
void gridLoadsEvuPublished(unsigned, uint32_t, bool) {}
#endif
