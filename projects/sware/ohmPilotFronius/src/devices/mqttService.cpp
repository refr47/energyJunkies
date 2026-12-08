#include "mqttService.h"

#ifdef FEATURE_MQTT
#include "app_state.h"
#include "debugConsole.h"
#include "gridLoads.h"
#include "hotUpdate.h"
#include "mqttActivity.h"
#ifdef LOXONE_API
#include "heatingPublisher.h"
#endif
#include <cstring>

namespace {
portMUX_TYPE connectionCountMux = portMUX_INITIALIZER_UNLOCKED;
RTC_DATA_ATTR uint32_t connectionCountMagic = 0;
RTC_DATA_ATTR uint32_t connectionCountValue = 0;
constexpr uint32_t MQTT_CONNECTION_COUNT_MAGIC = 0x4D515454;
}

MqttService::MqttService() : client_(transport_) {}

MqttService &mqttService()
{
    static MqttService service;
    return service;
}

uint32_t MqttService::connectionCount() const
{
    portENTER_CRITICAL(&connectionCountMux);
    if (connectionCountMagic != MQTT_CONNECTION_COUNT_MAGIC) {
        connectionCountValue = 0;
        connectionCountMagic = MQTT_CONNECTION_COUNT_MAGIC;
    }
    const uint32_t count = connectionCountValue;
    portEXIT_CRITICAL(&connectionCountMux);
    return count;
}

bool MqttService::init()
{
    if (!messages_) messages_ = xQueueCreate(16, sizeof(Message));
    client_.setSocketTimeout(2);
    client_.setCallback([this](char *topic, uint8_t *payload, unsigned length) {
        onMessage(topic, payload, length);
    });
    return false; // tick() establishes the connection in the clock task.
}

bool MqttService::registerReceiver(const char *const *topics, unsigned count, void *context,
                                   MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    const unsigned index = receiverCount_.load(std::memory_order_relaxed);
    if (!topics || !count || !context || !onMessage || !onConnection || index >= MAX_RECEIVERS)
        return false;
    auto &receiver = receivers_[index];
    receiver.topics = topics;
    receiver.topicCount = count;
    receiver.context = context;
    receiver.onMessage = onMessage;
    receiver.onConnection = onConnection;
    receiverCount_.store(index + 1, std::memory_order_release);
    return true;
}

void MqttService::onMessage(char *topic, uint8_t *payload, unsigned length)
{
    LOG_INFO(TAG_MQTT, "MQTT received topic=%s payload=%.*s length=%u",
             topic, static_cast<int>(length < 48 ? length : 48),
             reinterpret_cast<const char *>(payload), length);
    const unsigned count = receiverCount_.load(std::memory_order_acquire);
    for (unsigned r = 0; r < count; ++r) {
        const auto &receiver = receivers_[r];
        for (unsigned i = 0; i < receiver.topicCount; ++i) {
            if (!strcmp(topic, receiver.topics[i])) {
                receiver.onMessage(receiver.context, topic, payload, length);
                break;
            }
        }
    }
}

void MqttService::notifyDisconnected(bool brokerChanged)
{
    const unsigned count = receiverCount_.load(std::memory_order_acquire);
    for (unsigned i = 0; i < count; ++i) {
        auto &receiver = receivers_[i];
        if (brokerChanged || receiver.subscribed)
            receiver.onConnection(receiver.context, false, brokerChanged);
        receiver.subscribed = false;
    }
}

bool MqttService::applyConfiguration()
{
    MQTT_SETUP next;
    bool nextEnabled;
    unsigned short nextPort;
    uint32_t revision;
    if (!appLockConfig(50)) return false;
    next = g_app.webSockData.setupData.mqttSetup;
    nextEnabled = g_app.webSockData.setupData.mqttEnabled;
    nextPort = g_app.webSockData.setupData.mqttPort;
    revision = setupAppliedRevision();
    appUnlockConfig();

    if (nextEnabled != enabled_ || nextPort != port_ || memcmp(&next, &config_, sizeof(next))) {
        client_.disconnect();
        notifyDisconnected(true);
        mqttActivity_clear();
        config_ = next;
        enabled_ = nextEnabled;
        port_ = nextPort;
        attempted_ = false;
        lastFailureState_ = 127;
        if (messages_) xQueueReset(messages_);
        if (enabled_) client_.setServer(config_.mqttHost, port_);
    }
    applied_.store(revision);
    return true;
}

bool MqttService::connectIfDue()
{
    const uint32_t now = millis();
    if (client_.connected() || (attempted_ && uint32_t(now - lastAttempt_) < 5000)) return false;
    attempted_ = true;
    lastAttempt_ = now;
    const bool connected = client_.connect("Energy-Harvester",
                                            config_.mqttUser[0] ? config_.mqttUser : nullptr,
                                            config_.mqttPass);
    if (connected) {
        portENTER_CRITICAL(&connectionCountMux);
        if (connectionCountMagic != MQTT_CONNECTION_COUNT_MAGIC) {
            connectionCountValue = 0;
            connectionCountMagic = MQTT_CONNECTION_COUNT_MAGIC;
        }
        ++connectionCountValue;
        portEXIT_CRITICAL(&connectionCountMux);
        lastFailureState_ = 127;
        LOG_INFO(TAG_MQTT, "MQTT connected: host=%s port=%u user=%s (password hidden)",
                 config_.mqttHost, port_, config_.mqttUser[0] ? config_.mqttUser : "-");
#ifdef LOXONE_API
        heatingSnapshotPending_ = true;
#endif
    } else {
        const int state = client_.state();
        if (state != lastFailureState_ || uint32_t(now - lastFailureLog_) >= 60000) {
            LOG_ERROR(TAG_MQTT, "MQTT connection failed: host=%s port=%u user=%s state=%d",
                      config_.mqttHost, port_, config_.mqttUser[0] ? config_.mqttUser : "-", state);
            lastFailureLog_ = now;
            lastFailureState_ = state;
        }
    }
    return connected;
}

void MqttService::subscribeMissing()
{
    const unsigned count = receiverCount_.load(std::memory_order_acquire);
    for (unsigned r = 0; r < count; ++r) {
        auto &receiver = receivers_[r];
        if (receiver.subscribed) continue;
        bool subscribed = true;
        for (unsigned i = 0; i < receiver.topicCount; ++i) {
            if (!client_.subscribe(receiver.topics[i])) {
                LOG_ERROR(TAG_MQTT, "MQTT subscribe failed: %s", receiver.topics[i]);
                subscribed = false;
            } else LOG_INFO(TAG_MQTT, "MQTT subscribed: %s", receiver.topics[i]);
        }
        if (subscribed) {
            receiver.subscribed = true;
            receiver.onConnection(receiver.context, true, false);
        }
    }
}

void MqttService::publishEvu()
{
    // EVU commands are current snapshots, never queued for later replay.
    char topic[64];
    char payload[2];
    unsigned index = 0;
    uint32_t revision = 0;
    if (gridLoadsNextEvuCommand(topic, sizeof(topic), payload, sizeof(payload), index, revision) &&
        client_.publish(topic, payload, false)) {
        mqttActivity_record(false, topic, payload);
        gridLoadsEvuPublished(index, revision, payload[0] == '1');
    }
}

void MqttService::publishQueued(const Message &message, bool skipHeatingOnConnect, bool nightRest)
{
    if (!strncmp(message.topic, "energy/loads/", 13) &&
        (uint32_t(millis() - message.queuedAt) > 10000 ||
         !gridLoadsCommandCurrent(message.topic, message.payload))) return;
#ifdef LOXONE_API
    if (heatingPublisher_isTopic(message.topic) && (skipHeatingOnConnect || nightRest)) return;
#else
    (void)skipHeatingOnConnect;
    (void)nightRest;
#endif
    if (!client_.publish(message.topic, message.payload, message.retained)) return;
    mqttActivity_record(false, message.topic, message.payload);
}

void MqttService::drainQueue(unsigned limit, bool skipHeatingOnConnect, bool nightRest)
{
    Message message;
    for (unsigned i = 0; messages_ && i < limit &&
                         xQueueReceive(messages_, &message, 0) == pdTRUE; ++i)
        publishQueued(message, skipHeatingOnConnect, nightRest);
}

bool MqttService::tick()
{
    if (!applyConfiguration()) return client_.connected();
    if (!enabled_ || WiFi.status() != WL_CONNECTED) {
        notifyDisconnected(false);
        return false;
    }
    const bool justConnected = connectIfDue();
    if (!client_.connected()) {
        notifyDisconnected(false);
        return false;
    }
    subscribeMissing();
    client_.loop();
    if (!client_.connected()) {
        notifyDisconnected(false);
        return false;
    }

    publishEvu();
#ifdef LOXONE_API
    const bool nightRest = heatingPublisher_isNightRest();
#else
    const bool nightRest = false;
#endif
    drainQueue(16, justConnected, nightRest);
#ifdef LOXONE_API
    if (heatingSnapshotPending_) {
        heatingSnapshotPending_ = !heatingPublisher_resendSnapshot();
        drainQueue(2, false, nightRest);
    }
#endif
    return client_.connected();
}

bool MqttService::enqueue(const char *topic, const char *payload, bool retained)
{
    if (!messages_ || !topic || !payload) return false;
    Message message{};
    strlcpy(message.topic, topic, sizeof(message.topic));
    strlcpy(message.payload, payload, sizeof(message.payload));
    message.retained = retained;
    message.queuedAt = millis();
    return xQueueSend(messages_, &message, 0) == pdTRUE;
}
#endif
