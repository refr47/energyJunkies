#pragma once

#include <Arduino.h>
#include <ModbusIP_ESP8266.h>
#include "froniusMeterModel.h"

class FroniusMeterReader {
public:
    bool read(const char *ip, FroniusMeterSample &sample);
    void close();

private:
    bool connect(const char *ip);
    bool readRegisters(uint16_t address, uint16_t count, uint16_t *out);
    bool discoverMeter();

    ModbusIP modbus_;
    IPAddress ip_;
    uint16_t modelBase_ = 0;
};

// Called only by the optional Fronius telemetry task, never by EnergySource::read.
void froniusMeterPoll();
