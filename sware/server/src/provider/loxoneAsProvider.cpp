#ifdef LOXONE_API

#include "loxoneAsProvider.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "debugConsole.h"
#ifdef FEATURE_MQTT
#include "mqtt.h"
#include "mqttActivity.h"
#endif

namespace {
    /** @brief Ordnet ein MQTT-Thema einem Feld des Energiezustands zu. */
    struct TopicField {
        MqttTopicId topic;
        double ENERGY_STATE::* field;
    };

    constexpr TopicField topics[] = {
        { MqttTopicId::FroniusGridW, &ENERGY_STATE::p_grid },
        { MqttTopicId::FroniusLoadW, &ENERGY_STATE::p_load },
        { MqttTopicId::FroniusPvW, &ENERGY_STATE::p_pv },
        { MqttTopicId::FroniusBatteryW, &ENERGY_STATE::p_akku },
        { MqttTopicId::FroniusSoc, &ENERGY_STATE::soc },
    };
    /** @brief Liest eine endliche Dezimalzahl aus einer MQTT-Payload.
     * @param payload Empfangene Bytes ohne erforderlichen Nullabschluss.
     * @param length Anzahl der Bytes.
     * @param[out] number Gelesene Zahl bei Erfolg.
     * @return Wahr bei vollständig gültiger Zahl.
     */
    bool parseNumber(const uint8_t* payload, unsigned length, double& number)
    {
        if (!payload || !length || length >= 48) return false;
        char text[48];
        memcpy(text, payload, length);
        text[length] = '\0';
        char* end = nullptr;
        errno = 0;
        const double parsed = std::strtod(text, &end);
        if (end == text || errno == ERANGE || !std::isfinite(parsed)) return false;
        while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
        if (*end != '\0') return false;
        number = parsed;
        return true;
    }
} // namespace

bool LoxoneAsProvider::init(Setup& setupData, WEBSOCK_DATA& webSockData)
{
    (void)webSockData;
#ifdef FEATURE_MQTT
    if (!setupData.mqttEnabled || !setupData.mqttSetup.mqttHost[0] || !setupData.mqttPort) {
        LOG_ERROR(TAG_LOXONE, "Loxone: MQTT broker is not configured/enabled");
        return false;
    }
    valuesMutex_ = xSemaphoreCreateMutex();
    if (!valuesMutex_) return false;
    static const MqttTopicRef topicNames[] = {
        {MqttTopicId::FroniusGridW}, {MqttTopicId::FroniusLoadW},
        {MqttTopicId::FroniusPvW}, {MqttTopicId::FroniusBatteryW},
        {MqttTopicId::FroniusSoc}
    };
    if (!mqtt_register_receiver(topicNames, sizeof(topicNames) / sizeof(topicNames[0]),
                                this, mqttMessage, mqttConnection)) {
        vSemaphoreDelete(valuesMutex_);
        valuesMutex_ = nullptr;
        LOG_ERROR(TAG_LOXONE, "Loxone: could not register MQTT receiver");
        return false;
    }
    return true;
#else
    (void)setupData;
    LOG_ERROR(TAG_LOXONE, "Loxone: FEATURE_MQTT is required");
    return false;
#endif
}

bool LoxoneAsProvider::read(WEBSOCK_DATA& webSockData)
{
    LOG_INFO(TAG_LOXONE, "Loxone: read BEGIN");
    if (!connected_.load() || !valuesMutex_) return false;
    ENERGY_STATE sample{};
    uint8_t receivedMask = 0;
    uint32_t revision = 0;
    if (xSemaphoreTake(valuesMutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
        LOG_ERROR(TAG_LOXONE, "Loxone: read - no mutex available");
        return false;

    }
    // Topics arrive independently. Unseen fields stay at zero; received
    // fields keep their last value until that topic is updated again.
    receivedMask = receivedMask_;
    if (receivedMask) sample = values_;
    revision = receivedRevision_.load();
    xSemaphoreGive(valuesMutex_);
    if (!receivedMask || !connected_.load()) {
        LOG_ERROR(TAG_LOXONE, "Loxone: read - no data available (mask=%02X, connected=%d)", receivedMask, connected_.load());
        return false;
    }

    bool success = publishSample(webSockData, sample);
    if (success) publishedRevision_.store(revision);
    LOG_INFO(TAG_LOXONE,
             "Loxone: read END success=%d mask=%02X grid=%.3f load=%.3f pv=%.3f batt=%.3f soc=%.3f",
             success, receivedMask, sample.p_grid, sample.p_load, sample.p_pv,
             sample.p_akku, sample.soc);
    return success;
}

bool LoxoneAsProvider::freshSnapshot(ENERGY_STATE &sample, uint8_t &freshMask, uint32_t maxAgeMs)
{
    sample = {};
    freshMask = 0;
    if (!connected_.load() || !valuesMutex_) return false;
    if (xSemaphoreTake(valuesMutex_, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    const uint32_t now = millis();
    sample = values_;
    for (unsigned i = 0; i < sizeof(receivedAt_) / sizeof(receivedAt_[0]); ++i)
        if ((receivedMask_ & (1U << i)) && uint32_t(now - receivedAt_[i]) <= maxAgeMs)
            freshMask |= 1U << i;
    xSemaphoreGive(valuesMutex_);
    return connected_.load();
}

void LoxoneAsProvider::receive(MqttTopicId topic, const uint8_t* payload, unsigned length)
{
    const char *path = mqttTopicPath(topic);
    double value;
    if (!parseNumber(payload, length, value)) {
        LOG_WARNING(TAG_LOXONE, "Loxone: invalid MQTT value on %s", path ? path : "?");
        return;
    }
    for (unsigned i = 0; i < sizeof(topics) / sizeof(topics[0]); ++i) {
        if (topic != topics[i].topic) continue;
        if (topics[i].field == &ENERGY_STATE::soc && (value < 0 || value > 100)) {
            LOG_WARNING(TAG_LOXONE, "Loxone: SOC out of range");
            return;
        }
        if (xSemaphoreTake(valuesMutex_, portMAX_DELAY) == pdTRUE) {
            values_.*(topics[i].field) = value;
            receivedMask_ |= 1U << i;
            receivedAt_[i] = millis();
            receivedRevision_.fetch_add(1);
            const uint8_t mask = receivedMask_;
            xSemaphoreGive(valuesMutex_);
            LOG_INFO(TAG_LOXONE, "Loxone: received %s = %.3f (mask=%02X)",
                     path, value, mask);
#ifdef FEATURE_MQTT
            char valueText[33];
            snprintf(valueText, sizeof(valueText), "%.3f", value);
            mqttActivity_record(true, path, valueText);
#endif
        }
        return;
    }
    LOG_WARNING(TAG_LOXONE, "Loxone: unexpected MQTT topic %s", path ? path : "?");
}
 
void LoxoneAsProvider::mqttMessage(void* context, MqttTopicRef topic,
                                   const uint8_t* payload, unsigned length)
{
    static_cast<LoxoneAsProvider*>(context)->receive(topic.id, payload, length);
}

void LoxoneAsProvider::mqttConnection(void* context, bool connected, bool brokerChanged)
{
    auto* self = static_cast<LoxoneAsProvider*>(context);
    self->connected_.store(connected);
    if (brokerChanged && self->valuesMutex_ &&
        xSemaphoreTake(self->valuesMutex_, portMAX_DELAY) == pdTRUE) {
        self->values_ = {};
        self->receivedMask_ = 0;
        memset(self->receivedAt_, 0, sizeof(self->receivedAt_));
        self->publishedRevision_.store(self->receivedRevision_.load());
        xSemaphoreGive(self->valuesMutex_);
    }
    if (connected)
        LOG_INFO(TAG_LOXONE, "Loxone: subscribed to energy topics");
}

#endif // LOXONE_API
