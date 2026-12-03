#pragma once

#include <vector>

namespace esphome::sensor {

// Capture publications from the measurement classes without the ESPHome runtime.
class Sensor {
 public:
  void publish_state(float value) { this->publications.push_back(value); }
  std::vector<float> publications;
};

}  // namespace esphome::sensor
