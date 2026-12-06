#include "ui/RefreshController.h"

namespace ui {

void RefreshController::present(uint32_t crc) {
    ++stats_.frames;
    const bool changed = tracker_.update(crc);
    if (forceFull_) {
        ++stats_.full;
        panel_.refreshFull();
    } else if (changed || retry_) {
        ++stats_.partial;
        panel_.refreshPartial();
    } else {
        ++stats_.skipped;
    }
    forceFull_ = retry_ = false;
}

void RefreshController::invalidate() { retry_ = true; }

} // namespace ui
