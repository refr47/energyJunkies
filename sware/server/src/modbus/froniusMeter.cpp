#include "froniusMeter.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <ctime>

#include "app_state.h"
#include "debugConsole.h"
#include "energySource.h"
#include "loxoneAsProvider.h"
#include "mqtt.h"
#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
#include "influx.h"
#endif

namespace {
    constexpr uint32_t MqttFieldMaxAgeMs = 120000;

    void setFresh(JsonObject object, const char* name, double value, uint8_t mask, uint8_t bit)
    {
        if (mask & (1U << bit)) object[name] = value;
        else object[name] = nullptr;
    }
}

void FroniusMeterReader::close()
{
    if (modbus_.isConnected(ip_)) modbus_.disconnect(ip_);
    modelBase_ = 0;
}

bool FroniusMeterReader::connect(const char* ip)
{
    IPAddress target;
    LOG_INFO(TAG_FRONIUS_MODBUS, "Fronius meter: connecting to IP %s", ip ? ip : "(null)");
    if (!ip || !target.fromString(ip) || WiFi.status() != WL_CONNECTED) {
        LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: invalid IP address or not connected to WiFi");
        return false;
    }
    if (target != ip_) {
        close();
        ip_ = target;
    }
    modbus_.task();
    if (modbus_.isConnected(ip_)) return true;
    modelBase_ = 0;
    if (modbus_.connect(ip_)) return true;
    LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: Modbus TCP connection failed: %s", ip_.toString().c_str());
    return false;
}

bool FroniusMeterReader::readRegisters(uint16_t address, uint16_t count, uint16_t* out)
{
    if (!modbus_.isConnected(ip_)) {
        LOG_ERROR(TAG_FRONIUS_MODBUS, "Fronius meter: not connected to IP %s", ip_.toString().c_str());
        return false;
    }
    LOG_INFO(TAG_FRONIUS_MODBUS, "Fronius meter: reading %u registers from address %u", count, address);
    Modbus::ResultCode result = Modbus::EX_TIMEOUT;
    const uint16_t tx = modbus_.readHreg(ip_, address, out, count,
        [&result](Modbus::ResultCode code, uint16_t, void*) {
            result = code;
            return true;
        }, FroniusSunSpec::MeterUnitId);
    if (!tx) {
        LOG_ERROR(TAG_FRONIUS_MODBUS, "Fronius meter: failed to initiate register read");
        return false;
    }
    TickType_t pause = pdMS_TO_TICKS(5);
    if (!pause) pause = 1;
    while (modbus_.isTransaction(tx)) {
        modbus_.task();
        if (modbus_.isTransaction(tx)) vTaskDelay(pause);
    }
    if (result != Modbus::EX_SUCCESS) {
        LOG_ERROR(TAG_FRONIUS_MODBUS, "Fronius meter: register %u, count %u failed: 0x%02x",
            address, count, static_cast<unsigned>(result));
        if (static_cast<unsigned>(result) >= 0xE0) close();
        return false;
    }
    return true;
}

bool FroniusMeterReader::discoverMeter()
{
    uint16_t header[FroniusSunSpec::ModelHeaderWords];
    if (!readRegisters(FroniusSunSpec::BaseAddress, FroniusSunSpec::ModelHeaderWords, header)) return false;
    if (header[0] != FroniusSunSpec::SignatureHi || header[1] != FroniusSunSpec::SignatureLo) {
        LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: invalid SunSpec signature %04x %04x",
            header[0], header[1]);
        return false;
    }

    uint32_t address = FroniusSunSpec::BaseAddress + FroniusSunSpec::ModelHeaderWords;
    for (uint16_t i = 0; i < FroniusSunSpec::MaxModels; ++i) {
        if (!readRegisters(static_cast<uint16_t>(address), FroniusSunSpec::ModelHeaderWords, header)) return false;
        const uint16_t model = header[0];
        const uint16_t length = header[1];
        if (model == FroniusSunSpec::ThreePhaseIntSfModel) {
            if (address + FroniusSunSpec::EnergyScale > UINT16_MAX ||
                length + FroniusSunSpec::ModelHeaderWords <= FroniusSunSpec::EnergyScale) {
                LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: model 203 at %u has invalid length %u",
                    static_cast<unsigned>(address), length);
                return false;
            }
            modelBase_ = static_cast<uint16_t>(address);
            LOG_INFO(TAG_FRONIUS_MODBUS, "Fronius meter: model 203 at %u, length %u",
                modelBase_, length);
            return true;
        }
        if (model == FroniusSunSpec::EndModel || !length ||
            address + FroniusSunSpec::ModelHeaderWords + length > UINT16_MAX) break;
        address += FroniusSunSpec::ModelHeaderWords + length;
    }
    LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: SunSpec model 203 not found on unit 200");
    return false;
}

bool FroniusMeterReader::read(const char* ip, FroniusMeterSample& sample)
{
    if (!connect(ip)) return false;
    if (!modelBase_ && !discoverMeter()) return false;

    uint16_t currents[FroniusSunSpec::CurrentBlockWords]{};
    uint16_t energy[FroniusSunSpec::EnergyBlockWords]{};
    if (!readRegisters(modelBase_ + FroniusSunSpec::CurrentL1,
        FroniusSunSpec::CurrentBlockWords, currents) ||
        !readRegisters(modelBase_ + FroniusSunSpec::ExportWh,
            FroniusSunSpec::EnergyBlockWords, energy)) return false;

    if (decodeFroniusMeter203(currents, energy, sample)) return true;
    LOG_WARNING(TAG_FRONIUS_MODBUS,
        "Fronius meter: invalid model 203 values: current_sf=0x%04x energy_sf=0x%04x export=0x%04x%04x import=0x%04x%04x",
        currents[FroniusSunSpec::CurrentScale - FroniusSunSpec::CurrentL1],
        energy[FroniusSunSpec::EnergyScale - FroniusSunSpec::ExportWh],
        energy[0], energy[1],
        energy[FroniusSunSpec::ImportWh - FroniusSunSpec::ExportWh],
        energy[FroniusSunSpec::ImportWh - FroniusSunSpec::ExportWh + 1]);
    return false;
}

void froniusMeterPoll()
{
#if defined(FEATURE_MQTT) && defined(LOXONE_API)
    static FroniusMeterReader reader;
    char inverterIp[INET_ADDRSTRLEN + 1]{};
    bool enabled = false;
    if (!appLockConfig(50)) {
        LOG_WARNING(TAG_FRONIUS_MODBUS, "Fronius meter: failed to lock config for reading inverter IP");
        return;
    }
    const auto& setup = g_app.webSockData.setupData;
    enabled = setup.froniusModbusEnabled && setup.mqttEnabled;
    strlcpy(inverterIp, setup.inverter, sizeof(inverterIp));
    appUnlockConfig();

    EnergySource* source = g_activeSource.load();
    if (!enabled || !source || source->type() != EnergySourceType::SOURCE_LOXONE) {
        reader.close();
        return;
    }

    FroniusMeterSample meter{};
    if (!reader.read(inverterIp, meter)) return;
#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
    influx_recordMeter(meter);
#endif

    ENERGY_STATE mqttValues{};
    uint8_t freshMask = 0;
    if (!static_cast<LoxoneAsProvider*>(source)->freshSnapshot(mqttValues, freshMask, MqttFieldMaxAgeMs))
        freshMask = 0;

    JsonDocument doc;
    if (time(nullptr) >= 1704067200) doc["ts"] = static_cast<int64_t>(time(nullptr));
    else doc["ts"] = nullptr;
    doc["import_wh"] = meter.importWh;
    doc["export_wh"] = meter.exportWh;
    JsonArray phases = doc["current_a"].to<JsonArray>();
    for (unsigned i = 0; i < 3; ++i) {
        if (meter.currentValidMask & (1U << i)) phases.add(meter.currentA[i]);
        else phases.add(nullptr);
    }
    doc["mqtt_mask"] = freshMask;
    JsonObject mqtt = doc["mqtt"].to<JsonObject>();
    setFresh(mqtt, "grid_w", mqttValues.p_grid, freshMask, 0);
    setFresh(mqtt, "load_w", mqttValues.p_load, freshMask, 1);
    setFresh(mqtt, "pv_w", mqttValues.p_pv, freshMask, 2);
    setFresh(mqtt, "battery_w", mqttValues.p_akku, freshMask, 3);
    setFresh(mqtt, "soc_pct", mqttValues.soc, freshMask, 4);
    char payload[384];
    const size_t bytes = serializeJson(doc, payload, sizeof(payload));
    if (!bytes || bytes >= sizeof(payload) - 1 || doc.overflowed() ||
        !mqtt_publish(MqttTopicId::FroniusTelemetry, payload)) {
        LOG_ERROR(TAG_FRONIUS_MODBUS, "Fronius meter: telemetry publish queue unavailable");
    } else {
        LOG_INFO(TAG_FRONIUS_MODBUS, "Fronius meter: telemetry queued, %u bytes", static_cast<unsigned>(bytes));
    }

#endif
}
