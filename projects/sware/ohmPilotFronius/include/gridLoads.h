#pragma once
#include <stdint.h>
#include <stddef.h>

constexpr unsigned GRID_LOAD_COUNT = 4;

// EvuBlock requests an external inhibit; it does not switch the appliance's
// own controller or imply that the appliance was running.
enum class GridLoadControl : uint8_t { Switch, Adjustable, EvuBlock };

struct GridLoadConfig {
    char id[10];
    char name[40];
    uint32_t nominalW; // planning estimate; individual power telemetry is optional for EVU loads
    uint8_t priority; // 1 is shed first
    GridLoadControl control;
    uint32_t minBlockSeconds; // minimum time after broker accepts EVU block before release
    const char *runningOnTopic = nullptr;
    const char *runningOffTopic = nullptr;
    const char *blockOnTopic = nullptr;
    const char *blockOffTopic = nullptr;
};

enum class GridLoadEvuFeedback : uint8_t { Unknown, Released, Blocked };

// Published means accepted by the MQTT broker, not confirmed at the EVU input.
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

struct GridLoadsState {
    GridLoadRuntime loads[GRID_LOAD_COUNT];
};

const GridLoadConfig *gridLoadConfigs();
bool gridLoadsInit();
void gridLoadsEvaluate(); // called with application DATA lock held
bool gridLoadsCommandCurrent(const char *topic, const char *payload);
// Called only by the MQTT task; returns one current EVU command, if any.
bool gridLoadsNextEvuCommand(char *topic, size_t topicSize, char *payload,
                             size_t payloadSize, unsigned &index, uint32_t &revision);
void gridLoadsEvuPublished(unsigned index, uint32_t revision, bool blocked);
