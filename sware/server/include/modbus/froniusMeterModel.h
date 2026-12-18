#pragma once

#include <cstdint>

namespace FroniusSunSpec {
constexpr uint16_t BaseAddress = 40000; // Wire address of SunSpec signature (40001 notation).
constexpr uint16_t SignatureHi = 0x5375;
constexpr uint16_t SignatureLo = 0x6E53;
constexpr uint16_t EndModel = 0xFFFF;
constexpr uint16_t ThreePhaseIntSfModel = 203;
constexpr uint8_t MeterUnitId = 200;
constexpr uint16_t ModelHeaderWords = 2;
constexpr uint16_t MaxModels = 32;

// Zero-based offsets from the model ID register in SunSpec model 203.
constexpr uint16_t CurrentL1 = 3;
constexpr uint16_t CurrentL2 = 4;
constexpr uint16_t CurrentL3 = 5;
constexpr uint16_t CurrentScale = 6;
constexpr uint16_t ExportWh = 38;
constexpr uint16_t ImportWh = 46;
constexpr uint16_t EnergyScale = 54;
constexpr uint16_t CurrentBlockWords = CurrentScale - CurrentL1 + 1;
constexpr uint16_t EnergyBlockWords = EnergyScale - ExportWh + 1;
}

struct FroniusMeterSample {
    double importWh = 0;
    double exportWh = 0;
    double currentA[3]{};
    uint8_t currentValidMask = 0;
};

bool decodeFroniusMeter203(const uint16_t (&currents)[FroniusSunSpec::CurrentBlockWords],
                           const uint16_t (&energy)[FroniusSunSpec::EnergyBlockWords],
                           FroniusMeterSample &sample);
