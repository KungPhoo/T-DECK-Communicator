#include "apps.hpp"
#include "app_runtime.hpp"
#include "../countdown.hpp"
#include <array>
#include <cstdio>
#include <esp_timer.h>

namespace client {
namespace {

std::array<Countdown, 3> timers {{ {300}, {600}, {900} }};

uint64_t timerClock() { return uint64_t(esp_timer_get_time()) / 1000; }

std::string durationText(uint32_t seconds) {
    char text[16];
    std::snprintf(text, sizeof(text), "%02u:%02u:%02u",
                  unsigned(seconds / 3600), unsigned(seconds / 60 % 60), unsigned(seconds % 60));
    return text;
}

std::string timerStatus(const Countdown& timer, uint64_t now) {
    if (timer.deadline) {
        return "Remaining " + durationText(uint32_t((timer.remaining(now) + 999) / 1000));
    }
    return timer.expired ? "Expired" : "Ready";
}

} // namespace

void openTimers() {
    pushView(View::Timers);
    const auto now = timerClock();
    for (size_t i = 0; i < timers.size(); ++i) {
        const auto id = std::to_string(i + 1);
        const auto& timer = timers[i];
        add('g', { "Timer " + id });
        add('T', { timerStatus(timer, now) });
        field('i', "Duration (HH:MM:SS)", "duration" + id, durationText(timer.seconds));
        act("start" + id, "Start " + id);
        act("cancel" + id, "Cancel " + id);
        br();
    }
    page.layout();
}

void refreshTimers(bool force) {
    if (view != View::Timers || kbdLocked || editing || dialogShowing() || callVisible()) {
        return;
    }
    const auto now = timerClock();
    static uint64_t lastRefresh = 0;
    if (!force && now - lastRefresh < 250) {
        return;
    }
    lastRefresh = now;
    size_t i = 0;
    bool changed = false;
    for (auto& record : page.records) {
        if (record.op == 'T') {
            auto text = timerStatus(timers[i++], now);
            if (record.args[0] != text) {
                record.args[0] = std::move(text);
                changed = true;
            }
        }
    }
    if (changed) {
        page.layout();
        dirty = true;
    }
}

void timerAction(const std::string& target) {
    const bool start = target.size() == 6 && target.compare(0, 5, "start") == 0;
    const bool cancel = target.size() == 7 && target.compare(0, 6, "cancel") == 0;
    if ((!start && !cancel) || target.back() < '1' || size_t(target.back() - '1') >= timers.size()) {
        return;
    }
    const auto id = target.back();
    auto& timer = timers[size_t(id - '1')];
    if (start) {
        const auto duration = countdownSeconds(page.values[std::string("duration") + id]);
        if (!duration) {
            say("Enter a duration in HH:MM:SS");
            return;
        }
        timer.start(timerClock(), duration);
    } else {
        timer.cancel();
    }
    say("");
    refreshTimers(true);
}

bool takeDueTimer() {
    const auto now = timerClock();
    bool expired = false;
    for (auto& timer : timers) {
        expired |= timer.takeDue(now);
    }
    return expired;
}

uint32_t timerSleepLimit(uint32_t duration) {
    const auto now = timerClock();
    for (const auto& timer : timers) {
        duration = timer.limitSleep(now, duration);
    }
    return duration;
}

} // namespace client
