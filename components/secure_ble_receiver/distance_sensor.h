#pragma once

#include "rssi_sensor.h"

#ifdef USE_SECURE_BLE_RSSI

#include "distance_model.h"

namespace esphome::secure_ble_presence {

class DistanceSensor : public RssiSensor {
 public:
  void configure_distance(double rssi_at_1m, double exponent) { this->model_.configure(rssi_at_1m, exponent); }
  void add_calibration_point(double rssi, double meters) { this->model_.add_point(rssi, meters); }

  void authentication_changed(bool authenticated) override {
    this->authenticated_ = authenticated;
    if (!authenticated)
      this->reset();
  }

 protected:
  void publish_measurement_(float rssi) override {
    const float distance = this->authenticated_ ? this->model_.estimate(rssi) : NAN;
    if (std::isfinite(distance) || this->available_)
      this->publish_state(distance);
    this->available_ = std::isfinite(distance);
  }

 private:
  DistanceModel model_;
  bool authenticated_{false};
  bool available_{false};
};

}  // namespace esphome::secure_ble_presence

#endif
