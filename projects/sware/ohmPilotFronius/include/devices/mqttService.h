#pragma once

#ifdef FEATURE_MQTT

#include "mqtt.h"
#include <PubSubClient.h>
#include <WiFi.h>
#include <atomic>
#include <freertos/queue.h>

// PubSubClient is owned by the clock task. Other tasks may only enqueue
// publications or register a receiver during startup.
class MqttService {
public:
    MqttService();
    bool init();
    bool tick();
    bool enqueue(const char *topic, const char *payload, bool retained);
    bool registerReceiver(const char *const *topics, unsigned count, void *context,
                          MqttMessageHandler onMessage, MqttConnectionHandler onConnection);
    uint32_t appliedRevision() const { return applied_.load(); }
    uint32_t connectionCount() const;

private:
    struct Message {
        char topic[64];
        char payload[192];
        bool retained;
        uint32_t queuedAt;
    };
    struct Receiver {
        const char *const *topics = nullptr;
        unsigned topicCount = 0;
        void *context = nullptr;
        MqttMessageHandler onMessage = nullptr;
        MqttConnectionHandler onConnection = nullptr;
        bool subscribed = false; // clock task only
    };
    static constexpr unsigned MAX_RECEIVERS = 4;

    void onMessage(char *topic, uint8_t *payload, unsigned length);
    bool applyConfiguration();
    bool connectIfDue();
    void notifyDisconnected(bool brokerChanged);
    void subscribeMissing();
    void publishEvu();
    void drainQueue(unsigned limit, bool skipHeatingOnConnect, bool nightRest);
    void publishQueued(const Message &message, bool skipHeatingOnConnect, bool nightRest);

    QueueHandle_t messages_ = nullptr;
    WiFiClient transport_;
    PubSubClient client_;
    MQTT_SETUP config_{};
    bool enabled_ = false;
    unsigned short port_ = 0;
    uint32_t lastAttempt_ = 0;
    bool attempted_ = false;
    int lastFailureState_ = 127;
    uint32_t lastFailureLog_ = 0;
    Receiver receivers_[MAX_RECEIVERS];
    std::atomic<unsigned> receiverCount_{0};
    std::atomic<uint32_t> applied_{0};
#ifdef LOXONE_API
    bool heatingSnapshotPending_ = false;
#endif
};

MqttService &mqttService();

#endif
