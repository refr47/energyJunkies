#pragma once
#include <Arduino.h>
#include "defines.h"        // LOG_* macros, TAG_*, enum ControlMode
#include "phaseController.h"

// =============================================================================
// ThermalController — Temperature resolution \& control mode evaluation
//
// Encapsulates:
//   - Dual-sensor temperature resolution (fallback on sensor failure)
//   - Control mode evaluation (Legionella, OFF, MIN_TEMP, AUTO)
//   - Legionella cycle state management
//
// Stateless helpers + mutable Legionella state (passed by ref)
// =============================================================================
/** @brief Wertet Temperaturfühler, Schutzgrenzen und den Heizmodus aus. */
class ThermalController
{
public:
    /** @brief Ermittelt die Temperatur aus den verfügbaren Sensoren.
     * @param sensor1 Temperatur des ersten Sensors in Grad Celsius; negativ bei Fehler.
     * @param sensor2 Temperatur des zweiten Sensors in Grad Celsius; negativ bei Fehler.
     * @param tempMaxAllowed Derzeit ungenutzte konfigurierte Obergrenze.
     * @param tempMin Derzeit ungenutzte konfigurierte Untergrenze.
     * @return Mittelwert beider gültigen Sensoren, Einzelwert oder -1 bei Doppelfehler.
     */
    static int resolveInputTemp(int sensor1, int sensor2,
                                int tempMaxAllowed, int tempMin);

    /** @brief Bestimmt den Heizmodus und aktualisiert den Legionellenzyklus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param effectiveMax Wirksame obere Temperaturgrenze in Grad Celsius.
     * @param tempMin Untere Temperaturgrenze in Grad Celsius.
     * @param legionellenMaxTemp Zieltemperatur des Legionellenzyklus in Grad Celsius.
     * @param legionellenDelta Wiederholintervall in Stunden; 0 deaktiviert den Zyklus.
     * @param nowMS Aktueller Zeitstempel in Millisekunden.
     * @param[in,out] legionellaCycleActive Status des laufenden Zyklus.
     * @param[in,out] lastLegionellaMs Zeitstempel des letzten Zyklus in Millisekunden.
     * @param[out] mode Gewählter ControlMode.
     * @param[out] doML Wahr im Automatikmodus.
     */
    static void evaluateMode(
        int temp, int effectiveMax, int tempMin,
        int legionellenMaxTemp, unsigned long legionellenDelta,
        unsigned long nowMS,
        // Mutable legionella state (passed by ref)
        bool &legionellaCycleActive, unsigned long &lastLegionellaMs,
        // Output
        ControlMode &mode, bool &doML);

    /** @brief Prüft Sensorfehler und absolute Sicherheitsgrenze.
     * @param sensor1 Temperatur des ersten Sensors in Grad Celsius.
     * @param sensor2 Temperatur des zweiten Sensors in Grad Celsius.
     * @return Wahr bei Doppelfehler oder Übertemperatur eines Sensors.
     */
    static bool mustStopHeating(int sensor1, int sensor2);

    /** @brief Prüft, ob die wirksame Obergrenze erreicht ist.
     * @param temp Aktuelle Temperatur in Grad Celsius; negativ bei Sensorfehler.
     * @param effectiveMax Wirksame obere Temperaturgrenze in Grad Celsius.
     * @return Wahr bei Sensorfehler oder erreichter Obergrenze.
     */
    static bool isTempAboveMax(int temp, int effectiveMax);
    /** @brief Prüft, ob die untere Temperaturgrenze unterschritten ist.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param tempMin Untere Temperaturgrenze in Grad Celsius.
     * @return Wahr bei gültigem Messwert unter der Grenze.
     */
    static bool isTempBelowMin(int temp, int tempMin);
};
