#include "froniusMeterModel.h"

#include <cmath>

namespace {
constexpr int16_t MaxScaleMagnitude = 10;
constexpr uint16_t UnavailableInt16 = 0x8000;
constexpr uint32_t UnavailableAcc32 = 0xFFFFFFFFUL;

uint32_t acc32(const uint16_t *words)
{
    return (uint32_t(words[0]) << 16) | words[1];
}

bool scaleValid(uint16_t raw)
{
    const int16_t exponent = static_cast<int16_t>(raw);
    return exponent >= -MaxScaleMagnitude && exponent <= MaxScaleMagnitude;
}
}

bool decodeFroniusMeter203(const uint16_t (&currents)[FroniusSunSpec::CurrentBlockWords],
                           const uint16_t (&energy)[FroniusSunSpec::EnergyBlockWords],
                           FroniusMeterSample &sample)
{
    const uint16_t currentSfRaw = currents[FroniusSunSpec::CurrentScale - FroniusSunSpec::CurrentL1];
    const uint16_t energySfRaw = energy[FroniusSunSpec::EnergyScale - FroniusSunSpec::ExportWh];
    const uint32_t exported = acc32(energy);
    const uint32_t imported = acc32(energy + FroniusSunSpec::ImportWh - FroniusSunSpec::ExportWh);
    if (!scaleValid(currentSfRaw) || !scaleValid(energySfRaw) ||
        exported == UnavailableAcc32 || imported == UnavailableAcc32) return false;
    const double currentFactor = std::pow(10.0, static_cast<int16_t>(currentSfRaw));
    const double energyFactor = std::pow(10.0, static_cast<int16_t>(energySfRaw));
    FroniusMeterSample next{};
    for (unsigned i = 0; i < 3; ++i) {
        if (currents[i] == UnavailableInt16) continue;
        next.currentA[i] = static_cast<int16_t>(currents[i]) * currentFactor;
        if (!std::isfinite(next.currentA[i])) continue;
        next.currentValidMask |= 1U << i;
    }
    next.exportWh = exported * energyFactor;
    next.importWh = imported * energyFactor;
    if (!std::isfinite(next.importWh) || !std::isfinite(next.exportWh)) return false;
    sample = next;
    return true;
}
