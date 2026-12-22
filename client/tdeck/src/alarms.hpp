#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>

namespace client {

constexpr std::time_t earliestAlarmClock = 1672531200;

struct DailyAlarm {
    uint16_t minute = 420;
    bool enabled = false;
    int lastDay = -1;
};

class DailyAlarms {
public:
    std::array<DailyAlarm, 3> alarms { };

    void invalidate() { sampledAt_ = -1; }

    bool takeDue(std::time_t now) {
        sample(now);
        if (!due_) {
            return false;
        }
        for (size_t i = 0; i < alarms.size(); ++i) {
            if (due_ & (1u << i)) {
                alarms[i].lastDay = day_;
            }
        }
        invalidate();
        return true;
    }

    uint32_t limitSleep(std::time_t now, uint32_t duration) {
        sample(now);
        if (due_) {
            return 0;
        }
        if (next_ > now) {
            const auto delay = uint64_t(next_ - now) * 1000;
            if (delay < duration) {
                return uint32_t(delay);
            }
        }
        return duration;
    }

private:
    std::time_t sampledAt_ = -1;
    std::time_t next_ = 0;
    int day_ = -1;
    unsigned due_ = 0;

    void sample(std::time_t now) {
        if (now == sampledAt_) {
            return;
        }
        sampledAt_ = now;
        next_ = 0;
        due_  = 0;
        std::tm today {};
        if (now < earliestAlarmClock || !localtime_r(&now, &today)) {
            return;
        }
        day_ = today.tm_year * 366 + today.tm_yday;
        for (size_t i = 0; i < alarms.size(); ++i) {
            const auto& alarm = alarms[i];
            if (!alarm.enabled) {
                continue;
            }
            auto local = today;
            local.tm_hour = alarm.minute / 60;
            local.tm_min = alarm.minute % 60;
            local.tm_sec = 0;
            local.tm_isdst = -1;
            auto when = std::mktime(&local);
            if (alarm.lastDay != day_ && when >= earliestAlarmClock && when <= now && now - when < 60) {
                due_ |= 1u << i;
                continue;
            }
            if (alarm.lastDay == day_ || when <= now) {
                // Rebuild tomorrow from the requested wall time, including on DST days.
                local = today;
                ++local.tm_mday;
                local.tm_hour = alarm.minute / 60;
                local.tm_min = alarm.minute % 60;
                local.tm_sec = 0;
                local.tm_isdst = -1;
                when = std::mktime(&local);
            }
            if (when > now && (!next_ || when < next_)) {
                next_ = when;
            }
        }
    }
};

} // namespace client
