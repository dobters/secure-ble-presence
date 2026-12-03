#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace esphome::secure_ble_presence {

class DistanceModel {
 public:
  void configure(double rssi_at_1m, double exponent) {
    this->rssi_at_1m_ = rssi_at_1m;
    this->exponent_ = exponent;
  }

  // Code generation supplies strictly increasing RSSI and decreasing distances.
  void add_point(double rssi, double meters) { this->points_.push_back({rssi, meters}); }

  float estimate(double rssi) const {
    if (!std::isfinite(rssi))
      return NAN;
    if (this->points_.empty())
      return this->extrapolate_(rssi, {this->rssi_at_1m_, 1.0});

    const auto right = std::lower_bound(this->points_.begin(), this->points_.end(), rssi,
                                        [](const Point &point, double value) { return point.rssi < value; });
    if (right == this->points_.begin())
      return this->extrapolate_(rssi, *right);
    if (right == this->points_.end())
      return this->extrapolate_(rssi, this->points_.back());
    const auto &left = *(right - 1);
    const double fraction = (rssi - left.rssi) / (right->rssi - left.rssi);
    return this->valid_distance_((1.0 - fraction) * left.meters + fraction * right->meters);
  }

 private:
  struct Point {
    double rssi;
    double meters;
  };

  static float valid_distance_(double distance) {
    if (!std::isfinite(distance) || distance <= 0.0 || distance > std::numeric_limits<float>::max())
      return NAN;
    const float value = static_cast<float>(distance);
    return value > 0.0f ? value : NAN;
  }

  float extrapolate_(double rssi, const Point &anchor) const {
    return this->valid_distance_(anchor.meters * std::pow(10.0, (anchor.rssi - rssi) / (10.0 * this->exponent_)));
  }

  double rssi_at_1m_{-65.0};
  double exponent_{2.0};
  std::vector<Point> points_;
};

}  // namespace esphome::secure_ble_presence
