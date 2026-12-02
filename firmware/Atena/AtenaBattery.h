#pragma once

#include <stdint.h>

class AtenaBattery {
 public:
  enum class Charge { Idle, Charging, Full };

  void update(int millivolts, Charge charge = Charge::Idle) {
    if (charge != charge_) {
      if (charge == Charge::Charging) {
        // Compare with the level shown before the charger raised the terminal voltage.
        const int start = percent();
        chargeStartMv_ = charge_ == Charge::Idle ? filtered_ : 4200;
        chargeSamples_ = 0;
        chargeReference_ = 0;
        chargeFiltered_ = 0;
        chargePercent_ = start < 99 ? start : 99;
      } else if (charge == Charge::Idle) {
        samples_ = 0;
        filtered_ = 0;
      }
      charge_ = charge;
    }

    if (charge_ == Charge::Charging) {
      if (valid(millivolts)) updateCharging(millivolts);
      return;
    }
    if (charge_ == Charge::Full && valid(millivolts)) {
      filtered_ = millivolts;
      samples_ = requiredSamples;
      return;
    }
    if (!valid(millivolts)) {
      filtered_ = 0;
      samples_ = 0;
      return;
    }

    filtered_ = samples_ ? (3 * filtered_ + millivolts + 2) / 4 : millivolts;
    if (samples_ < requiredSamples) ++samples_;
  }

  bool charging() const { return charge_ == Charge::Charging; }

  int percent() const {
    if (charging()) return chargePercent_;
    if (samples_ < requiredSamples) return -1;
    if (charge_ == Charge::Full) return 100;
    return estimate(filtered_);
  }

 private:
  static constexpr uint8_t requiredSamples = 3;
  static constexpr uint8_t settlingSamples = 5;

  static bool valid(int millivolts) { return millivolts >= 2500 && millivolts <= 4300; }

  void updateCharging(int millivolts) {
    if (chargePercent_ < 0) return;
    chargeFiltered_ = chargeSamples_ ? (3 * chargeFiltered_ + millivolts + 2) / 4 : millivolts;
    if (chargeSamples_ < settlingSamples) {
      if (++chargeSamples_ == settlingSamples) chargeReference_ = chargeFiltered_;
      return;
    }
    const int adjusted = estimate(chargeStartMv_ + chargeFiltered_ - chargeReference_);
    if (adjusted > chargePercent_) chargePercent_ = adjusted < 99 ? adjusted : 99;
  }

  static int estimate(int voltage) {
    constexpr int millivolts[] = {3000, 3300, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
    constexpr int levels[] = {0, 5, 10, 20, 40, 60, 75, 85, 95, 100};
    if (voltage <= millivolts[0]) return 0;
    for (int i = 1; i < 10; ++i) {
      if (voltage <= millivolts[i]) {
        const int interval = millivolts[i] - millivolts[i - 1];
        const int level = (voltage - millivolts[i - 1]) * (levels[i] - levels[i - 1]);
        return levels[i - 1] + (level + interval / 2) / interval;
      }
    }
    return 100;
  }

  Charge charge_ = Charge::Idle;
  int filtered_ = 0;
  uint8_t samples_ = 0;
  uint8_t chargeSamples_ = 0;
  int chargeStartMv_ = 0;
  int chargePercent_ = -1;
  int chargeFiltered_ = 0;
  int chargeReference_ = 0;
};
