#include "../src/alarms.hpp"
#include <cassert>
#include <cstdlib>

static std::time_t localTime(int year, int month, int day, int hour, int minute, int second = 0) {
    std::tm local {};
    local.tm_year  = year - 1900;
    local.tm_mon   = month - 1;
    local.tm_mday  = day;
    local.tm_hour  = hour;
    local.tm_min   = minute;
    local.tm_sec   = second;
    local.tm_isdst = -1;
    return std::mktime(&local);
}

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    client::DailyAlarms alarms;
    const auto morning = localTime(2026, 12, 22, 7, 0);
    assert(alarms.limitSleep(morning - 7, 60000) == 60000);
    alarms.alarms[0] = { 7 * 60, true };
    alarms.alarms[1] = { 7 * 60, true };
    alarms.alarms[2] = { 7 * 60 + 1, true };
    alarms.invalidate();
    assert(!alarms.takeDue(100));
    assert(alarms.limitSleep(morning - 7, 60000) == 7000);
    assert(!alarms.takeDue(morning - 1));
    assert(alarms.limitSleep(morning, 60000) == 0);
    assert(alarms.takeDue(morning));
    assert(!alarms.takeDue(morning));
    assert(!alarms.takeDue(morning + 10));
    assert(alarms.limitSleep(morning + 55, 60000) == 5000);
    assert(alarms.takeDue(morning + 65));
    assert(alarms.takeDue(localTime(2026, 12, 23, 7, 0)));

    client::DailyAlarms afterClockSet;
    afterClockSet.alarms[0] = { 7 * 60, true };
    assert(!afterClockSet.takeDue(morning + 3600));

    client::DailyAlarms spring;
    spring.alarms[0] = { 7 * 60, true };
    const auto beforeChange = localTime(2026, 3, 28, 8, 0);
    assert(spring.limitSleep(beforeChange, 86400000) == 22 * 3600000);
    assert(spring.takeDue(localTime(2026, 3, 29, 7, 0)));
}
