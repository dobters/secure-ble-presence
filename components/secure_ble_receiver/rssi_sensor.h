#pragma once

#include "esphome/core/defines.h"

#ifdef USE_SECURE_BLE_RSSI

#include <cmath>
#include <cstdint>

#include "esphome/components/sensor/sensor.h"

namespace esphome::secure_ble_presence {

class RssiSensor : public sensor::Sensor {
 public:
  void configure(uint32_t interval, uint32_t timeout, float alpha);
  uint32_t update_interval() const { return this->interval_; }
  void sample(int rssi, uint32_t now);
  void tick(uint32_t now);
  void reset();
  virtual void authentication_changed(bool) {}

 protected:
  virtual void publish_measurement_(float rssi) { this->publish_state(rssi); }

 private:
  uint32_t interval_{1000};
  uint32_t timeout_{5000};
  uint32_t sampled_at_{0};
  uint32_t published_at_{0};
  float alpha_{1.0f};
  float filtered_{NAN};
  int latest_{0};
  bool pending_{false};
};

}  // namespace esphome::secure_ble_presence

#endif
