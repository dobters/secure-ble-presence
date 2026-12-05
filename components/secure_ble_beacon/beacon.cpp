#include "beacon.h"

#include "esphome/components/esp32_ble_server/ble_descriptor.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::secure_ble_presence {
namespace {

constexpr auto TAG = "secure_ble_presence";
using namespace protocol;
constexpr uint32_t MIN_REQUEST_INTERVAL_MS = 250;

}  // namespace

void Beacon::configure(esp32_ble_server::BLEServer *server, protocol::Key key) {
  this->server_ = server;
  this->key_ = key;
}

float Beacon::get_setup_priority() const {
  // Queue the service before the BLE server starts registering GATT attributes.
  return this->server_->get_setup_priority() + 1.0f;
}

void Beacon::setup() {
  using esp32_ble::ESPBTUUID;
  using esp32_ble_server::BLECharacteristic;
  using esp32_ble_server::BLEDescriptor;

  auto *service = this->server_->create_service(ESPBTUUID::from_raw(SERVICE_UUID), true, 6);
  if (service == nullptr) {
    ESP_LOGE(TAG, "Failed to create beacon GATT service");
    this->mark_failed();
    return;
  }

  auto *challenge =
      service->create_characteristic(ESPBTUUID::from_raw(CHALLENGE_UUID), BLECharacteristic::PROPERTY_WRITE);
  this->response_ =
      service->create_characteristic(ESPBTUUID::from_raw(RESPONSE_UUID), BLECharacteristic::PROPERTY_NOTIFY);
  auto *cccd = new BLEDescriptor(ESPBTUUID::from_uint16(ESP_GATT_UUID_CHAR_CLIENT_CONFIG), 2);
  cccd->set_value({0, 0});
  this->response_->add_descriptor(cccd);
  challenge->on_write(
      [this](std::span<const uint8_t> data, uint16_t connection_id) { this->on_challenge_(data, connection_id); });

  this->server_->set_max_clients(1);
  this->server_->set_advertising_required(true);
  this->server_->enqueue_start_service(service);
}

void Beacon::on_challenge_(std::span<const uint8_t> value, uint16_t connection_id) {
  // ESPHome notifies subscribed clients. Restrict delivery to the sole writer.
  if (this->server_->get_client_count() != 1 || this->server_->get_clients()[0] != connection_id)
    return;

  protocol::Nonce nonce{};
  if (!protocol::decode_challenge(value.data(), value.size(), nonce))
    return;

  const uint32_t now = millis();
  if (this->rate_limit_active_ && now - this->last_request_ms_ < MIN_REQUEST_INTERVAL_MS)
    return;
  this->rate_limit_active_ = true;
  this->last_request_ms_ = now;

  protocol::Packet response{};
  if (!protocol::encode_response(this->key_, nonce, response)) {
    ESP_LOGW(TAG, "Failed to generate beacon authentication response");
    return;
  }

  auto &value_buffer = this->response_->get_value();
  value_buffer.assign(response.begin(), response.end());
  this->response_->notify();
  // Older BLE servers give every characteristic read permission.
  value_buffer.clear();
}

}  // namespace esphome::secure_ble_presence
