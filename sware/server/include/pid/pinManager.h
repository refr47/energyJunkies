#pragma once
#include <Arduino.h>
#include <time.h>
#include "defines.h"
#ifdef TINYNN_ENABLE
#include "TinyNN.h"
#endif

#include <algorithm>

#include "phaseController.h"
#include "batteryMonitor.h"
#include "mlPredictor.h"
#include "thermalController.h"
#include "legionellaPlan.h"
#include "logCommitter.h"






/** @brief Koordiniert Heizmodus, Leistungsbudget und physische Ausgänge.
 *
 * update() verarbeitet die gemeinsamen Mess- und Setupdaten und schreibt
 * Heizstatus sowie Prognosewerte zurück in WEBSOCK_DATA.
 */
class PinManager
{
public:
    /** @brief Initialisiert die lokalen Regelzustände. */
    PinManager();
    /** @brief Konfiguriert Ausgänge und die Leistung pro Phase.
     * @param[in,out] data Setupdaten mit der Nennleistung des Heizstabs.
     * @param l1 GPIO-Pin des ersten Relais.
     * @param l2 GPIO-Pin des zweiten Relais.
     * @param pwm GPIO-Pin des PWM-Ausgangs.
     */
    void config(WEBSOCK_DATA &data, int l1, int l2, int pwm);
    /** @brief Führt einen Regelzyklus aus und aktualisiert die gemeinsamen Daten.
     * @param[in,out] webSockData Messwerte, Einstellungen, Log und Ausgabestatus.
     * @param tempMaxBonusC Regelbasierter Wetterbonus in Grad Celsius.
     * @param pvRatio Verhältnis der prognostizierten PV-Leistung.
     * @param cloudAvg Durchschnittlicher Bewölkungswert.
     * @param tempOutside Außentemperatur in Grad Celsius.
     * @param forecastValid Gültigkeit der Wetterprognose.
     * @pre Der Aufrufer hält die Daten- und PID-Ausgabesperren.
     */
    void update(WEBSOCK_DATA &webSockData, int tempMaxBonusC,
                float pvRatio, float cloudAvg, float tempOutside, bool forecastValid);

    /** @brief Schaltet alle Heizphasen unmittelbar ein. */
    void allOn() { phaseCtrl.allOn(); }
    /** @brief Schaltet alle Heizphasen unmittelbar aus. */
    void allOff() { phaseCtrl.allOff(); }
    /** @brief Testet die konfigurierten Ausgänge; die drei Argumente werden ignoriert. */
    void testPins(int, int, int);
    /** @brief Gibt das optional angelegte neuronale Netz frei. */
    ~PinManager();
    /** @brief Liest den Pegel eines digitalen GPIO-Pins.
     * @param pin GPIO-Pinnummer.
     * @return Von digitalRead() gelieferter Pegel.
     */
    int getStateOfDigPin(short pin) ;
    /** @brief Liest den analogen Wert des konfigurierten PWM-Pins.
     * @return Von analogRead() gelieferter Wert oder 0 ohne gültigen Pin.
     */
    int getStateOfAnaPin();
    /** @brief Schaltet den Heizstab aus und setzt lokale Regelzustände zurück. */
    void reset();



private:

        // ── Hardware controller (relay + PWM) ──
    PhaseController phaseCtrl;

    // ── Battery & Grid Monitor ──
    BatteryMonitor batteryMon;
    GridDemandAspect gridDemand;
    /** @brief Begrenzt eine Leistungsanforderung durch das Netzlastbudget.
     * @param requested Gewünschte Heizleistung in W.
     * @param[in,out] entry Logeintrag für die angewendete Leistung.
     * @param[in,out] data Gemeinsamer Zustand für die Netzlastbegrenzung.
     */
    void applyDemandPower(int requested, LogEntry &entry, WEBSOCK_DATA &data);
    /** @brief Aktiviert volle Heizleistung mit Netzlastbegrenzung und protokolliert sie.
     * @param mode Zu protokollierender Betriebsmodus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] data Gemeinsamer Zustand und Logpuffer.
     */
    void applyFullPower(uint8_t mode, int temp, unsigned long now, WEBSOCK_DATA &data);
    /** @brief Führt die Heizentscheidung des Tagesplans aus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] data Gemeinsamer Zustand und Logpuffer.
     */
    void execModePlan(int temp, unsigned long now, WEBSOCK_DATA &data);

    // ── ML Prediction & Training ──
    MlPredictor mlPredictor;

    // ── State ────────────────────────────────────────────────────────────
    double lastSmoothedPower = 0;


#ifdef TINYNN_ENABLE
    TinyNN *tinyNN;
#endif

    // Legionella
    unsigned long lastLegionella = 0;
    bool legionella = false;
    int64_t lastLegionellaSuccess = 0;
    bool legionellaSuccessLoaded = false;
    time_t wallNow = 0;
    LegionellaSchedule legionellaSchedule;



    // ── lokale Eingabedaten (thread-safe: aus appLock()-Kontext kopiert) ──
    int   m_sensor1;
    int   m_sensor2;
    int   m_tempMaxAllowed;
    int   m_tempMin;
    HeatingPlanConfig m_heatingPlan;
    int   m_legionellenMaxTemp;
    unsigned long m_legionellenDelta;

    int   m_forceHeating;   // 0=auto, 1=L1, 2=L1+L2, 3=ALLE
    int   m_forceHeatingStop; // 0=normal, 1=HEATER KILL (alles OFF)

    // ── lokale Ausgabedaten (unter appLock() zurückgeschrieben) ──
    bool  m_out_boilerHeating;
    bool  m_out_wattBiasForTest = false;

    // ── Prediction-Member (für pidLockWrite → WebSocket → Client) ──
    int   m_weatherBonus;
    float m_weatherPvRatio;
    float m_weatherCloudAvg;
    float m_weatherOutTemp;
#ifdef TINYNN_ENABLE
    float m_tinyNN_preheat;
    float m_tinyNN_buffer;
#endif
 


    /** @brief Ermittelt die aktuelle Temperatur aus den lokalen Sensorwerten.
     * @return Temperatur in Grad Celsius oder -1 bei Doppelfehler.
     */
    int  resolveInputTemp() const;
    /** @brief Wählt den Regelmodus und aktualisiert den Legionellenstatus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param nowMS Zeitstempel in Millisekunden.
     * @param[out] mode Gewählter Modus.
     * @param[out] doML Wahr, wenn der Automatikpfad aktiv ist.
     */
    void preCheck(int temp, unsigned long nowMS, ControlMode &mode, bool &doML);

    /** @brief Kopiert gesperrte Eingabedaten in die lokalen Regelzustände.
     * @param webSockData Gemeinsame Mess- und Setupdaten.
     * @pre Der Aufrufer hält die Datensperre.
     */
    void pidLockRead(WEBSOCK_DATA& webSockData);
    /** @brief Schreibt lokale Ausgänge in den gesperrten gemeinsamen Zustand.
     * @param[in,out] webSockData Gemeinsamer Ausgabezustand.
     * @pre Der Aufrufer hält die Daten- und PID-Ausgabesperren.
     */
    void pidLockWrite(WEBSOCK_DATA& webSockData);

    /** @brief Übernimmt Eingaben und berechnet den Wetterbonus.
     * @param[in,out] webSockData Gemeinsame Mess- und Setupdaten.
     * @param tempMaxBonusC Regelbasierter Temperaturbonus in Grad Celsius.
     * @param pvRatio Verhältnis der prognostizierten PV-Leistung.
     * @param cloudAvg Durchschnittlicher Bewölkungswert.
     * @param tempOutside Außentemperatur in Grad Celsius.
     * @param forecastValid Gültigkeit der Wetterprognose.
     */
    void  stepPrepare(WEBSOCK_DATA &webSockData, int tempMaxBonusC,
                      float pvRatio, float cloudAvg, float tempOutside, bool forecastValid);
    /** @brief Behandelt die manuelle Heizsperre unter Beachtung des Frostschutzes.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     * @return Wahr, wenn der Zyklus vollständig behandelt wurde.
     */
    bool  stepForceOff(int temp, unsigned long now, WEBSOCK_DATA &webSockData);
    /** @brief Behandelt manuelles Heizen mit Temperatur- und Leistungsgrenzen.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param effectiveMax Wirksame Obergrenze in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     * @return Wahr, wenn der Zyklus vollständig behandelt wurde.
     */
    bool  stepForceHeat(int temp, int effectiveMax, unsigned long now,
                        WEBSOCK_DATA &webSockData);
    /** @brief Führt den ausgewählten Automatik- oder Schutzmodus aus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param effectiveMax Wirksame Obergrenze in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     */
    void  stepControlMode(int temp, int effectiveMax, unsigned long now,
                          WEBSOCK_DATA &webSockData);

    /** @brief Schaltet die Heizung aus und setzt den Logzustand.
     * @param[in,out] logEntry Zu aktualisierender Logeintrag.
     */
    void  execModeOff(LogEntry &logEntry);
    /** @brief Führt einen Legionellenzyklus mit voller Leistung aus.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     */
    void  execModeLegionella(int temp, unsigned long now, WEBSOCK_DATA &webSockData);
    /** @brief Heize bei Unterschreiten der Mindesttemperatur.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     */
    void  execModeMinTemp(int temp, unsigned long now, WEBSOCK_DATA &webSockData);
    /** @brief Regelt die Heizleistung aus dem verfügbaren PV-Überschuss.
     * @param temp Aktuelle Temperatur in Grad Celsius.
     * @param now Zeitstempel in Millisekunden.
     * @param doML Modusflag; der aktuelle Automatikpfad nutzt es nicht weiter.
     * @param effectiveMax Wirksame Obergrenze in Grad Celsius.
     * @param[in,out] webSockData Gemeinsamer Zustand und Logpuffer.
     */
    void  execModeAuto(int temp, unsigned long now, bool doML,
                       int effectiveMax, WEBSOCK_DATA &webSockData);
};
