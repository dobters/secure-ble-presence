#include "rssi_sensor.h"

#ifdef USE_SECURE_BLE_RSSI

namespace esphome::secure_ble_presence {

void RssiSensor::configure(uint32_t interval, uint32_t timeout, float alpha) {
  this->interval_ = interval;
  this->timeout_ = timeout;
  this->alpha_ = alpha;
}

void RssiSensor::sample(int rssi, uint32_t now) {
  if (now - this->sampled_at_ >= this->timeout_)
    this->reset();
  this->latest_ = rssi;
  this->sampled_at_ = now;
  this->pending_ = true;
}

void RssiSensor::tick(uint32_t now) {
  if (now - this->sampled_at_ >= this->timeout_) {
    this->reset();
    return;
  }
  if (!this->pending_ || (!std::isnan(this->filtered_) && now - this->published_at_ < this->interval_))
    return;

  this->filtered_ = std::isnan(this->filtered_)
                        ? static_cast<float>(this->latest_)
                        : this->alpha_ * this->latest_ + (1.0f - this->alpha_) * this->filtered_;
  this->published_at_ = now;
  this->pending_ = false;
  this->publish_measurement_(this->filtered_);
}

void RssiSensor::reset() {
  this->pending_ = false;
  if (!std::isnan(this->filtered_)) {
    this->filtered_ = NAN;
    this->publish_measurement_(NAN);
  }
}

}  // namespace esphome::secure_ble_presence

#endif
