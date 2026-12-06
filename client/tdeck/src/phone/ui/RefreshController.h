#pragma once

// A manual refresh clears ghosting. Other changed frames use the partial waveform.

#include <cstdint>

#include "ui/FrameTracker.h"

namespace ui {

// What the panel can be told to do once the picture is in its memory.
class Panel {
public:
  virtual ~Panel() = default;
  virtual void refreshPartial() = 0;
  virtual void refreshFull() = 0;
};

class RefreshController {
public:
  struct Stats {
    uint32_t frames = 0;  // frames presented
    uint32_t skipped = 0; // no refresh: the picture was the one on the panel
    uint32_t partial = 0;
    uint32_t full = 0;
  };

  explicit RefreshController(Panel& panel)
      : panel_(panel) { }

  void present(uint32_t crc);

  // Retry a failed update even when the frame checksum is unchanged.
  void invalidate();
  void requestFullRefresh() { forceFull_ = true; }

  const Stats &stats() const { return stats_; }
  const FrameTracker &tracker() const { return tracker_; }

private:
  Panel &panel_;
  FrameTracker tracker_;
  Stats stats_;
  bool retry_     = false;
  bool forceFull_ = false;
};

} // namespace ui
