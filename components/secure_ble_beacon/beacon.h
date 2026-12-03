#pragma once

#include <span>

#include "esphome/components/esp32_ble_server/ble_server.h"
#include "esphome/core/component.h"

#include "esphome/components/secure_ble_presence/protocol.h"

namespace esphome::secure_ble_presence {

class Beacon : public Component {
 public:
  void configure(esp32_ble_server::BLEServer *server, protocol::Key key);
  void setup() override;
  float get_setup_priority() const override;

 private:
  void on_challenge_(std::span<const uint8_t> value, uint16_t connection_id);

  esp32_ble_server::BLEServer *server_{nullptr};
  esp32_ble_server::BLECharacteristic *response_{nullptr};
  protocol::Key key_{};
  uint32_t last_request_ms_{0};
  bool rate_limit_active_{false};
};

}  // namespace esphome::secure_ble_presence
