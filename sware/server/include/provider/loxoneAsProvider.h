#pragma once

#include "energySource.h"
#include "mqttTopics.h"
#include <atomic>
#include <freertos/semphr.h>

// Loxone supplies Fronius-compatible measurements through MQTT. The MQTT task
// owns its client; the Energy task only reads a protected copy of the values.
/** @brief Liest Fronius-kompatible Energiewerte aus Loxone-MQTT-Themen.
 * MQTT-Rückrufe schreiben geschützte Werte; die Energy-Task liest eine Kopie.
 */
class LoxoneAsProvider : public EnergySource
{
public:
    /** @brief Registriert MQTT-Themen und initialisiert den Messwertschutz.
     * @param setupData Broker-Einstellungen.
     * @param webSockData Gemeinsamer Zustand; derzeit ungenutzt.
     * @return Wahr bei erfolgreicher Initialisierung.
     */
    bool init(Setup &setupData, WEBSOCK_DATA &webSockData) override;
    /** @brief Übernimmt zuletzt empfangene MQTT-Werte in den Energiezustand.
     * @param[in,out] webSockData Ziel für die veröffentlichte Messprobe.
     * @return Wahr, wenn verbundene und verwertbare Messwerte vorliegen.
     */
    bool read(WEBSOCK_DATA &webSockData) override;
    /** @brief Prüft, ob seit dem letzten Lesen ein Wert empfangen wurde. */
    bool hasPendingSample() const { return receivedRevision_.load() != publishedRevision_.load(); }
    // Returns a copy of MQTT fields and a bit mask of values received within maxAgeMs.
    bool freshSnapshot(ENERGY_STATE &sample, uint8_t &freshMask, uint32_t maxAgeMs);

    /** @brief Liefert den Providernamen "loxone". */
    const char *name() const override { return "loxone"; }
    /** @brief Liefert den EnergySourceType für Loxone. */
    EnergySourceType type() const override { return EnergySourceType::SOURCE_LOXONE; }
    /** @brief Meldet, dass Batteriewerte verfügbar sein können. */
    bool hasBattery() const override { return true; }

private:
    /** @brief Leitet eine MQTT-Nachricht an die Providerinstanz weiter. */
    static void mqttMessage(void *context, MqttTopicRef topic, const uint8_t *payload, unsigned length);
    /** @brief Aktualisiert die Verbindung und verwirft Werte bei Brokerwechsel. */
    static void mqttConnection(void *context, bool connected, bool brokerChanged);
    /** @brief Prüft und speichert einen numerischen MQTT-Messwert. */
    void receive(MqttTopicId topic, const uint8_t *payload, unsigned length);

    SemaphoreHandle_t valuesMutex_ = nullptr;
    ENERGY_STATE values_{};
    uint8_t receivedMask_ = 0;
    uint32_t receivedAt_[5]{};
    std::atomic<uint32_t> receivedRevision_{0};
    std::atomic<uint32_t> publishedRevision_{0};
    std::atomic<bool> connected_{false};
};
