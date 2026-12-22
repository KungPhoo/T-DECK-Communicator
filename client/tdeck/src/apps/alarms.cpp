#include "apps.hpp"
#include "app_runtime.hpp"
#include "../alarms.hpp"
#include <Preferences.h>
#include <cstdio>
#include <sys/time.h>

namespace client {
namespace {

DailyAlarms schedule;
constexpr const char* alarmKey = "daily_alarms";
constexpr unsigned bitsPerAlarm = 12;

std::string timeText(unsigned minute) {
    char text[6];
    std::snprintf(text, sizeof(text), "%02u:%02u", minute / 60, minute % 60);
    return text;
}

int parseTime(const std::string& value) {
    if (value.size() != 5 || value[2] != ':'
        || value.find_first_not_of("0123456789", 0) != 2
        || value.find_first_not_of("0123456789", 3) != std::string::npos) {
        return -1;
    }
    const int hour = (value[0] - '0') * 10 + value[1] - '0';
    const int minute = (value[3] - '0') * 10 + value[4] - '0';
    return hour < 24 && minute < 60 ? hour * 60 + minute : -1;
}

void saveAlarms() {
    auto updated = schedule.alarms;
    uint64_t packed = 0;
    for (size_t i = 0; i < updated.size(); ++i) {
        const auto id = std::to_string(i + 1);
        const int minute = parseTime(page.values["time" + id]);
        const bool armed = page.values.count("enabled" + id);
        if (minute < 0 && armed) {
            say("Set a time for alarm " + id);
            return;
        }
        auto& alarm = updated[i];
        if (minute >= 0 && alarm.minute != minute) {
            alarm.minute = uint16_t(minute);
            alarm.lastDay = -1;
        }
        alarm.enabled = armed;
        packed |= uint64_t(alarm.minute | (armed ? 0x800 : 0)) << (i * bitsPerAlarm);
    }
    if (prefs.putULong64(alarmKey, packed) != sizeof(packed)) {
        say("Could not save alarms");
        return;
    }
    schedule.alarms = updated;
    resetAlarmSchedule();
    alarmsPage();
}

void openAlarmClock() {
    pushView(View::AlarmClock);
    add('g', { "Set local clock" });
    const auto now = time(nullptr);
    std::tm local {};
    char date[16] = {};
    char clock[8] = {};
    if (now >= earliestAlarmClock && localtime_r(&now, &local)) {
        std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
        std::strftime(clock, sizeof(clock), "%H:%M", &local);
    }
    field('d', "Date", "date", date);
    field('t', "Time", "time", clock);
    act("clock-save", "Set clock");
    page.layout();
}

void saveAlarmClock() {
    const auto& date = page.values["date"];
    const int minute = parseTime(page.values["time"]);
    int year, month, day;
    if (minute < 0 || date.size() != 10
        || std::sscanf(date.c_str(), "%4d-%2d-%2d", &year, &month, &day) != 3) {
        say("Enter a valid local date and time");
        return;
    }
    std::tm local {};
    local.tm_year  = year - 1900;
    local.tm_mon   = month - 1;
    local.tm_mday  = day;
    local.tm_hour  = minute / 60;
    local.tm_min   = minute % 60;
    local.tm_isdst = -1;
    const auto stamp = std::mktime(&local);
    if (stamp < earliestAlarmClock || local.tm_year != year - 1900 || local.tm_mon != month - 1
        || local.tm_mday != day || local.tm_hour != minute / 60 || local.tm_min != minute % 60) {
        say("Enter a valid local date and time");
        return;
    }
    const timeval clock { stamp, 0 };
    if (settimeofday(&clock, nullptr) != 0) {
        say("Could not set the clock");
        return;
    }
    resetAlarmSchedule();
    backView();
}

} // namespace

void loadAlarms() {
    auto packed = prefs.getULong64(alarmKey, UINT64_MAX);
    if (packed == UINT64_MAX) {
        return;
    }
    for (auto& alarm : schedule.alarms) {
        const auto minute = uint16_t(packed & 0x7ff);
        if (minute < 24 * 60) {
            alarm.minute = minute;
            alarm.enabled = packed & 0x800;
        }
        packed >>= bitsPerAlarm;
    }
    resetAlarmSchedule();
}

void resetAlarmSchedule() { schedule.invalidate(); }
bool takeDueAlarm() { return schedule.takeDue(time(nullptr)); }
uint32_t alarmSleepLimit(uint32_t duration) { return schedule.limitSleep(time(nullptr), duration); }

void alarmsPage() {
    beginView(View::Alarms);
    add('g', { "Daily alarms" });
    act("save", "Save alarms");
    act("clock", "Set local clock");
    br();
    for (size_t i = 0; i < schedule.alarms.size(); ++i) {
        const auto id = std::to_string(i + 1);
        const auto& alarm = schedule.alarms[i];
        field('t', "Alarm " + id, "time" + id, timeText(alarm.minute));
        field('b', "Enable " + id, "enabled" + id, alarm.enabled ? "1" : "0");
    }
    page.layout();
    if (time(nullptr) < earliestAlarmClock) {
        say("Set the clock before using alarms");
    }
}

void alarmAction(const std::string& target) {
    if (target == "save") {
        saveAlarms();
    } else if (target == "clock") {
        openAlarmClock();
    } else if (target == "clock-save") {
        saveAlarmClock();
    }
}

} // namespace client
