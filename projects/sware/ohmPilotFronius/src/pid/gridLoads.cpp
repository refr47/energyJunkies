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

namespace {
GridLoadConfig loads[GRID_LOAD_COUNT] = {
    {"wp", "Wärmepumpe", 3600, 1, GridLoadControl::EvuBlock, 900,
     "wp/on", "wp/off", "evu/on", "evu/off"},
    {"load2", "Verbraucher 2", 0, 2, GridLoadControl::Switch, 0},
    {"load3", "Verbraucher 3", 0, 3, GridLoadControl::Switch, 0},
    {"load4", "Verbraucher 4", 0, 4, GridLoadControl::Switch, 0},
};
char statusTopicStorage[GRID_LOAD_COUNT][64];
char commandTopics[GRID_LOAD_COUNT][64];
const char *statusTopics[GRID_LOAD_COUNT * 2];
unsigned statusTopicCount = 0;
uint32_t nextCommandId = 1;
constexpr uint32_t STATUS_MAX_AGE_MS = 90000;
constexpr uint32_t COMMAND_RETRY_MS = 10000;
constexpr uint32_t RESTORE_HOLD_MS = 60000;
uint32_t lastShedAt = 0;

void requestEvu(GridLoadRuntime &state, bool block)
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

bool evuMinimumElapsed(const GridLoadConfig &cfg, const GridLoadEvuRuntime &e, uint32_t now)
{
    return e.blockPublished && uint32_t(now - e.blockedSinceMs) >= cfg.minBlockSeconds * 1000UL;
}

bool sendCommand(unsigned i, GridLoadRuntime &state, bool on, bool retry = false)
{
    if (!retry) state.commandId = ++nextCommandId;
    const time_t now = time(nullptr);
    char payload[96];
    snprintf(payload, sizeof(payload), "{\"on\":%s,\"commandId\":%u,\"validUntil\":%lld}",
             on ? "true" : "false", state.commandId, static_cast<long long>(now + 15));
    if (!mqtt_publish(commandTopics[i], payload)) return false;
    state.desiredOn = on;
    state.pending = true;
    state.lastCommandMs = millis();
    return true;
}

void onStatus(void *, const char *topic, const uint8_t *payload, unsigned length)
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        if (loads[i].control != GridLoadControl::EvuBlock) continue;
        const bool on = loads[i].runningOnTopic && !strcmp(topic, loads[i].runningOnTopic);
        const bool off = loads[i].runningOffTopic && !strcmp(topic, loads[i].runningOffTopic);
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
    for (; i < GRID_LOAD_COUNT && strcmp(topic, statusTopicStorage[i]); ++i) {}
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

void onConnection(void *, bool connected, bool)
{
    if (connected || !appLockData(50)) return;
    for (auto &s : g_app.webSockData.gridLoads.loads) {
        s.fresh = false;
        s.evu.publishedRevision = 0;
    }
    appUnlockData();
}
} // namespace

const GridLoadConfig *gridLoadConfigs() { return loads; }

bool gridLoadsInit()
{
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        snprintf(statusTopicStorage[i], sizeof(statusTopicStorage[i]),
                 "energy/loads/%s/state", loads[i].id);
        snprintf(commandTopics[i], sizeof(commandTopics[i]),
                 "energy/loads/%s/set", loads[i].id);
        if (loads[i].control == GridLoadControl::EvuBlock) {
            if (loads[i].runningOnTopic) statusTopics[statusTopicCount++] = loads[i].runningOnTopic;
            if (loads[i].runningOffTopic) statusTopics[statusTopicCount++] = loads[i].runningOffTopic;
        } else statusTopics[statusTopicCount++] = statusTopicStorage[i];
    }
    return mqtt_register_load_receiver(statusTopics, statusTopicCount,
                                       loads, onStatus, onConnection);
}

bool gridLoadsNextEvuCommand(char *topic, size_t topicSize, char *payload,
                             size_t payloadSize, unsigned &index, uint32_t &revision)
{
    if (!topic || !payload || !topicSize || payloadSize < 2 || !appLockData(50)) return false;
    bool found = false;
    auto &data = g_app.webSockData;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        const auto &cfg = loads[i];
        const auto &e = data.gridLoads.loads[i].evu;
        if (cfg.control != GridLoadControl::EvuBlock || !e.revision ||
            e.revision == e.publishedRevision) continue;
        const char *selected = e.blockRequested ? cfg.blockOnTopic : cfg.blockOffTopic;
        if (!selected || strlen(selected) >= topicSize) continue;
        strlcpy(topic, selected, topicSize);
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

void gridLoadsEvuPublished(unsigned index, uint32_t revision, bool blocked)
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
        LOG_INFO(TAG_MQTT, "EVU %s broker accepted: %s", loads[index].id,
                 blocked ? "blocked" : "released");
    }
    appUnlockData();
}

bool gridLoadsCommandCurrent(const char *topic, const char *payload)
{
    unsigned i = 0;
    for (; i < GRID_LOAD_COUNT && strcmp(topic, commandTopics[i]); ++i) {}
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

void gridLoadsEvaluate()
{
    auto &data = g_app.webSockData;
    const uint32_t now = millis();
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (loads[i].control != GridLoadControl::EvuBlock)
            s.fresh = s.fresh && uint32_t(now - s.lastSeenMs) <= STATUS_MAX_AGE_MS;
    }
    if (!data.setupData.mqttEnabled || !data.states.mqtt || !time_isSynchronized()) {
        for (auto &s : data.gridLoads.loads) s.evu.releaseReadySinceMs = 0;
        return;
    }

    const auto &d = data.gridDemand;
    const bool night = !strcmp(d.status, "night");
    const bool disabled = !data.setupData.gridDemand.enabled || !data.setupData.gridDemand.enforceLimit;
    const bool measured = !strcmp(d.status, "ready") || !strcmp(d.status, "collecting");

    if (night || disabled) {
        for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
            auto &s = data.gridLoads.loads[i];
            if (loads[i].control == GridLoadControl::EvuBlock) {
                if (s.evu.blockRequested && evuMinimumElapsed(loads[i], s.evu, now))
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
        return;
    }
    if (!measured || !data.energyState.valid) {
        for (auto &s : data.gridLoads.loads) s.evu.releaseReadySinceMs = 0;
        return;
    }

    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        auto &s = data.gridLoads.loads[i];
        if (s.pending && s.fresh && uint32_t(now - s.lastCommandMs) >= COMMAND_RETRY_MS)
            sendCommand(i, s, s.desiredOn, true);
    }

    int needed = d.externalReductionW;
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
        if (loads[i].control == GridLoadControl::EvuBlock && s.evu.blockRequested &&
            (s.evu.revision != s.evu.publishedRevision ||
             int32_t(s.lastCommandMs - data.energyState.sampledAt) > 0))
            needed = std::max(0, needed - static_cast<int>(s.shedPowerW));
    }
    if (needed > 0) {
        for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i)
            data.gridLoads.loads[i].evu.releaseReadySinceMs = 0;
        // A release still waiting for the broker can be withdrawn when the
        // measured budget deteriorates again.
        for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
            auto &s = data.gridLoads.loads[i];
            if (loads[i].control != GridLoadControl::EvuBlock || !s.evu.blockPublished ||
                s.evu.blockRequested || s.evu.revision == s.evu.publishedRevision) continue;
            requestEvu(s, true);
            s.shedPowerW = loads[i].nominalW;
            return;
        }
    }
    if (needed > 0) {
        // Use the configured priority, independent of table position. Only
        // reported current watts count as possible shedding.
        bool selected[GRID_LOAD_COUNT] = {};
        for (unsigned n = 0; n < GRID_LOAD_COUNT && needed > 0; ++n) {
            int best = -1;
            for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
                const auto &s = data.gridLoads.loads[i];
                if (selected[i] || !s.fresh || !s.available || !s.on || s.pending) continue;
                if (loads[i].control == GridLoadControl::EvuBlock) {
                    if (s.evu.blockRequested || !loads[i].nominalW) continue;
                } else if (loads[i].control != GridLoadControl::Switch || !s.actualW) continue;
                if (best < 0 || loads[i].priority < loads[best].priority) best = i;
            }
            if (best < 0) break;
            selected[best] = true;
            auto &s = data.gridLoads.loads[best];
            const uint32_t power = loads[best].control == GridLoadControl::EvuBlock
                ? (s.actualW ? s.actualW : loads[best].nominalW) : s.actualW;
            if (loads[best].control == GridLoadControl::EvuBlock) {
                requestEvu(s, true);
                s.shedPowerW = power;
                lastShedAt = now;
                needed -= static_cast<int>(power);
                // Observe a fresh aggregate grid sample before another request.
                break;
            }
            if (sendCommand(best, s, false)) {
                s.shedPowerW = power;
                lastShedAt = now;
                needed -= static_cast<int>(power);
            }
        }
        return;
    }
    // Restore at most one load per hold period, in reverse priority order.
    if (uint32_t(now - lastShedAt) < RESTORE_HOLD_MS) return;
    const double headroom = d.allowedRemainingImportW - data.energyState.p_grid;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        if (loads[i].control != GridLoadControl::EvuBlock) continue;
        auto &s = data.gridLoads.loads[i];
        const double required = s.shedPowerW + data.setupData.gridDemand.limitW * 0.05 + 500;
        if (!s.evu.blockRequested || headroom <= required) s.evu.releaseReadySinceMs = 0;
        else if (!s.evu.releaseReadySinceMs) s.evu.releaseReadySinceMs = now;
    }
    int best = -1;
    for (unsigned i = 0; i < GRID_LOAD_COUNT; ++i) {
        const auto &s = data.gridLoads.loads[i];
        if (loads[i].control == GridLoadControl::EvuBlock) {
            if (!s.evu.blockRequested || !evuMinimumElapsed(loads[i], s.evu, now) ||
                !s.evu.releaseReadySinceMs ||
                uint32_t(now - s.evu.releaseReadySinceMs) < RESTORE_HOLD_MS) continue;
            if (best < 0 || loads[i].priority > loads[best].priority) best = i;
            continue;
        }
        if (!s.fresh || !s.shedByUs || s.pending || !s.available) continue;
        if (best < 0 || loads[i].priority > loads[best].priority) best = i;
    }
    if (best >= 0) {
        auto &s = data.gridLoads.loads[best];
        if (headroom > s.shedPowerW + data.setupData.gridDemand.limitW * 0.05 + 500) {
            if (loads[best].control == GridLoadControl::EvuBlock) {
                requestEvu(s, false);
                lastShedAt = now;
            } else if (sendCommand(best, s, true)) lastShedAt = now;
        }
    }
}

#else
const GridLoadConfig *gridLoadConfigs() { return nullptr; }
bool gridLoadsInit() { return false; }
void gridLoadsEvaluate() {}
bool gridLoadsCommandCurrent(const char *, const char *) { return false; }
bool gridLoadsNextEvuCommand(char *, size_t, char *, size_t, unsigned &, uint32_t &) { return false; }
void gridLoadsEvuPublished(unsigned, uint32_t, bool) {}
#endif
