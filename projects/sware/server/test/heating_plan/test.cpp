#include "heatingPlan.h"
#include "legionellaPlan.h"
#include <cassert>
#include <cstdlib>

static time_t localAt(int day, int hour, int minute) {
    struct tm value{};
    value.tm_year = 126; value.tm_mon = 10; value.tm_mday = day;
    value.tm_hour = hour; value.tm_min = minute; value.tm_isdst = -1;
    return mktime(&value);
}

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    HeatingPlanConfig c;
    assert(!heatingWindow(c, localAt(9, 22, 0)));
    assert(heatingPlanNeedsPolling(c, localAt(9, 23, 0), 4, true, 5));
    assert(!heatingPlanNeedsPolling(c, localAt(9, 23, 0), 5, true, 5));
    c.enabled = true;
    c.startMinute = 21 * 60;
    c.endMinute = 6 * 60;
    c.evenDistribution = false;
    time_t end = 0;
    assert(heatingWindow(c, localAt(9, 22, 0), &end));
    assert(end == localAt(10, 6, 0));
    assert(heatingWindow(c, localAt(10, 5, 59)));
    assert(!heatingWindow(c, localAt(10, 6, 0)));
    assert(!heatingWindow(c, localAt(9, 20, 59)));
    assert(heatingPlanNeedsPolling(c, localAt(9, 23, 30), 40, false));
    assert(heatingPlanNeedsPolling(c, localAt(9, 12, 0), 1, true));
    assert(!heatingPlanNeedsPolling(c, localAt(9, 12, 0), 1, false));
    auto outside = evaluateHeatingPlan(c, localAt(9, 12, 0), 20, 45, 4500, 4500, true);
    assert(!outside.requestHeat && !outside.windowActive);
    auto emergency = evaluateHeatingPlan(c, localAt(9, 12, 0), 1, 45, 4500, 0, false);
    assert(emergency.requestHeat && emergency.emergency);
    auto waiting = evaluateHeatingPlan(c, localAt(9, 21, 0), 20, 45, 4500, 0, true);
    assert(waiting.requiredWh > 5800 && waiting.requiredWh < 5900);
    assert(!waiting.requestHeat && waiting.status[0] == 'w');
    auto deadline = evaluateHeatingPlan(c, end - 30, 20, 45, 4500, 0, true);
    assert(deadline.requestHeat && deadline.windowActive);
    auto target = evaluateHeatingPlan(c, localAt(9, 22, 0), 45, 45, 4500, 0, true);
    assert(!target.requestHeat && target.requiredWh == 0);
    c.startMinute = 10 * 60;
    c.endMinute = 16 * 60;
    c.evenDistribution = true;
    c.maxPowerW = 1800;
    auto day = evaluateHeatingPlan(c, localAt(9, 10, 0), 40, 45, 4500, 0, false);
    assert(day.requestHeat && day.plannedPowerW > 0 && day.plannedPowerW <= 1800);
    auto late = evaluateHeatingPlan(c, localAt(9, 15, 30), 40, 45, 4500, 0, false);
    assert(late.plannedPowerW >= day.plannedPowerW);
    assert(!evaluateHeatingPlan(c, localAt(9, 16, 0), 40, 45, 4500, 0, false).requestHeat);

    c.boilerLiters = 200;
    const time_t lastSuccess = localAt(9, 15, 30);
    const auto scheduled = evaluateLegionellaSchedule(c, localAt(16, 13, 0),
        lastSuccess, 168, 40, 65, 4500);
    assert(scheduled.dueAt == localAt(16, 15, 30));
    assert(scheduled.startAt >= localAt(16, 10, 0));
    assert(scheduled.startAt < scheduled.dueAt && !scheduled.startNow);
    const auto starting = evaluateLegionellaSchedule(c, scheduled.startAt,
        lastSuccess, 168, 40, 65, 4500);
    assert(starting.startNow && !starting.due);
    const auto due = evaluateLegionellaSchedule(c, scheduled.dueAt,
        lastSuccess, 168, 40, 65, 4500);
    assert(due.startNow && due.due);
    const auto immediate = evaluateLegionellaSchedule(c, localAt(9, 9, 0),
        0, 168, 40, 65, 4500);
    assert(immediate.startNow && immediate.due);
    const auto beforeWindow = evaluateLegionellaSchedule(c, localAt(16, 8, 0),
        localAt(9, 9, 0), 168, 40, 65, 4500);
    assert(beforeWindow.startAt < beforeWindow.dueAt && beforeWindow.startNow);
    const auto disabled = evaluateLegionellaSchedule(c, localAt(9, 10, 0),
        lastSuccess, 0, 40, 65, 4500);
    assert(!disabled.startNow && disabled.dueAt == 0);
}
