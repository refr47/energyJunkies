#pragma once
#ifdef FEATURE_MQTT

#include "defines.h"
#include "mqttTopics.h"

/** @brief Initialisiert Queue und Rückruf für den MQTT-Dienst.
 * @return Derzeit immer falsch; die Verbindung entsteht später in mqtt_loop().
 */
bool mqtt_init();

/** @brief Reiht PWM-Wert und verfügbare Leistung zur Veröffentlichung ein.
 * @param pwm PWM-Wert des Heizstabs.
 * @param availableWatt Verfügbare Heizleistung in W.
 */
void mqtt_publish_en(int pwm, double availableWatt);
// void mqtt_publish_available_energy_with_akku(double availableWatt,double akku);

/** @brief Veröffentlicht Temperaturalarme beider Sensoren.
 * @param tempS1 Wert von Sensor 1 in Grad Celsius.
 * @param tempS2 Wert von Sensor 2 in Grad Celsius.
 */
void mqtt_publish_alarm_temp(int tempS1, int tempS2);
/** @brief Reiht eine Modbus-Wiederverbindungsdiagnose ein.
 * @param ip IP-Adresse des Modbus-Gegenübers.
 */
void mqtt_publish_modbus_reconnect(const char *ip);
/** @brief Reiht einen ungültigen Modbus-Erzeugungswert ein.
 * @param readVal Gelesener Wert.
 */
void mqtt_publish_modbus_wrong_production_val(double readVal);
// void mqtt_publish_modbus_current_state(MB_CONTAINER &modb);

/** @brief Bearbeitet Konfiguration, Verbindung, Empfang und Versand.
 * @return Wahr, wenn am Ende des Aufrufs eine MQTT-Verbindung besteht.
 * @note Nur von der MQTT-besitzenden Clock-Task aufzurufen.
 */
bool mqtt_loop();
/** @brief Liefert die zuletzt vom MQTT-Dienst übernommene Setup-Revision. */
uint32_t mqtt_appliedRevision();
/** @brief Liefert die über Neustarts gezählte Anzahl erfolgreicher Verbindungen. */
uint32_t mqtt_connectionCount();
/** @brief Reiht eine Veröffentlichung anhand der zentralen Themenkennung ein.
 * @param id Themenkennung eines Publish-Themas.
 * @param payload Nullterminierter Nachrichteninhalt.
 * @param instance Lastkennung für parametrisierte Lastthemen.
 * @return Wahr, wenn die Nachricht in die Queue aufgenommen wurde.
 */
bool mqtt_publish(MqttTopicId id, const char *payload, const char *instance = nullptr);
/** @brief Rückruf für empfangene MQTT-Nachrichten. */
using MqttMessageHandler = void (*)(void *context, MqttTopicRef topic,
                                    const uint8_t *payload, unsigned length);
/** @brief Rückruf für Verbindungs- und Brokerwechsel. */
using MqttConnectionHandler = void (*)(void *context, bool connected, bool brokerChanged);
/** @brief Registriert einen Empfänger für eingehende Energiethemen.
 * @param topics Feld der zu abonnierenden Themen.
 * @param count Zahl der Themen.
 * @param context An die Rückrufe weitergereichter Kontext.
 * @param onMessage Nachrichtenrückruf.
 * @param onConnection Verbindungsrückruf.
 * @return Wahr bei erfolgreicher einmaliger Registrierung.
 */
bool mqtt_register_receiver(const MqttTopicRef *topics, unsigned count, void *context,
                            MqttMessageHandler onMessage, MqttConnectionHandler onConnection);
/** @brief Registriert einen Empfänger für externe Lastthemen.
 * @param topics Feld der zu abonnierenden Themen.
 * @param count Zahl der Themen.
 * @param context An die Rückrufe weitergereichter Kontext.
 * @param onMessage Nachrichtenrückruf.
 * @param onConnection Verbindungsrückruf.
 * @return Wahr bei erfolgreicher einmaliger Registrierung.
 */
bool mqtt_register_load_receiver(const MqttTopicRef *topics, unsigned count, void *context,
                                 MqttMessageHandler onMessage, MqttConnectionHandler onConnection);
#endif
/** @brief Reiht eine Logmeldung unter dem zum Token passenden MQTT-Thema ein.
 * @param token Logstufe: W, E, D oder ein anderer Wert für Info.
 * @param logM Nullterminierter Meldungstext.
 * @note Ohne FEATURE_MQTT bleibt der Aufruf wirkungslos.
 */
void mqtt_publish_log(char token, const char *logM);
