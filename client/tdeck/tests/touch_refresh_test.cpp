#include "board/Cst66xx.h"
#include "ui/RefreshController.h"
#include <array>
#include <cassert>

class CountingPanel : public ui::Panel {
public:
    void refreshFull() override { ++full; }
    void refreshPartial() override { ++partial; }
    int full = 0, partial = 0;
};

int main() {
    CountingPanel panel;
    ui::RefreshController refresh(panel);
    board::TouchDecoder decoder;
    auto feed = [&](std::array<uint8_t, 9> bytes, bool valid = true) {
        const auto count = (bytes[3] >> 4) + (bytes[3] & 15);
        const uint16_t sum = board::cst66xx::checksum(bytes.data() + 4, count ? 5 : 0);
        bytes[0] = uint8_t(sum) ^ (valid ? 0 : 1);
        bytes[1] = uint8_t(sum >> 8);
        ui::Input input;
        const auto report = board::cst66xx::parseReport(bytes.data(), bytes.size());
        const bool action = decoder.decode(report, input);
        if (action && input.kind == ui::Input::Kind::Touch) {
            refresh.requestFullRefresh();
        }
        refresh.present(1);
        return action;
    };

    const std::array<uint8_t, 9> down {0, 0, 0xff, 1, 120, 100, 25, 0, 0x10};
    const std::array<uint8_t, 9> up {0, 0, 0xff, 1, 120, 100, 0, 0, 0};
    const std::array<uint8_t, 9> idle {0, 0, 0xff, 0, 0, 0, 0, 0, 0};
    const std::array<uint8_t, 9> key {0, 0, 0xff, 0x10, 0, 0, 0, 0, 0x11};

    for (int i = 0; i < 10; ++i) {
        assert(!feed(down, false));
        assert(!feed(idle, false));
    }
    assert(panel.full == 0 && panel.partial == 1);

    auto outOfBounds = down;
    outOfBounds[4] = 250;
    assert(!feed(outOfBounds));
    auto truncated = down;
    truncated[3] = 2;
    assert(!feed(truncated));

    assert(feed(down));
    assert(!feed(up, false));
    assert(!feed(idle, false));
    assert(!feed(down)); // A corrupted release must not rearm the refresh.
    assert(feed(key));   // The separate touch buttons still work.
    assert(!feed(down)); // A key report does not lift the finger.
    assert(panel.full == 1);

    assert(!feed(up));
    assert(feed(down));
    assert(!feed(idle));
    assert(feed(down));
    assert(panel.full == 3 && panel.partial == 1);
}
