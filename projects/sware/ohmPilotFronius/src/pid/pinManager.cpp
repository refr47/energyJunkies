#include <time.h>
// =============================================================================
// pinManager.cpp — PinManager Implementation for OhmPilot
//
// Thread-Safety Notes:
// - update() is called with BOTH appLockData() + appLockPidOut() held
//   → safe to read g_app.webSockData AND write g_app.pinManager.state
// - pidLockRead() copies shared data → local member vars
// - pidLockWrite() writes local output → shared pidContainer
// - Logging to RingBuffer uses its own mutex (utils_logWrite)
//
// Architecture:
// 1. Forced modes (OFF, L1, L1+L2, L1+L2+PWM, Legionella) — direct pin control
// 2. Auto mode — PID-like controller using PV surplus data
// 3. NO compensation: smart meter reads include heater → no feedback loop
// 4. Battery priority: charger first, boiler only on excess

// 5. Phase-safe: relays only ON when full phase-power available


// =============================================================================
/*
| Temp Min / Zieltemperatur | Ziel, das möglichst innerhalb des eingestellten Zeitfensters erreicht wird | Unter diesem Wert wird sofort geheizt |
| Notfallgrenze | Unter diesem Wert wird auch außerhalb des Zeitfensters sofort Heizleistung angefordert | Ohne Wirkung |

Die Notfallgrenze muss unter der Zieltemperatur liegen; andernfalls lässt sich die Einstellung nicht speichern. Zwischen beiden Temperaturen darf die Heizung bei aktivem Tagesplan auf das Zeitfenster warten. PV-Überschuss kann unabhängig davon weiterhin zum Heizen genutzt werden. Validierung, Regelpfad

Die Notfallgrenze muss unter der Zieltemperatur liegen; andernfalls lässt sich die Einstellung nicht speichern. Zwischen beiden Temperaturen darf die Heizung bei aktivem Tagesplan auf das Zeitfenster warten. PV-Überschuss kann unabhängig davon weiterhin zum Heizen genutzt werden. Validierung, Regelpfad
*/
#include "utils.h"
#include "pinManager.h"
#include "batteryMonitor.h"
#include "logCommitter.h"
#include "weather.h"
#include "energyPolling.h"
#include "curTime.h"
#include "eprom.h"
// ── Constants ──
#define FASE_EINS_POWER 576     // W per phase (standard 3-phase heater)

/** @brief Liefert einen kurzen Text für einen Regelmodus.
 * @param m Zu beschreibender Regelmodus.
 * @return Statischer Modusname oder "???" bei unbekanntem Wert.
 */
static const char* modeStr(ControlMode m)
{
    switch (m) {
        case MODE_OFF:        return "OFF";
        case MODE_AUTO:       return "AUTO";
        case MODE_LEGIONELLA: return "LEGIONELLA";
        case MODE_MIN_TEMP:   return "FROST";
        case MODE_PLAN:       return "PLAN";
        default:              return "???";
    }
}
//

// ──────────────────────────────────────────────────────────────────────────
// Constructor
// ──────────────────────────────────────────────────────────────────────────
PinManager::PinManager()
{
    lastLegionella = 0;
    legionella = false;
    m_sensor1 = 0;
    m_sensor2 = 0;
    m_tempMaxAllowed = 60;
    m_tempMin = 45;
    m_legionellenMaxTemp = 0;
    m_legionellenDelta = 0;
    m_forceHeating = 0;
    m_forceHeatingStop = 0;
    m_out_boilerHeating = false;
    m_weatherBonus = 0;
    m_weatherPvRatio = 1.0f;
    m_weatherCloudAvg = 0.5f;
    m_weatherOutTemp = 20.0f;
#ifdef TINYNN_ENABLE
    tinyNN = nullptr;
    m_tinyNN_preheat = 0;
    m_tinyNN_buffer = 0;
#endif
}
// ──────────────────────────────────────────────────────────────────────────
// Destructor
// ──────────────────────────────────────────────────────────────────────────
PinManager::~PinManager()
{
#ifdef TINYNN_ENABLE
    if (tinyNN != nullptr)
    {
        delete tinyNN;
        tinyNN = nullptr;
    }
#endif
}
// ──────────────────────────────────────────────────────────────────────────
// CONFIG — initialize pin assignments and hardware parameters
//
// Called at startup from main.cpp with pin numbers + WEBSOCK_DATA.
// Reads power/setup from data, configures pin directions.
// ──────────────────────────────────────────────────────────────────────────
void PinManager::config(WEBSOCK_DATA& data, int l1, int l2, int pwm)
{
    // Initialize PhaseController with pin numbers
    phaseCtrl.initPins(l1, l2, pwm);
    // Electrical output limit from configured heater power
    float totalPower = (float)data.setupData.heizstab_leistung_in_watt;
    int onePhase = (totalPower > 0.0f) ? (int)(totalPower / 3.0f) : FASE_EINS_POWER;
    phaseCtrl.setOnePhase(onePhase);
#ifdef TINYNN_ENABLE
    const int maxPower = onePhase * 3;
    // Initialize TinyNN if enabled
    if (tinyNN == nullptr)
    {
        tinyNN = new TinyNN((float)maxPower,
            (float)data.setupData.tempMinInGrad,
            (float)data.setupData.tempMaxAllowedInGrad);
    }
    // Pass TinyNN pointer to MlPredictor
    mlPredictor.setTinyNN(tinyNN);
#endif
    LOG_INFO(TAG_PID,
        "PinManager configured: relay1=%d relay2=%d pwm=%d onePhase=%dW maxTemp=%d minTemp=%d",
        l1, l2, pwm, onePhase,
        data.setupData.tempMaxAllowedInGrad,
        data.setupData.tempMinInGrad);
}
// ──────────────────────────────────────────────────────────────────────────
// testPins — hardware verification blip
// ──────────────────────────────────────────────────────────────────────────
void PinManager::testPins(int, int, int)
{
    phaseCtrl.testPins();
}
// ──────────────────────────────────────────────────────────────────────────
// reset — clear all state, turn off pins, clear targets
// ──────────────────────────────────────────────────────────────────────────
void PinManager::reset()
{
    LOG_INFO(TAG_PID, "PinManager reset() called. Heater off.");
    phaseCtrl.allOff();
    lastLegionella = 0;
    legionella = false;
    lastSmoothedPower = 0;
    m_out_boilerHeating = false;
}
// ──────────────────────────────────────────────────────────────────────────
// getStateOfDigPin / getStateOfAnaPin — read-back hardware state
// ──────────────────────────────────────────────────────────────────────────
int PinManager::getStateOfDigPin(short pin)
{
    return digitalRead(pin);
}
int PinManager::getStateOfAnaPin()
{
    // pwmPin is private in PhaseController, accessed via friend
    if (phaseCtrl.pwmPin > 0)
        return analogRead(phaseCtrl.pwmPin);
    return 0;
}
// ──────────────────────────────────────────────────────────────────────────
// pidLockRead — copy shared data into local members (thread-safe under lock)
//
// Called from update() while BOTH data + pidOut locks are held.
// Copies PV/grid/temperature data from WEBSOCK_DATA → private members.
// ──────────────────────────────────────────────────────────────────────────
void PinManager::pidLockRead(WEBSOCK_DATA& webSockData)
{
    m_sensor1 = webSockData.temperature.sensor1;
    m_sensor2 = webSockData.temperature.sensor2;
    m_tempMaxAllowed = webSockData.setupData.tempMaxAllowedInGrad;
    m_tempMin = webSockData.setupData.tempMinInGrad;
    m_heatingPlan = webSockData.setupData.heatingPlan;
    m_legionellenMaxTemp = webSockData.setupData.legionellenMaxTemp;
    m_legionellenDelta = webSockData.setupData.legionellenDelta;
    m_forceHeating = webSockData.setupData.forceHeating;
    m_forceHeatingStop = (int)webSockData.setupData.forceHeatingStop;
    // ── Energy state → BatteryMonitor (quelle-agnostisch) ──
    // energyState wird von g_activeSource->read() befüllt 
    batteryMon.update(
        (float)webSockData.energyState.p_grid,
        (float)webSockData.energyState.p_akku,
        (float)webSockData.energyState.soc,
        webSockData.setupData.akkuPriori,
        webSockData.setupData.wattSetupForTest,
        webSockData.energyState.sampleSequence,
        webSockData.energyState.heaterPowerAtSample);
}
// ──────────────────────────────────────────────────────────────────────────
// pidLockWrite — write local output back to shared pidContainer
//
// Called from update() while BOTH data + pidOut locks are held.
// Updates pidContainer (read by webSocket JSON builder) and states.
// ──────────────────────────────────────────────────────────────────────────
void PinManager::pidLockWrite(WEBSOCK_DATA& webSockData)
{
    // PhaseController provides current phase/PWM state
    int cp = phaseCtrl.getActivePhases();
    int cw = phaseCtrl.getPwm();
    webSockData.pidContainer.mCurrentPower = phaseCtrl.getHeaterPower();
    webSockData.pidContainer.PID_PIN1 = (cp >= 1);
    webSockData.pidContainer.PID_PIN2 = (cp >= 2);
    webSockData.pidContainer.mAnalogOut = cw;
    // Weather + TinyNN prediction fields
    webSockData.pidContainer.weatherBonus = m_weatherBonus;
    webSockData.pidContainer.weatherPvRatio = m_weatherPvRatio;
    webSockData.pidContainer.weatherCloudAvg = m_weatherCloudAvg;
    webSockData.pidContainer.weatherOutTemp = m_weatherOutTemp;
    // Boiler heating status
    m_out_boilerHeating = (cp > 0 || cw > 0);
    webSockData.states.boilerHeating = m_out_boilerHeating;
    legionellaSchedule = evaluateLegionellaSchedule(m_heatingPlan, wallNow,
        lastLegionellaSuccess, m_legionellenDelta, resolveInputTemp(),
        std::min(m_legionellenMaxTemp, WEATHER_PREHEAT_MAX_SAFE),
        phaseCtrl.getOnePhase() * 3);
    auto &plan = webSockData.heatingPlan;
    plan.legionellaActive = legionella;
    plan.legionellaLastSuccess = lastLegionellaSuccess;
    plan.legionellaDue = legionellaSchedule.due;
    plan.legionellaNextDue = legionellaSchedule.dueAt;
    plan.legionellaPlannedStart = legionellaSchedule.startAt;
    plan.legionellaEstimatedSeconds = legionellaSchedule.estimatedSeconds;
    plan.legionellaTargetC = m_legionellenMaxTemp;
    plan.legionellaCurrentC = resolveInputTemp();
    plan.legionellaStatus = legionellaSchedule.status;
    if (m_legionellenDelta > 0 && m_legionellenMaxTemp > 0 &&
        ThermalController::mustStopHeating(m_sensor1, m_sensor2))
        plan.legionellaStatus = "blockedSafety";
    else if (legionella || legionellaSchedule.startNow) {
        if (webSockData.setupData.gridDemand.enabled &&
            webSockData.setupData.gridDemand.enforceLimit &&
            gridDemand.state().maxHeaterPowerW == 0)
            plan.legionellaStatus = "blockedDemand";
        else if (m_forceHeatingStop > 0 || m_forceHeating > 0)
            plan.legionellaStatus = "manualOverride";
        else if (phaseCtrl.getHeaterPower() > 0)
            plan.legionellaStatus = "heating";
        else if (legionella)
            plan.legionellaStatus = "waitingPower";
    }
#ifdef TINYNN_ENABLE
    webSockData.pidContainer.tinyNN_preheat_score = m_tinyNN_preheat;
    webSockData.pidContainer.tinyNN_buffer_pct = m_tinyNN_buffer;
#endif
}
// ──────────────────────────────────────────────────────────────────────────
// resolveInputTemp — delegated to ThermalController
// ──────────────────────────────────────────────────────────────────────────
int PinManager::resolveInputTemp() const
{
    return ThermalController::resolveInputTemp(
        m_sensor1, m_sensor2, m_tempMaxAllowed, m_tempMin);
}
// ──────────────────────────────────────────────────────────────────────────
// preCheck — delegated to ThermalController
// ──────────────────────────────────────────────────────────────────────────
void PinManager::preCheck(int temp, unsigned long nowMS,
    ControlMode& mode, bool& doML)
{
    int effectiveMax = std::min(WEATHER_PREHEAT_MAX_SAFE, m_tempMaxAllowed + m_weatherBonus);
    if (wallNow > 0 && !legionella && m_legionellenDelta > 0) {
        const int64_t period = int64_t(m_legionellenDelta) * 3600;
        // A scheduled hygiene cycle has its own deadline. Once its planned
        // start arrives it preempts the ordinary day plan, even outside the
        // preferred window. The demand and absolute temperature caps remain.
        lastLegionella = legionellaSchedule.startNow
            ? nowMS - static_cast<unsigned long>(period) : nowMS;
    }
    const bool wasActive = legionella;
    ThermalController::evaluateMode(
        temp, effectiveMax, m_heatingPlan.enabled ? m_heatingPlan.emergencyC : m_tempMin,
        m_legionellenMaxTemp, m_legionellenDelta,
        nowMS,
        legionella, lastLegionella,
        mode, doML);
    if (wallNow > 0 && m_legionellenDelta > 0 &&
        temp >= std::min(m_legionellenMaxTemp, WEATHER_PREHEAT_MAX_SAFE) &&
        m_legionellenMaxTemp > 0 &&
        (wasActive || legionellaSchedule.startNow) &&
        !legionella && mode != MODE_MIN_TEMP) {
        if (eprom_storeLegionellaSuccess(wallNow)) lastLegionellaSuccess = wallNow;
    }
}
// ──────────────────────────────────────────────────────────────────────────
// execModeOff — max-temp reached; heater off, log state
// ──────────────────────────────────────────────────────────────────────────
void PinManager::execModeOff(LogEntry& logEntry)
{
    allOff();
    logEntry.state = (uint8_t)MODE_OFF;
    logEntry.power = 0;
    logEntry.pwm = 0;
}
// ──────────────────────────────────────────────────────────────────────────
// stepPrepare — copy weather inputs and shared data into local members
// ──────────────────────────────────────────────────────────────────────────
void PinManager::stepPrepare(WEBSOCK_DATA& webSockData, int tempMaxBonusC,
                              float pvRatio, float cloudAvg, float tempOutside, bool forecastValid)
{
    m_weatherBonus = tempMaxBonusC;
    m_weatherPvRatio = pvRatio;
    m_weatherCloudAvg = cloudAvg;
    m_weatherOutTemp = tempOutside;
    pidLockRead(webSockData);
    float preheat = 0, buffer = 0;
    m_weatherBonus = mlPredictor.temperatureBonus(tempMaxBonusC, forecastValid,
        resolveInputTemp(), m_tempMaxAllowed, m_tempMin, pvRatio, cloudAvg,
        tempOutside, millis(), preheat, buffer);
    // Forecast reserve is only used while PV is actually producing. The
    // BatteryMonitor independently enforces the available electrical budget.
    if (!(webSockData.energyState.p_pv > 0)) m_weatherBonus = 0;
    m_weatherBonus = std::min(m_weatherBonus,
        std::max(0, WEATHER_PREHEAT_MAX_SAFE - m_tempMaxAllowed));
#ifdef TINYNN_ENABLE
    m_tinyNN_preheat = preheat;
    m_tinyNN_buffer = buffer;
#endif
}
// ──────────────────────────────────────────────────────────────────────────
// stepForceOff — Heater Kill (Frostschutz gewinnt)
// Returns true if handled (early exit needed).
// ──────────────────────────────────────────────────────────────────────────
bool PinManager::stepForceOff(int temp, unsigned long now,
                               WEBSOCK_DATA& webSockData)
{
    if (m_forceHeatingStop > 0) {
        const int safetyMin = m_heatingPlan.enabled ? m_heatingPlan.emergencyC : m_tempMin;
        if (temp < safetyMin) {
            LOG_INFO(TAG_PID, "Force-Stop aufgehoben: Frostschutz (temp=%d < min=%d)", temp, safetyMin);
            legionella = false;
        } else {
            legionella = false;
            LogEntry logEntry;
            logEntry.ts = now;
            logEntry.temp = temp;
            execModeOff(logEntry);
            LogCommitter::writeToLog(logEntry, webSockData);
            pidLockWrite(webSockData);
            return true;
        }
    }
    return false;
}
// ──────────────────────────────────────────────────────────────────────────
// stepForceHeat — Vollgas mit Temperaturschutz
// Returns true if handled (early exit needed).
// ──────────────────────────────────────────────────────────────────────────
bool PinManager::stepForceHeat(int temp, int effectiveMax, unsigned long now,
                                WEBSOCK_DATA& webSockData)
{
    if (m_forceHeating > 0) {
        if (temp >= effectiveMax) {
            LOG_INFO(TAG_PID, "Force-Heat unterbrochen: Max-Temp erreicht (temp=%d >= max=%d)",
                     temp, effectiveMax);
            legionella = false;
            LogEntry logEntry;
            logEntry.ts = now;
            logEntry.temp = temp;
            execModeOff(logEntry);
            LogCommitter::writeToLog(logEntry, webSockData);
            pidLockWrite(webSockData);
            return true;
        }
        legionella = false;
        applyFullPower(MODE_MANUAL, temp, now, webSockData);
        pidLockWrite(webSockData);
        return true;
    }
    return false;
}
// ──────────────────────────────────────────────────────────────────────────
// execModeLegionella
// ──────────────────────────────────────────────────────────────────────────
void PinManager::execModeLegionella(int temp, unsigned long now,
                                    WEBSOCK_DATA& webSockData)
{
    legionella = true;
    applyFullPower(MODE_LEGIONELLA, temp, now, webSockData);
    pidLockWrite(webSockData);
}
// ──────────────────────────────────────────────────────────────────────────
// execModeMinTemp — frost protection, full power
// ──────────────────────────────────────────────────────────────────────────
void PinManager::execModeMinTemp(int temp, unsigned long now,
                                 WEBSOCK_DATA& webSockData)
{
    applyFullPower(MODE_MIN_TEMP, temp, now, webSockData);
    pidLockWrite(webSockData);
}
void PinManager::execModePlan(int temp, unsigned long now, WEBSOCK_DATA& data)
{
    LogEntry entry;
    LogCommitter::fillEntry(entry, now, MODE_PLAN, 0, 0, temp);
    applyDemandPower(data.heatingPlan.plannedPowerW, entry, data);
    entry.state = MODE_PLAN;
    entry.pwm = phaseCtrl.getPwm();
    LogCommitter::writeToLog(entry, data);
    pidLockWrite(data);
}
// ──────────────────────────────────────────────────────────────────────────
// execModeAuto — PID-like controller for automatic mode
//
// Control Loop:
//   1. Read actual PV surplus from smart meter (NO compensation)
//   2. Compute target power (with deadband)
//   3. Smooth downward transitions (rate-limiter / cloud-cover handling)
//   4. Apply hardware outputs via apply()
//   5. Populate LogEntry
//
// Battery priority: Boiler only heats if SOC >= threshold
// Phase safety: Relays only ON for full phase-power, PWM for partial
// ──────────────────────────────────────────────────────────────────────────
void PinManager::execModeAuto(int temp, unsigned long now, bool doML,
                              int /*effectiveMax*/, WEBSOCK_DATA& webSockData)
{
    LogEntry logEntry;
    LogCommitter::fillEntry(logEntry, now, (uint8_t)MODE_AUTO, 0, 0, temp);

    // ── Compute available PV surplus (single source of truth) ──
    int measuredPower = batteryMon.getAvailablePower(m_out_wattBiasForTest);
    webSockData.pidContainer.availableHeatingPowerW = measuredPower;

    if (measuredPower <= 0) {
        execModeOff(logEntry);
        LogCommitter::writeToLog(logEntry, webSockData);
        pidLockWrite(webSockData);
        return;
    }

    // ── Compute target power ──
    int maxPower = phaseCtrl.getOnePhase() * 3;
    int targetPower = std::max(0, std::min(measuredPower, maxPower));
    // ── Clamp down-ramp for cloud-cover protection ──
    targetPower = mlPredictor.clampRampDown(targetPower, lastSmoothedPower);
    // TinyNN adjusts the temperature reserve in stepPrepare, not watts.
    (void)doML;
    // BatteryMonitor defines the available budget; smoothing and ML must
    // not increase consumption beyond it (or the hardware limit).
    targetPower = std::max(0, std::min(targetPower, std::min(measuredPower, maxPower)));
    // ── Smoothed logging state ──
    lastSmoothedPower = targetPower;
    // ── Apply target power to hardware ──
    applyDemandPower(targetPower, logEntry, webSockData);
    targetPower = logEntry.power;
    // ── Boiler heating state ──
    m_out_boilerHeating = (phaseCtrl.getActivePhases() > 0 || phaseCtrl.getPwm() > 0);
    // ── Log entry fields ──
    logEntry.state = (uint8_t)MODE_AUTO;
    logEntry.power = targetPower;
    logEntry.pwm = phaseCtrl.getPwm();
    logEntry.temp = resolveInputTemp();
    LogCommitter::writeToLog(logEntry, webSockData);
    pidLockWrite(webSockData);
}
// ──────────────────────────────────────────────────────────────────────────
// stepControlMode — determine and execute the correct control mode
// ──────────────────────────────────────────────────────────────────────────
void PinManager::stepControlMode(int temp, int effectiveMax, unsigned long now,
                                 WEBSOCK_DATA& webSockData)
{
    ControlMode mode;
    bool doML;
    preCheck(temp, now, mode, doML);
    if (mode == MODE_AUTO && webSockData.heatingPlan.requestHeat && temp < m_tempMin) {
        mode = webSockData.heatingPlan.emergency ? MODE_MIN_TEMP : MODE_PLAN;
        doML = false;
    }
    const auto &sample = webSockData.energyState;
    // Minimum-temperature and legionella protection remain independent of PV.
    if (mode == MODE_AUTO && (sample.saving || isEnergyNight(webSockData.setupData.energyPolling) || !sample.valid ||
        sample.sampleSequence == 0 || uint32_t(now - sample.sampledAt) > energyMaxAge(webSockData.setupData.energyPolling, sample.saving))) {
        mode = MODE_OFF;
        doML = false;
    }
    LOG_INFO(TAG_PID, "MODE=%s temp=%d effMax=%d min=%d force=%d ml=%d",
              modeStr(mode), temp, effectiveMax, m_tempMin, m_forceHeating, doML);

    switch (mode)
    {
    case MODE_OFF:
    {
        LogEntry logEntry;
        logEntry.ts = now;
        logEntry.temp = temp;
        execModeOff(logEntry);
        LogCommitter::writeToLog(logEntry, webSockData);
        pidLockWrite(webSockData);
        break;
    }
    case MODE_LEGIONELLA:
    {
        execModeLegionella(temp, now, webSockData);
        break;
    }
    case MODE_MIN_TEMP:
    {
        execModeMinTemp(temp, now, webSockData);
        break;
    }
    case MODE_PLAN:
    {
        execModePlan(temp, now, webSockData);
        break;
    }
    case MODE_AUTO:
    {
        execModeAuto(temp, now, doML, effectiveMax, webSockData);
        break;
    }
    default:
    {
        LogEntry logEntry;
        logEntry.ts = now;
        logEntry.temp = temp;
        execModeOff(logEntry);
        LogCommitter::writeToLog(logEntry, webSockData);
        pidLockWrite(webSockData);
        break;
    }
    }
}
// ──────────────────────────────────────────────────────────────────────────
// update — top-level orchestration (called under appLockData + appLockPidOut)
// ──────────────────────────────────────────────────────────────────────────
void PinManager::update(WEBSOCK_DATA& webSockData,
    int tempMaxBonusC,
    float pvRatio,
    float cloudAvg,
    float tempOutside, bool forecastValid)
{
    // Setup can be saved without restarting the controller. Keep the power
    // estimate and the output limit in sync with the configured heater rating.
    const unsigned int ratedPower = webSockData.setupData.heizstab_leistung_in_watt;
    const int onePhase = ratedPower ? static_cast<int>(ratedPower / 3U) : FASE_EINS_POWER;
    if (phaseCtrl.getOnePhase() != onePhase) {
        phaseCtrl.setOnePhase(onePhase);
        LOG_INFO(TAG_PID, "Heater rating updated: %u W, %d W per phase", ratedPower, onePhase);
    }
    // ── 1. Prepare inputs ──
    stepPrepare(webSockData, tempMaxBonusC, pvRatio, cloudAvg, tempOutside, forecastValid);

    unsigned long now = millis();
    const auto &sample = webSockData.energyState;
    const int temp = resolveInputTemp();
    // A plausible RTC value alone does not prove that the quarter is aligned.
    const time_t wall = time_isSynchronized() ? time(nullptr) : 0;
    wallNow = wall;
    if (!legionellaSuccessLoaded) {
        lastLegionellaSuccess = eprom_legionellaSuccess();
        legionellaSuccessLoaded = true;
    }
    legionellaSchedule = evaluateLegionellaSchedule(m_heatingPlan, wallNow,
        lastLegionellaSuccess, m_legionellenDelta, temp,
        std::min(m_legionellenMaxTemp, WEATHER_PREHEAT_MAX_SAFE),
        phaseCtrl.getOnePhase() * 3);
    const bool planNeedsPolling = heatingPlanNeedsPolling(m_heatingPlan, wall, temp,
        webSockData.setupData.gridDemand.enabled &&
        webSockData.setupData.gridDemand.enforceLimit, m_tempMin);
    const bool nightPaused = isEnergyNight(webSockData.setupData.energyPolling) &&
        !planNeedsPolling && !legionellaSchedule.startNow && !legionella;
    gridDemand.update(webSockData.setupData.gridDemand, wall, now,
        nightPaused,
        sample.valid, sample.sampleSequence, sample.sampledAt, sample.p_grid,
        sample.heaterPowerAtSample, energyMaxAge(webSockData.setupData.energyPolling, sample.saving));
    webSockData.gridDemand = gridDemand.state();
    const int fullW = phaseCtrl.getOnePhase() * 3;
    const bool measured = webSockData.setupData.gridDemand.enabled && sample.valid &&
        (strcmp(gridDemand.state().status, "ready") == 0 ||
         strcmp(gridDemand.state().status, "collecting") == 0);
    // Use measured household headroom for scheduling. The demand aspect's
    // 500 W per-sample ramp is an actuator limit, not household load.
    const double baseGridW = sample.p_grid - sample.heaterPowerAtSample;
    const int availableW = measured && std::isfinite(baseGridW)
        ? int(std::max(0.0, std::min<double>(fullW,
            webSockData.setupData.gridDemand.limitW * 0.95 - baseGridW))) : fullW;
    webSockData.heatingPlan = evaluateHeatingPlan(m_heatingPlan, wall, temp,
        m_tempMin, fullW, availableW, measured);
    webSockData.heatingPlan.loadHeadroomW = measured ? availableW : -1;
    webSockData.heatingPlan.pollingOverride =
        isEnergyNight(webSockData.setupData.energyPolling) &&
        (planNeedsPolling || legionellaSchedule.startNow || legionella);
    if (webSockData.heatingPlan.requestHeat && webSockData.setupData.gridDemand.enabled &&
        webSockData.setupData.gridDemand.enforceLimit && gridDemand.state().maxHeaterPowerW == 0)
        webSockData.heatingPlan.status = "blockedDemand";
    int effectiveMax = std::min(WEATHER_PREHEAT_MAX_SAFE, m_tempMaxAllowed + m_weatherBonus);

    // Independent of mode and forecast: failed sensors or either sensor at the
    // absolute limit must disable every path, including manual/frost/legionella.
    if (ThermalController::mustStopHeating(m_sensor1, m_sensor2)) {
        legionella = false;
        LogEntry entry;
        LogCommitter::fillEntry(entry, now, MODE_OFF, 0, 0, temp);
        execModeOff(entry);
        LogCommitter::writeToLog(entry, webSockData);
        pidLockWrite(webSockData);
        return;
    }

    // ── 2. Force-Off (early exit) ──
    if (stepForceOff(temp, now, webSockData)) return;

    // ── 3. Force-Heat (early exit) ──
    if (stepForceHeat(temp, std::min(m_tempMaxAllowed, WEATHER_PREHEAT_MAX_SAFE), now, webSockData)) return;

    // ── 4. Normal control loop ──
    stepControlMode(temp, effectiveMax, now, webSockData);
}

void PinManager::applyDemandPower(int requested, LogEntry &entry, WEBSOCK_DATA &data)
{
    const int power = gridDemand.limitHeating(requested);
    phaseCtrl.apply(power, entry);
    // Relay dwell/deadband must not retain output above an enforced demand cap.
    if (gridDemand.state().enabled && gridDemand.state().enforceLimit &&
        gridDemand.state().maxHeaterPowerW >= 0 &&
        phaseCtrl.getHeaterPower() > gridDemand.state().maxHeaterPowerW) {
        phaseCtrl.allOff();
        phaseCtrl.apply(power, entry);
    }
    entry.power = phaseCtrl.getHeaterPower();
    data.gridDemand = gridDemand.state();
    m_out_boilerHeating = phaseCtrl.getHeaterPower() > 0;
}

void PinManager::applyFullPower(uint8_t mode, int temp, unsigned long now, WEBSOCK_DATA &data)
{
    LogEntry entry;
    LogCommitter::fillEntry(entry, now, mode, 0, 0, temp);
    const int full = phaseCtrl.getOnePhase() * 3;
    if (gridDemand.limitHeating(full) == full) {
        allOn();
        entry.power = full;
        entry.pwm = OUTPUT_MAX;
        m_out_boilerHeating = true;
        data.gridDemand = gridDemand.state();
    } else applyDemandPower(full, entry, data);
    entry.state = mode;
    LogCommitter::writeToLog(entry, data);
}
