#ifndef PHASECONTROLLER_H
#define PHASECONTROLLER_H

#include <Arduino.h>

#include "defines.h"
//#include "dataTypes.hpp"



class PinManager;





const double OUTPUT_MAX = 255.0;

// =============================================================================
// PhaseController — relay/PWM hardware steering + logging interface
//
// Encapsulates:
//   - Relay toggling with hysteresis + min-dwell (toggleRelay helper)
//   - Power clamping + deadband check
//   - PWM proportional remainder for active phase power
//   - currentPhase/currentPWM state (read by pidLockWrite → WebSocket)
//   - heaterPower() — total draw calculation
//
// Designed to be testable without hardware: all GPIO calls are direct but
// the logic is self-contained and independent of temperature / battery / PV.
// =============================================================================
/** @brief Steuert die zwei Relaisphasen und die PWM-Phase des Heizstabs.
 *
 * Relaiswechsel unterliegen einer Mindestverweildauer; apply() berücksichtigt
 * außerdem Hysterese und eine Totzone um die angeforderte Leistung.
 */
class PhaseController
{
    friend class PinManager;

public:
    /** @brief Erstellt die Steuerung mit noch nicht zugeordneten Pins. */
    PhaseController();
    /** @brief Gibt die Steuerung frei. */
    ~PhaseController();

    /** @brief Ordnet die GPIO-Pins zu und konfiguriert sie als Ausgänge.
     * @param l1 Pin des ersten Relais.
     * @param l2 Pin des zweiten Relais.
     * @param pwm Pin des PWM-Ausgangs.
     */
    void initPins(int l1, int l2, int pwm);
    /** @brief Setzt die Nennleistung einer Phase.
     * @param w Phasenleistung in W.
     */
    void setOnePhase(int w) { onePhase = w; }

    /** @brief Setzt eine Zielheizleistung über Relais und PWM um.
     * @param targetPower Angeforderte Heizleistung in W.
     * @param[in,out] logEntry Erhält Zustand, Zielwert und PWM-Wert.
     */
    void apply(int targetPower, LogEntry& logEntry);

    /** @brief Liefert die konfigurierte Leistung einer Phase in W. */
    int  getOnePhase()    const { return onePhase; }
    /** @brief Liefert die Zahl der momentan eingeschalteten Relaisphasen. */
    int  getActivePhases() const { return currentPhases; }
    /** @brief Liefert den letzten PWM-Wert von 0 bis 255. */
    int  getPwm()         const { return currentPWM; }
    /** @brief Berechnet die momentan ausgegebene Heizleistung in W. */
    int  getHeaterPower() const;

    /** @brief Schaltet beide Relais und die PWM-Phase unmittelbar ein. */
    void allOn();
    /** @brief Schaltet beide Relais und die PWM-Phase unmittelbar aus. */
    void allOff();
    /** @brief Testet PWM und Relais nacheinander mit kurzen Impulsen.
     * @param testDurationMs Gesamtdauer des Pin-Tests in Millisekunden.
     */
    void testPins(int testDurationMs = 3000);

private:
    // ── Relay state ──────────────────────────────────────────────────────
    int  pinL1 = -1, pinL2 = -1, pwmPin = -1;
    int  currentPhases = 0;
    int  currentPWM = 0;

    // ── Timing ────────────────────────────────────────────────────────────
    unsigned long lastSwitchL1 = 0;
    unsigned long lastSwitchL2 = 0;
    unsigned long lastSwitchPwm = 0;
    int           lastTargetPower = 0;

    // ── Config (set once, never changed) ──────────────────────────────────
    int    onePhase;
    const unsigned long MIN_SWITCH_L1 = 10000; // 10s Hysterese Relay 1
    const unsigned long MIN_SWITCH_L2 = 10000; // 10s Hysterese Relay 2
    const unsigned long MIN_SWITCH_PWM = 2000;  // 2s PWM

    /** @brief Liest, ob ein gültiger GPIO-Pin auf HIGH steht.
     * @param pin GPIO-Pinnummer.
     * @return Wahr bei gültigem Pin mit HIGH-Pegel.
     */
    bool isPinHigh(int pin);
    /** @brief Schaltet ein Relais unter Berücksichtigung der Mindestverweildauer.
     * @param pin GPIO-Pinnummer.
     * @param wantOn Einschalten angefordert.
     * @param keepOn Bestehenden Einschaltzustand in der Hysterese halten.
     * @param[in,out] lastSwitch Zeit des letzten Wechsels in Millisekunden.
     * @param minSwitch Mindestabstand zwischen Wechseln in Millisekunden.
     * @param now Aktueller Zeitstempel in Millisekunden.
     * @return Tatsächlicher Einschaltzustand nach der Prüfung.
     */
    bool toggleRelay(int pin, bool wantOn, bool keepOn,
        unsigned long& lastSwitch, unsigned long minSwitch,
        unsigned long now);
};

#endif // PHASECONTROLLER_H
