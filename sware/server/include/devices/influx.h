#pragma once

#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
#include "froniusMeterModel.h"
#include "weather.h"

void influx_service();
void influx_recordMeter(const FroniusMeterSample& sample);
void influx_recordForecast(const PROGNOSE& forecast);
uint32_t influx_appliedRevision();
#endif
