#include "modbus/froniusMeterModel.h"

#include <cassert>
#include <cmath>

int main()
{
    uint16_t currents[FroniusSunSpec::CurrentBlockWords] = {123, 45, 67, 0xFFFF}; // 12.3, 4.5, 6.7 A
    uint16_t energy[FroniusSunSpec::EnergyBlockWords] = {};
    energy[0] = 0x0001; energy[1] = 0x86A0; // Export: 100000 raw
    energy[FroniusSunSpec::ImportWh - FroniusSunSpec::ExportWh] = 0x0003;
    energy[FroniusSunSpec::ImportWh - FroniusSunSpec::ExportWh + 1] = 0x0D40; // Import: 200000 raw
    energy[FroniusSunSpec::EnergyScale - FroniusSunSpec::ExportWh] = 0;
    FroniusMeterSample sample{};
    assert(decodeFroniusMeter203(currents, energy, sample));
    assert(std::fabs(sample.currentA[0] - 12.3) < 0.0001);
    assert(std::fabs(sample.currentA[1] - 4.5) < 0.0001);
    assert(std::fabs(sample.currentA[2] - 6.7) < 0.0001);
    assert(sample.exportWh == 100000 && sample.importWh == 200000);

    currents[0] = 0x8000;
    assert(!decodeFroniusMeter203(currents, energy, sample));
    currents[0] = 123;
    energy[0] = energy[1] = 0xFFFF;
    assert(!decodeFroniusMeter203(currents, energy, sample));
}
