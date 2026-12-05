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
    ui::RefreshController refresh(panel, { 8, 1000 });
    refresh.present(1, 0);
    refresh.present(1, 2000);
    assert(panel.full == 1 && panel.partial == 0);

    refresh.present(2, 2001);
    assert(panel.full == 2);
    refresh.setViewsOnly(true);
    refresh.present(2, 3002);
    refresh.present(3, 3003);
    assert(panel.full == 2 && panel.partial == 1);
    refresh.setViewsOnly(true);
    refresh.present(4, 3004);
    assert(panel.full == 3);

    // A panel timeout invalidates the known image even if the pixels match.
    refresh.invalidate();
    refresh.present(4, 3005);
    assert(panel.full == 4);
}
