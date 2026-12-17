#pragma once

#ifdef FEATURE_MQTT

#include "mqtt.h"
#include "gridLoads.h"
#include <PubSubClient.h>
#include <WiFi.h>
#include <atomic>
#include <freertos/queue.h>

// PubSubClient is owned by the clock task. Other tasks may only enqueue
// publications or register a receiver during startup.
/** @brief Verwaltet MQTT-Konfiguration, Empfänger und Versandqueue.
 * PubSubClient wird ausschließlich von der Clock-Task benutzt; andere Tasks
 * dürfen Nachrichten einreihen und Empfänger beim Start registrieren.
 */
class MqttService {
public:
    /** @brief Erstellt den Dienst mit dem WLAN-Transport. */
    MqttService();
    /** @brief Initialisiert Queue und PubSubClient-Rückruf. */
    bool init();
    /** @brief Führt einen Verbindungs- und Nachrichtenzyklus aus.
     * @return Wahr, wenn am Ende eine Verbindung besteht.
     * @pre Aufruf durch die Clock-Task.
     */
    bool tick();
    /** @brief Reiht eine Nachricht für ein Publish-Thema ein.
     * @param id Themenkennung.
     * @param payload Nullterminierter Inhalt.
     * @param instance Lastkennung für parametrisierte Themen.
     * @return Wahr bei Aufnahme in die Queue.
     */
    bool enqueue(MqttTopicId id, const char *payload, const char *instance);
    /** @brief Registriert Rückrufe und Abonnementpfade eines Empfängers.
     * @param topics Feld der Subscribe-Themen.
     * @param count Anzahl der Themen.
     * @param context An die Rückrufe übergebener Kontext.
     * @param onMessage Nachrichtenrückruf.
     * @param onConnection Verbindungsrückruf.
     * @return Wahr bei gültiger Registrierung innerhalb der Kapazität.
     */
    bool registerReceiver(const MqttTopicRef *topics, unsigned count, void *context,
                          MqttMessageHandler onMessage, MqttConnectionHandler onConnection);
    /** @brief Liefert die zuletzt übernommene Setup-Revision. */
    uint32_t appliedRevision() const { return applied_.load(); }
    /** @brief Liefert die gespeicherte Zahl erfolgreicher MQTT-Verbindungen. */
    uint32_t connectionCount() const;

private:
    /** @brief Queue-Eintrag mit formatiertem Pfad und Einreihzeit. */
    struct Message {
        MqttTopicId id;
        char topic[64];
        char instance[16];
        char payload[384];
        uint32_t queuedAt;
    };
    /** @brief Rückrufe und Abonnementpfade eines registrierten Empfängers. */
    struct Receiver {
        // Grid loads can contribute two status topics each; energy has five.
        static constexpr unsigned MAX_TOPICS = GRID_LOAD_COUNT * 2 > 5 ? GRID_LOAD_COUNT * 2 : 5;
        MqttTopicRef topics[MAX_TOPICS]{};
        char paths[MAX_TOPICS][64]{};
        unsigned topicCount = 0;
        void *context = nullptr;
        MqttMessageHandler onMessage = nullptr;
        MqttConnectionHandler onConnection = nullptr;
        bool subscribed = false; // clock task only
    };
    static constexpr unsigned MAX_RECEIVERS = 4;

    /** @brief Verteilt eine eingegangene Nachricht an passende Empfänger. */
    void onMessage(char *topic, uint8_t *payload, unsigned length);
    /** @brief Übernimmt neue Broker-Einstellungen und setzt bei Wechsel zurück. */
    bool applyConfiguration();
    /** @brief Versucht nach Ablauf der Wartezeit eine Broker-Verbindung. */
    bool connectIfDue();
    /** @brief Informiert Empfänger über einen Verbindungsverlust. */
    void notifyDisconnected(bool brokerChanged);
    /** @brief Abonniert noch fehlende Empfängerthemen. */
    void subscribeMissing();
    /** @brief Sendet den aktuellen EVU-Befehl direkt als Momentaufnahme. */
    void publishEvu();
    /** @brief Verarbeitet eine begrenzte Anzahl wartender Nachrichten. */
    void drainQueue(unsigned limit, bool skipHeatingOnConnect, bool nightRest);
    /** @brief Prüft und versendet einen Queue-Eintrag. */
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

/** @brief Liefert die einzige MQTT-Dienstinstanz.
 * @return Referenz auf den globalen Dienst.
 */
MqttService &mqttService();

#endif
