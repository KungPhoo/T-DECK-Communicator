#include "ui/RefreshController.h"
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
    refresh.present(1);
    refresh.present(1);
    assert(panel.full == 0 && panel.partial == 1);
    for (unsigned crc = 2; crc <= 20; ++crc) {
        refresh.present(crc);
    }
    assert(panel.full == 0 && panel.partial == 20);
    refresh.requestFullRefresh();
    refresh.present(20);
    refresh.present(20);
    assert(panel.full == 1 && panel.partial == 20);
    refresh.invalidate();
    refresh.present(20);
    assert(panel.full == 1 && panel.partial == 21);
}
