#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace client {

inline uint32_t countdownSeconds(std::string_view text) {
    if (text.size() != 8 || text[2] != ':' || text[5] != ':') {
        return 0;
    }
    for (auto part : {text.substr(0, 2), text.substr(3, 2), text.substr(6, 2)}) {
        if (part.find_first_not_of("0123456789") != std::string_view::npos) {
            return 0;
        }
    }
    const uint32_t hours = (text[0] - '0') * 10 + text[1] - '0';
    const uint32_t minutes = (text[3] - '0') * 10 + text[4] - '0';
    const uint32_t seconds = (text[6] - '0') * 10 + text[7] - '0';
    return minutes < 60 && seconds < 60 ? hours * 3600 + minutes * 60 + seconds : 0;
}

struct Countdown {
    uint32_t seconds;
    uint64_t deadline = 0;
    bool expired = false;

    void start(uint64_t now, uint32_t duration) {
        seconds = duration;
        deadline = now + uint64_t(duration) * 1000;
        expired = false;
    }

    void cancel() {
        deadline = 0;
        expired = false;
    }

    bool takeDue(uint64_t now) {
        if (!deadline || deadline > now) {
            return false;
        }
        deadline = 0;
        expired = true;
        return true;
    }

    uint64_t remaining(uint64_t now) const { return deadline > now ? deadline - now : 0; }

    uint32_t limitSleep(uint64_t now, uint32_t duration) const {
        return deadline ? uint32_t(std::min<uint64_t>(remaining(now), duration)) : duration;
    }
};

} // namespace client
