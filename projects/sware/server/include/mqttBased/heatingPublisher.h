#pragma once

#if defined(FEATURE_MQTT) && defined(LOXONE_API)
/** @brief Meldet eine Änderung der Heizleistung an den MQTT-Publisher.
 * @param watts Aktuelle Heizleistung in W.
 * @pre Der Aufrufer hält die Anwendungssperre für DATA.
 */
void heatingPublisher_powerChanged(int watts);
/** @brief Meldet eine Temperaturänderung an den MQTT-Publisher.
 * @param degrees Aktuelle Temperatur in Grad Celsius.
 * @pre Der Aufrufer hält die Anwendungssperre für DATA.
 */
void heatingPublisher_temperatureChanged(int degrees);
/** @brief Prüft das konfigurierte Nachtzeitfenster.
 * @return Wahr während der Nachtruhe oder wenn die Datensperre nicht erhältlich ist.
 */
bool heatingPublisher_isNightRest();

/** @brief Reiht nach MQTT-Verbindungsaufbau den aktuellen Heizungszustand ein.
 * @return Wahr, wenn die Momentaufnahme vollständig behandelt wurde.
 * @note Wird von der MQTT-besitzenden Clock-Task aufgerufen.
 */
bool heatingPublisher_resendSnapshot();
#endif
