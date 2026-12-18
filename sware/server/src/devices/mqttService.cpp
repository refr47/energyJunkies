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
    if (!client_.setBufferSize(512))
        LOG_WARNING(TAG_MQTT, "MQTT packet buffer could not be enlarged");
    client_.setSocketTimeout(2);
    client_.setCallback([this](char *topic, uint8_t *payload, unsigned length) {
        onMessage(topic, payload, length);
    });
    return false; // tick() establishes the connection in the clock task.
}

bool MqttService::registerReceiver(const MqttTopicRef *topics, unsigned count, void *context,
                                   MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    const unsigned index = receiverCount_.load(std::memory_order_relaxed);
    if (!topics || !count || count > Receiver::MAX_TOPICS || !context || !onMessage ||
        !onConnection || index >= MAX_RECEIVERS)
        return false;
    auto &receiver = receivers_[index];
    for (unsigned i = 0; i < count; ++i) {
        const auto *spec = mqttTopicSpec(topics[i].id);
        if (!spec || spec->direction != MqttDirection::Subscribe ||
            !mqttTopicFormat(topics[i], receiver.paths[i], sizeof(receiver.paths[i]))) return false;
        receiver.topics[i] = topics[i];
    }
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
            if (!strcmp(topic, receiver.paths[i])) {
                receiver.onMessage(receiver.context, receiver.topics[i], payload, length);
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
            if (!client_.subscribe(receiver.paths[i])) {
                LOG_ERROR(TAG_MQTT, "MQTT subscribe failed: %s", receiver.paths[i]);
                subscribed = false;
            } else LOG_INFO(TAG_MQTT, "MQTT subscribed: %s", receiver.paths[i]);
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
    MqttTopicId id = MqttTopicId::None;
    char payload[2];
    unsigned index = 0;
    uint32_t revision = 0;
    if (gridLoadsNextEvuCommand(id, payload, sizeof(payload), index, revision)) {
        const auto *spec = mqttTopicSpec(id);
        const char *path = mqttTopicPath(id);
        if (!spec || spec->delivery != MqttDelivery::EvuSnapshot || !path ||
            !client_.publish(path, payload, spec->retained)) return;
        mqttActivity_record(false, path, payload);
        gridLoadsEvuPublished(index, revision, payload[0] == '1');
    }
}

void MqttService::publishQueued(const Message &message, bool skipHeatingOnConnect, bool nightRest)
{
    const auto *spec = mqttTopicSpec(message.id);
    if (!spec) return;
    if (spec->maxQueueAgeMs && uint32_t(millis() - message.queuedAt) > spec->maxQueueAgeMs) {
        if (message.id == MqttTopicId::FroniusTelemetry)
            LOG_WARNING(TAG_MQTT, "Fronius telemetry expired in MQTT queue");
        return;
    }
    if (spec->delivery == MqttDelivery::LoadCommand &&
        !gridLoadsCommandCurrent(message.id, message.instance, message.payload)) return;
#ifdef LOXONE_API
    if (spec->delivery == MqttDelivery::HeatingSnapshot &&
        (skipHeatingOnConnect || nightRest)) return;
#else
    (void)skipHeatingOnConnect;
    (void)nightRest;
#endif
    if (!client_.publish(message.topic, message.payload, spec->retained)) {
        if (message.id == MqttTopicId::FroniusTelemetry)
            LOG_WARNING(TAG_MQTT, "Fronius telemetry MQTT publish failed: %s", message.topic);
        return;
    }
    mqttActivity_record(false, message.topic, message.payload);
    if (message.id == MqttTopicId::FroniusTelemetry)
        LOG_INFO(TAG_MQTT, "Fronius telemetry sent: %s", message.topic);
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

bool MqttService::enqueue(MqttTopicId id, const char *payload, const char *instance)
{
    const auto *spec = mqttTopicSpec(id);
    if (!messages_ || !payload || !spec || spec->direction != MqttDirection::Publish ||
        spec->delivery == MqttDelivery::EvuSnapshot ||
        (instance && id != MqttTopicId::LoadSet)) return false;
    Message message{};
    message.id = id;
    if (!mqttTopicFormat({id, instance}, message.topic, sizeof(message.topic)) ||
        strlen(payload) >= sizeof(message.payload) ||
        (instance && strlen(instance) >= sizeof(message.instance))) return false;
    if (instance) strlcpy(message.instance, instance, sizeof(message.instance));
    strlcpy(message.payload, payload, sizeof(message.payload));
    message.queuedAt = millis();
    return xQueueSend(messages_, &message, 0) == pdTRUE;
}
#endif
