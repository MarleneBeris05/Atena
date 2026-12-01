#pragma once

#include <stdint.h>

class AtenaBattery {
 public:
  void update(int millivolts) {
    if (millivolts < 2500 || millivolts > 4300) {
      filtered_ = 0;
      samples_ = 0;
      return;
    }

    filtered_ = samples_ ? (3 * filtered_ + millivolts + 2) / 4 : millivolts;
    if (samples_ < requiredSamples) ++samples_;
  }

  int percent() const {
    if (samples_ < requiredSamples) return -1;
    constexpr int millivolts[] = {3000, 3300, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
    constexpr int levels[] = {0, 5, 10, 20, 40, 60, 75, 85, 95, 100};
    if (filtered_ <= millivolts[0]) return 0;
    for (int i = 1; i < 10; ++i) {
      if (filtered_ <= millivolts[i]) {
        const int interval = millivolts[i] - millivolts[i - 1];
        const int level = (filtered_ - millivolts[i - 1]) * (levels[i] - levels[i - 1]);
        return levels[i - 1] + (level + interval / 2) / interval;
      }
    }
    return 100;
  }

 private:
  static constexpr uint8_t requiredSamples = 3;
  int filtered_ = 0;
  uint8_t samples_ = 0;
};
