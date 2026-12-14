#pragma once
#include <Arduino.h>
#ifdef TINYNN_ENABLE
#include "TinyNN.h"
#endif

/** @brief Begrenzt die Wettervorheizung und lernt optional eine Temperaturkorrektur. */
class MlPredictor {
public:
#ifdef TINYNN_ENABLE
    /** @brief Verknüpft das optionale neuronale Netz.
     * @param nn Nicht besessener Zeiger auf das Netz; nullptr deaktiviert es.
     */
    void setTinyNN(TinyNN *nn) { m_tinyNN = nn; }
#endif
    /** @brief Berechnet einen begrenzten Temperaturbonus für eine gültige Prognose.
     * @param ruleBonus Regelbasierter Temperaturbonus in Grad Celsius.
     * @param forecastValid Gibt an, ob die Wetterprognose gültig ist.
     * @param temperature Aktuelle Speichertemperatur in Grad Celsius.
     * @param normalMax Normale Maximaltemperatur in Grad Celsius.
     * @param tempMin Minimale Solltemperatur in Grad Celsius.
     * @param pvRatio Verhältnis der prognostizierten PV-Leistung.
     * @param cloud Bewölkungswert der Prognose.
     * @param outside Außentemperatur in Grad Celsius.
     * @param now Aktueller Zeitstempel in Millisekunden.
     * @param[out] preheat Vorheizwert des Netzes; 0 ohne gültige Vorhersage.
     * @param[out] buffer Reservewert des Netzes; 0 ohne gültige Vorhersage.
     * @return Temperaturbonus in Grad Celsius; 0 bei ungültigen Eingaben.
     */
    int temperatureBonus(int ruleBonus, bool forecastValid, int temperature,
                         int normalMax, int tempMin, float pvRatio,
                         float cloud, float outside, unsigned long now,
                         float &preheat, float &buffer);
    /** @brief Begrenzt einen Leistungsabfall auf 312 W pro Aufruf.
     * @param targetPower Angeforderte Heizleistung in W.
     * @param lastSmoothedPower Vorherige geglättete Leistung in W.
     * @return Begrenzte, nichtnegative Heizleistung in W.
     */
    int clampRampDown(float targetPower, float lastSmoothedPower);
private:
#ifdef TINYNN_ENABLE
    TinyNN *m_tinyNN = nullptr;
#endif
    bool m_haveTrainingSample = false;
    unsigned long m_lastTraining = 0;
};
