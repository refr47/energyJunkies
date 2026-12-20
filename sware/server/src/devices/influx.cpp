#if defined(FEATURE_INFLUX) && FEATURE_INFLUX

#include "influx.h"

#include <InfluxDbClient.h>
#include <WiFi.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <ctime>

#include "app_state.h"
#include "energySource.h"
#include "hotUpdate.h"
#if defined(FEATURE_MQTT) && defined(LOXONE_API)
#include "loxoneAsProvider.h"
#endif
#include "debugConsole.h"

namespace {
constexpr uint32_t WriteIntervalMs = 20000;
constexpr uint32_t ForecastIntervalMs = 60000;
constexpr uint32_t ReconnectIntervalMs = 30000;
constexpr uint32_t MeterMaxAgeMs = 120000;
constexpr uint32_t MqttFieldMaxAgeMs = 120000;

InfluxDBClient client;
INFLUX_SETUP config{};
bool enabled = false;
bool connected = false;
bool attempted = false;
uint32_t lastAttemptMs = 0;
uint32_t lastWriteMs = 0;
uint32_t lastForecastMs = 0;
bool wroteOnce = false;
bool forecastWritten = false;
bool energyWritten = false;
uint32_t lastEnergySequence = 0;
bool lastEnergyValid = false;
uint32_t lastMeterSequence = 0;
std::atomic<uint32_t> appliedRevision{0};

struct MeterSnapshot {
    FroniusMeterSample value{};
    uint32_t receivedAtMs = 0;
    uint32_t sequence = 0;
};

portMUX_TYPE meterMux = portMUX_INITIALIZER_UNLOCKED;
MeterSnapshot latestMeter{};

struct ForecastSnapshot {
    PROGNOSE value{};
    uint32_t sequence = 0;
};

portMUX_TYPE forecastMux = portMUX_INITIALIZER_UNLOCKED;
ForecastSnapshot latestForecast{};
PROGNOSE activeForecast{};
uint32_t activeForecastSequence = 0;
unsigned nextForecastHour = 0;

struct LiveSnapshot {
    ENERGY_STATE energy{};
    PID_CONTAINER pid{};
    TEMPERATURE temperature{};
    EnergyPollingConfig polling{};
    bool batteryConfigured = false;
    bool temperatureValid = false;
    bool froniusEnabled = false;
    bool energyValid = false;
    uint8_t energyMask = 0;
    EnergySourceType sourceType = EnergySourceType::SOURCE_NONE;
    const char* sourceName = "unknown";
};

void setConnected(bool value)
{
    connected = value;
    if (appLockData(50)) {
        g_app.webSockData.states.influx = value;
        appUnlockData();
    }
}

bool writePoint(Point& point)
{
    if (client.writePoint(point)) return true;
    LOG_WARNING(TAG_INFLUX, "Influx write failed: %s", client.getLastErrorMessage().c_str());
    setConnected(false);
    return false;
}

bool capture(LiveSnapshot& snapshot)
{
    if (!appLockData(50)) return false;
    const WEBSOCK_DATA& data = g_app.webSockData;
    snapshot.energy = data.energyState;
    snapshot.pid = data.pidContainer;
    snapshot.temperature = data.temperature;
    snapshot.temperatureValid = data.states.tempSensorOK;
    appUnlockData();

    if (!appLockConfig(50)) return false;
    const Setup& setup = g_app.webSockData.setupData;
    snapshot.batteryConfigured = setup.akku;
    snapshot.polling = setup.energyPolling;
    snapshot.froniusEnabled = setup.froniusModbusEnabled && setup.mqttEnabled;
    appUnlockConfig();

    const uint32_t age = uint32_t(millis() - snapshot.energy.sampledAt);
    snapshot.energyValid = snapshot.energy.valid && snapshot.energy.sampleSequence != 0 &&
        age <= energyMaxAge(snapshot.polling, snapshot.energy.saving);
    snapshot.energyMask = snapshot.energyValid ? 0x1f : 0;

    EnergySource* source = g_activeSource.load();
    if (source) {
        snapshot.sourceName = source->name();
        snapshot.sourceType = source->type();
    }
    // AMIS provides grid import/export power, not household load or PV output.
    if (snapshot.sourceType == EnergySourceType::SOURCE_AMIS)
        snapshot.energyMask &= 0x01;
#if defined(FEATURE_MQTT) && defined(LOXONE_API)
    if (source && source->type() == EnergySourceType::SOURCE_LOXONE) {
        ENERGY_STATE mqttValues{};
        uint8_t freshMask = 0;
        if (!static_cast<LoxoneAsProvider*>(source)->freshSnapshot(
                mqttValues, freshMask, MqttFieldMaxAgeMs)) {
            snapshot.energyValid = false;
            snapshot.energyMask = 0;
        } else {
            snapshot.energy.p_grid = mqttValues.p_grid;
            snapshot.energy.p_load = mqttValues.p_load;
            snapshot.energy.p_pv = mqttValues.p_pv;
            snapshot.energy.p_akku = mqttValues.p_akku;
            snapshot.energy.soc = mqttValues.soc;
            snapshot.energyMask = snapshot.energyValid ? freshMask : 0;
            snapshot.energyValid = snapshot.energyMask != 0;
        }
    }
#endif
    return true;
}

bool writeEnergy(const LiveSnapshot& sample)
{
    if (energyWritten && sample.energy.sampleSequence == lastEnergySequence &&
        sample.energyValid == lastEnergyValid) return true;

    Point point("energy");
    point.addTag("source", sample.sourceName);
    point.addField("valid", sample.energyValid);
    if (sample.energy.sampleSequence != 0)
        point.addField("sampleAgeMs", static_cast<int64_t>(uint32_t(millis() - sample.energy.sampledAt)));
    if (sample.energyValid) {
        const ENERGY_STATE& value = sample.energy;
        if ((sample.energyMask & 0x01) && std::isfinite(value.p_grid))
            point.addField("gridPowerW", value.p_grid); // Positive: Bezug; negative: Einspeisung.
        if ((sample.energyMask & 0x02) && std::isfinite(value.p_load))
            point.addField("loadPowerW", value.p_load); // Vorzeichen der aktiven Datenquelle.
        if ((sample.energyMask & 0x04) && std::isfinite(value.p_pv))
            point.addField("pvPowerW", value.p_pv);
        if (sample.batteryConfigured) {
            if ((sample.energyMask & 0x08) && std::isfinite(value.p_akku))
                point.addField("batteryPowerW", value.p_akku);
            if ((sample.energyMask & 0x10) && std::isfinite(value.soc) && value.soc >= 0 && value.soc <= 100)
                point.addField("batterySocPct", value.soc);
        }
    }
    if (!writePoint(point)) return false;
    lastEnergySequence = sample.energy.sampleSequence;
    lastEnergyValid = sample.energyValid;
    energyWritten = true;
    return true;
}

bool writeBoiler(const LiveSnapshot& sample)
{
    Point point("boiler");
    point.addField("temperatureValid", sample.temperatureValid);
    if (sample.temperatureValid) {
        point.addField("temperature1C", static_cast<int64_t>(sample.temperature.sensor1));
        point.addField("temperature2C", static_cast<int64_t>(sample.temperature.sensor2));
    }
    point.addField("heaterPowerW", sample.pid.mCurrentPower);
    point.addField("heaterBudgetW", static_cast<int64_t>(sample.pid.availableHeatingPowerW));
    point.addField("relayL1", sample.pid.PID_PIN1 != 0);
    point.addField("relayL2", sample.pid.PID_PIN2 != 0);
    point.addField("pwm", static_cast<int64_t>(sample.pid.mAnalogOut));
    return writePoint(point);
}

bool writeMeter(const LiveSnapshot& sample)
{
    if (!sample.froniusEnabled || sample.sourceType != EnergySourceType::SOURCE_LOXONE) return true;
    MeterSnapshot meter;
    portENTER_CRITICAL(&meterMux);
    meter = latestMeter;
    portEXIT_CRITICAL(&meterMux);
    if (!meter.sequence || meter.sequence == lastMeterSequence ||
        uint32_t(millis() - meter.receivedAtMs) > MeterMaxAgeMs) return true;

    Point point("smart_meter");
    point.addTag("source", "fronius_modbus");
    point.addField("importWh", meter.value.importWh);
    point.addField("exportWh", meter.value.exportWh);
    const char* const names[] = {"currentL1A", "currentL2A", "currentL3A"};
    double smallest = 0;
    double largest = 0;
    bool allPhases = meter.value.currentValidMask == 0x07;
    for (unsigned i = 0; i < 3; ++i) {
        if (!(meter.value.currentValidMask & (1U << i)) ||
            !std::isfinite(meter.value.currentA[i]) || meter.value.currentA[i] < 0) {
            allPhases = false;
            continue;
        }
        const double current = meter.value.currentA[i];
        point.addField(names[i], current);
        if (i == 0 || current < smallest) smallest = current;
        if (i == 0 || current > largest) largest = current;
    }
    if (allPhases) {
        point.addField("currentMaxA", largest);
        point.addField("currentSpreadA", largest - smallest);
    }
    if (!writePoint(point)) return false;
    lastMeterSequence = meter.sequence;
    return true;
}

bool writeForecast(const LiveSnapshot& sample)
{
    Point point("pv_forecast");
    const bool valid = sample.pid.forecastValid &&
        sample.pid.forecastValidUntil > static_cast<int64_t>(time(nullptr));
    point.addField("valid", valid);
    if (valid) {
        point.addField("todayWh", static_cast<int64_t>(sample.pid.forecastTodayWh));
        point.addField("remainingTodayWh", static_cast<int64_t>(sample.pid.forecastRemainingTodayWh));
        point.addField("tomorrowWh", static_cast<int64_t>(sample.pid.forecastTomorrowWh));
        point.addField("dayAfterTomorrowWh", static_cast<int64_t>(sample.pid.forecastDayAfterTomorrowWh));
    }
    return writePoint(point);
}

bool writeForecastHours()
{
    ForecastSnapshot incoming;
    portENTER_CRITICAL(&forecastMux);
    incoming = latestForecast;
    portEXIT_CRITICAL(&forecastMux);
    if (incoming.sequence != activeForecastSequence) {
        activeForecast = incoming.value;
        activeForecastSequence = incoming.sequence;
        nextForecastHour = 0;
    }
    if (!activeForecastSequence || !activeForecast.valid) return true;

    // At most four HTTP writes per pass; the Influx task remains responsive.
    for (unsigned count = 0; count < 4 && nextForecastHour < activeForecast.hourCount; ++count) {
        const FORECAST_HOUR& hour = activeForecast.hours[nextForecastHour];
        Point point("pv_forecast_hour");
        point.addTag("source", "weather_api");
        point.addField("pvPowerW", static_cast<int64_t>(hour.pvPower));
        point.addField("irradiationWm2", hour.irradiation);
        point.addField("cloudPct", hour.cloud);
        point.addField("temperatureC", hour.temperature);
        point.addField("issuedAtS", static_cast<int64_t>(activeForecast.issuedAt));
        // The point's timestamp is the target interval end. A newer forecast
        // replaces the same hour in Influx; SQLite keeps all forecast versions.
        point.setTime(static_cast<unsigned long long>(hour.end) * 1000000000ULL);
        if (!writePoint(point)) return false;
        ++nextForecastHour;
    }
    return true;
}
} // namespace

uint32_t influx_appliedRevision() { return appliedRevision.load(); }

void influx_recordMeter(const FroniusMeterSample& sample)
{
    portENTER_CRITICAL(&meterMux);
    latestMeter.value = sample;
    latestMeter.receivedAtMs = millis();
    if (++latestMeter.sequence == 0) ++latestMeter.sequence;
    portEXIT_CRITICAL(&meterMux);
}

void influx_recordForecast(const PROGNOSE& forecast)
{
    portENTER_CRITICAL(&forecastMux);
    latestForecast.value = forecast;
    if (++latestForecast.sequence == 0) ++latestForecast.sequence;
    portEXIT_CRITICAL(&forecastMux);
}

void influx_service()
{
    INFLUX_SETUP next{};
    bool nextEnabled = false;
    uint32_t revision = 0;
    if (!appLockConfig(50)) return;
    next = g_app.webSockData.setupData.influxSetup;
    nextEnabled = g_app.webSockData.setupData.influxEnabled;
    revision = setupAppliedRevision();
    appUnlockConfig();

    if (nextEnabled != enabled || memcmp(&next, &config, sizeof(config))) {
        config = next;
        enabled = nextEnabled;
        attempted = false;
        wroteOnce = forecastWritten = energyWritten = false;
        lastEnergySequence = lastMeterSequence = 0;
        activeForecastSequence = 0;
        nextForecastHour = 0;
        setConnected(false);
        if (enabled) {
            client.setConnectionParams(config.influxHost, config.influxOrg,
                                       config.influxBucket, config.influxToken);
            client.setInsecure();
        }
    }
    appliedRevision.store(revision);
    if (!enabled || WiFi.status() != WL_CONNECTED) {
        setConnected(false);
        return;
    }

    const uint32_t now = millis();
    if (!connected) {
        if (attempted && uint32_t(now - lastAttemptMs) < ReconnectIntervalMs) return;
        attempted = true;
        lastAttemptMs = now;
        setConnected(client.validateConnection());
        if (!connected) {
            LOG_WARNING(TAG_INFLUX, "Influx connection failed: %s", client.getLastErrorMessage().c_str());
            return;
        }
    }
    if (!writeForecastHours()) return;
    if (wroteOnce && uint32_t(now - lastWriteMs) < WriteIntervalMs) return;

    LiveSnapshot sample;
    if (!capture(sample)) return;
    if (!writeEnergy(sample) || !writeBoiler(sample) || !writeMeter(sample)) return;
    if (!forecastWritten || uint32_t(now - lastForecastMs) >= ForecastIntervalMs) {
        if (!writeForecast(sample)) return;
        lastForecastMs = now;
        forecastWritten = true;
    }
    lastWriteMs = now;
    wroteOnce = true;
}

#endif // FEATURE_INFLUX
