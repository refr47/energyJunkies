#pragma once
#include <Arduino.h>
#include "defines.h"

// =============================================================================
// LogCommitter — LogEntry creation, filling \& log-buffer write
//
// Encapsulates the 9× repeated boilerplate in PinManager::update():
//   1. create LogEntry struct
//   2. fill fields (ts, state, power, pwm, temp)
//   3. write into RingBuffer via utils_logWrite()
//
// Pure utilities — no PinManager state required.
// pidLockWrite() (WebSocket push) stays in PinManager because it reads
// PinManager's own members (phaseCtrl, weather, tinyNN).
// =============================================================================
/** @brief Erstellt und schreibt LogEntry-Einträge in den Ringpuffer. */
class LogCommitter
{
public:
    /** @brief Belegt die Felder eines Logeintrags.
     * @param[out] le Zu befüllender Eintrag.
     * @param now Zeitstempel in Millisekunden.
     * @param state Betriebszustand.
     * @param power Heizleistung in W.
     * @param pwm PWM-Wert von 0 bis 255.
     * @param temp Temperatur in Grad Celsius.
     */
    static void fillEntry(LogEntry &le, unsigned long now,
                         uint8_t state, int power, uint8_t pwm, int temp);

    /** @brief Schreibt einen Eintrag in den Log-Ringpuffer.
     * @param le Zu schreibender Eintrag.
     * @param[in,out] webSockData Enthält den Log-Ringpuffer.
     */
    static void writeToLog(const LogEntry &le, WEBSOCK_DATA &webSockData);

    /** @brief Erstellt und schreibt einen vollständigen Logeintrag.
     * @param now Zeitstempel in Millisekunden.
     * @param state Betriebszustand.
     * @param power Heizleistung in W.
     * @param pwm PWM-Wert von 0 bis 255.
     * @param temp Temperatur in Grad Celsius.
     * @param[in,out] webSockData Enthält den Log-Ringpuffer.
     */
    static void commit(unsigned long now, uint8_t state, int power,
                      uint8_t pwm, int temp, WEBSOCK_DATA &webSockData);
};
