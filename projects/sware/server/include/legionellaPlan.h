#pragma once

#include "heatingPlan.h"
#include <algorithm>
#include <cmath>
#include <stdint.h>
#include <time.h>

struct LegionellaSchedule {
    const char *status = "disabled";
    int64_t dueAt = 0;
    int64_t startAt = 0;
    uint32_t estimatedSeconds = 0;
    bool due = false;
    bool startNow = false;
};

// Compute local window boundaries from the date of the due time. mktime
// handles timezone and daylight-saving transitions of the configured ESP TZ.
inline time_t legionellaWindowBoundary(time_t due, int dayOffset,
                                       unsigned minute, bool nextDay) {
    struct tm local;
    if (!localtime_r(&due, &local)) return 0;
    local.tm_mday += dayOffset + (nextDay ? 1 : 0);
    local.tm_hour = minute / 60;
    local.tm_min = minute % 60;
    local.tm_sec = 0;
    local.tm_isdst = -1;
    return mktime(&local);
}

inline LegionellaSchedule evaluateLegionellaSchedule(
    const HeatingPlanConfig &plan, time_t now, int64_t lastSuccess,
    unsigned long intervalHours, int currentC, int targetC, int heaterW) {
    LegionellaSchedule s;
    if (!intervalHours || targetC <= 0) return s;
    if (currentC < 0) { s.status = "sensorInvalid"; return s; }
    if (now < 1704067200) { s.status = "timeInvalid"; return s; }

    s.dueAt = lastSuccess > 0 ? lastSuccess + int64_t(intervalHours) * 3600 : now;
    const double requiredWh = std::max(0, targetC - currentC) *
        double(plan.boilerLiters) * 1.163;
    s.estimatedSeconds = static_cast<uint32_t>(std::ceil(
        requiredWh * 3600.0 * 1.2 / std::max(1, heaterW)));
    const int64_t latestStart = s.dueAt - s.estimatedSeconds;
    s.startAt = latestStart;

    if (plan.enabled && s.dueAt > now && plan.startMinute != plan.endMinute) {
        // Prefer the latest window in which the estimated cycle can finish
        // before the due time. If none fits, use the absolute latest start.
        int64_t preferred = 0;
        for (int day = -2; day <= 0; ++day) {
            const time_t begin = legionellaWindowBoundary(s.dueAt, day, plan.startMinute, false);
            const time_t end = legionellaWindowBoundary(s.dueAt, day, plan.endMinute,
                plan.startMinute > plan.endMinute);
            const int64_t finish = std::min<int64_t>(end, s.dueAt);
            const int64_t candidate = finish - s.estimatedSeconds;
            if (begin > 0 && candidate >= begin && candidate > preferred)
                preferred = candidate;
        }
        if (preferred > 0) s.startAt = preferred;
    }
    s.due = now >= s.dueAt;
    s.startNow = now >= s.startAt;
    s.status = s.startNow ? (s.due ? "due" : "start") : "scheduled";
    return s;
}
