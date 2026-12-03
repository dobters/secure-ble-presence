#pragma once

#include "esphome/core/defines.h"

#if defined(USE_BINARY_SENSOR) || defined(USE_SECURE_BLE_RSSI)
#include <vector>
#endif

#include "esphome/components/ble_client/ble_client.h"
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

#include "esphome/components/secure_ble_presence/protocol.h"
#include "rssi_sensor.h"

namespace esphome::secure_ble_presence {

class Receiver : public Component, public ble_client::BLEClientNode, public esp32_ble_tracker::ESPBTDeviceListener {
 public:
  void configure(protocol::Key key, uint32_t interval, uint32_t timeout, uint32_t presence_timeout);
  void setup() override;
  bool parse_device(const esp32_ble_tracker::ESPBTDevice &device) override;
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;
#ifdef USE_SECURE_BLE_RSSI
  void add_rssi_sensor(RssiSensor *sensor);
  void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) override;
#endif
#ifdef USE_BINARY_SENSOR
  void add_presence_sensor(binary_sensor::BinarySensor *sensor) { this->presence_sensors_.push_back(sensor); }
  void add_authenticated_sensor(binary_sensor::BinarySensor *sensor) { this->authenticated_sensors_.push_back(sensor); }
#endif

 private:
  void tick_();
  void record_presence_(uint32_t now);
  void set_presence_(bool value);
  void set_authenticated_(bool value);
  void subscribe_(esp_gatt_if_t gattc_if);
  void send_challenge_(uint32_t now);
  void authenticate_if_complete_();
  void disconnect_(const char *reason);
  void reset_session_();
#ifdef USE_SECURE_BLE_RSSI
  void update_rssi_source_(bool connected, uint32_t now);
  void tick_rssi_(bool connected, uint32_t now);
  void record_rssi_(int rssi, uint32_t now);
#endif

  enum class State { SCANNING, CONNECTING, SUBSCRIBING, READY, BACKOFF };
  State state_{State::SCANNING};
  protocol::Key key_{};
  protocol::Nonce nonce_{};
  uint32_t interval_ms_{5000};
  uint32_t timeout_ms_{2000};
  uint32_t presence_timeout_ms_{15000};
  uint32_t last_presence_ms_{0};
  uint32_t state_since_{0};
  uint32_t challenge_since_{0};
  uint16_t challenge_handle_{0};
  uint16_t response_handle_{0};
  uint16_t subscription_handle_{0};
  bool pending_{false};
  bool write_confirmed_{false};
  bool response_verified_{false};
  bool authenticated_{false};
  bool presence_{false};
#ifdef USE_SECURE_BLE_RSSI
  std::vector<RssiSensor *> rssi_sensors_;
  uint32_t rssi_interval_{0};
  uint32_t last_rssi_request_{0};
  bool rssi_connected_{false};
  bool rssi_request_pending_{false};
  bool rssi_request_current_{false};
#endif
#ifdef USE_BINARY_SENSOR
  std::vector<binary_sensor::BinarySensor *> presence_sensors_;
  std::vector<binary_sensor::BinarySensor *> authenticated_sensors_;
#endif
};

}  // namespace esphome::secure_ble_presence
