#pragma once
#include <Arduino.h>
#include "debugConsole.h" // LOG_* macros + TAG_*


#define BAT_PRIORITY_OFF 0
#define BAT_PRIORITY_ON  1
#define BAT_POWER_TRESHOLD 30  // Discharge tolerance in watts
// =============================================================================
// BatteryMonitor — Battery & Grid Surplus Monitoring
//
// Encapsulates:
//   - Battery discharge guard (prevent heating when battery is discharging)
//   - Grid surplus calculation with battery awareness
//   - EMA smoothing of surplus values
//   - SOC threshold checks (battery priority mode)
//   - Test bias support (override available power for testing)
//
// Universal compatibility:
//   - AmisReader (no battery): battPower=0, soc=0 → guards disabled
//   - Fronius (with battery): full battery monitoring active
// =============================================================================
/** @brief Ermittelt das Heizleistungsbudget aus Netz- und Batteriemesswerten.
 *
 * Ein negativer Netz- bzw. Batteriewert bedeutet Einspeisung bzw. Ladung.
 * Die Glättung wird nur bei neuen Messproben fortgeschrieben.
 */
class BatteryMonitor
{
    friend class PinManager;

public:
    /** @brief Initialisiert den Monitor ohne gültige Messprobe. */
    BatteryMonitor();

    /** @brief Übernimmt eine Messprobe und die aktuelle Batteriekonfiguration.
     * @param gridPower Netzleistung in W; negativ bei Einspeisung.
     * @param battPower Batterieleistung in W; negativ beim Laden.
     * @param soc Ladezustand in Prozent; 0 bedeutet keine Batterie.
     * @param akkuPriori 0 für Heizvorrang, sonst Batterievorrang.
     * @param wattSetupForTest Testvorgabe in W; 0 deaktiviert sie.
     * @param sampleSequence Kennung der Messprobe; 0 bedeutet noch keine Probe.
     * @param heaterPowerAtSample Heizleistung in W zum Messzeitpunkt.
     */
    void update(float gridPower, float battPower, float soc, 
                int akkuPriori, int wattSetupForTest,
                uint32_t sampleSequence, int heaterPowerAtSample);

    /** @brief Berechnet die verfügbare Zielheizleistung aus der letzten Messprobe.
     * @param[out] outWattBiasForTest Wahr, wenn eine Testvorgabe angewendet wird.
     * @return Verfügbare Heizleistung in W, 0 bei fehlendem Überschuss oder Sperre.
     * @note Wiederholte Aufrufe mit derselben Messprobe verwenden das gespeicherte Budget.
     */
    int getAvailablePower(bool &outWattBiasForTest);

    /** @brief Prüft das Vorzeichen der letzten Batterieleistung.
     * @return Wahr, wenn die Batterie geladen wird.
     */
    bool isBatteryCharging() const { return m_battPower < 0; }
    /** @brief Prüft, ob keine unzulässige Batterieentladung vorliegt.
     * @return Wahr bei fehlender Batterie oder Entladung bis zur Toleranzgrenze.
     */
    bool isBatteryOK() const;

private:
    // ── Configuration ────────────────────────────────────────────────────
    int m_akkuPriori = 0;        // 0=heater first, 1=battery first; both prevent discharge

    // ── Live data (updated via update()) ─────────────────────────────────
    float m_gridPower = 0;       // Grid power (W), negative = feeding
    float m_battPower = 0;       // Battery power (W), negative = charging, positive = discharging
    float m_soc = 0;             // State of charge (%)
    int   m_wattSetupForTest = 0; // Test override power

    uint32_t m_sampleSequence = 0;
    int m_heaterPowerAtSample = 0;
    bool m_budgetDirty = false;
    int m_availablePower = 0;

    // ── EMA state ────────────────────────────────────────────────────────
    float m_emaSurplus = 0;
    bool  m_emaInitialized = false;

    static constexpr float EMA_ALPHA = 0.15f;
    bool m_socReleased = false;
    bool m_dischargeBlocked = false;
    unsigned m_clearDischargeSamples = 0;
    static constexpr int SOC_RELEASE = 90;
    static constexpr int SOC_BLOCK = 88;
    static constexpr unsigned DISCHARGE_RELEASE_SAMPLES = 3;
};
