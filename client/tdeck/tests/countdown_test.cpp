#include "../src/countdown.hpp"
#include <cassert>

int main() {
    using client::countdownSeconds;
    assert(countdownSeconds("00:00:01") == 1);
    assert(countdownSeconds("01:02:05") == 3725);
    assert(countdownSeconds("99:59:59") == 359999);
    assert(!countdownSeconds("00:00:00"));
    assert(!countdownSeconds("00:60:00"));
    assert(!countdownSeconds("00:00:60"));
    assert(!countdownSeconds("00:0A:13"));
    assert(!countdownSeconds("0:00:00"));

    client::Countdown timer {300};
    constexpr uint64_t start = (uint64_t(1) << 32) - 1000;
    timer.start(start, 5);
    assert(timer.limitSleep(start, 60000) == 5000);
    assert(timer.remaining(start + 3500) == 1500);
    assert(!timer.takeDue(start + 4999));
    assert(timer.limitSleep(start + 5000, 60000) == 0);
    assert(timer.takeDue(start + 5000) && timer.expired);
    assert(!timer.takeDue(start + 5001));
    assert(timer.limitSleep(start + 5001, 60000) == 60000);

    timer.start(start + 5001, 10);
    assert(timer.seconds == 10 && !timer.expired);
    assert(timer.remaining(start + 6000) == 9001);
    timer.start(start + 6000, 10);
    assert(timer.remaining(start + 6000) == 10000);
    timer.cancel();
    assert(!timer.takeDue(start + 30000) && !timer.expired);
}
