#include "receiver.h"

#include <esp_random.h>
#ifdef USE_SECURE_BLE_RSSI
#include <algorithm>
#include <cstring>
#endif

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::secure_ble_presence {
namespace {

constexpr auto TAG = "secure_ble_presence";
constexpr uint32_t CONNECTION_TIMEOUT_MS = 5000;
constexpr uint32_t RECONNECT_DELAY_MS = 1000;
using esp32_ble_tracker::ClientState;

}  // namespace

void Receiver::configure(protocol::Key key, uint32_t interval, uint32_t timeout, uint32_t presence_timeout) {
  this->key_ = key;
  this->interval_ms_ = interval;
  this->timeout_ms_ = timeout;
  this->presence_timeout_ms_ = presence_timeout;
}

void Receiver::setup() {
#ifdef USE_BINARY_SENSOR
  for (auto *sensor : this->presence_sensors_) sensor->publish_initial_state(this->presence_);
  for (auto *sensor : this->authenticated_sensors_) sensor->publish_initial_state(this->authenticated_);
#endif
  // The BLE client's loop stops when idle, including during reconnect backoff.
  this->set_interval(50, [this]() { this->tick_(); });
}

bool Receiver::parse_device(const esp32_ble_tracker::ESPBTDevice &device) {
  if (device.address_uint64() != this->parent()->get_address())
    return false;
  const uint32_t now = millis();
  this->record_presence_(now);
#ifdef USE_SECURE_BLE_RSSI
  const auto link = this->parent()->state();
  if (link != ClientState::CONNECTED && link != ClientState::ESTABLISHED) {
    this->update_rssi_source_(false, now);
    this->record_rssi_(device.get_rssi(), now);
  }
#endif
  return true;
}

#ifdef USE_SECURE_BLE_RSSI
void Receiver::add_rssi_sensor(RssiSensor *sensor) {
  this->rssi_sensors_.push_back(sensor);
  this->rssi_interval_ =
      this->rssi_interval_ == 0 ? sensor->update_interval() : std::min(this->rssi_interval_, sensor->update_interval());
}

void Receiver::update_rssi_source_(bool connected, uint32_t now) {
  if (this->rssi_connected_ == connected)
    return;
  this->rssi_connected_ = connected;
  this->rssi_request_current_ = false;
  this->last_rssi_request_ = now - this->rssi_interval_;
  for (auto *sensor : this->rssi_sensors_) sensor->reset();
}

void Receiver::record_rssi_(int rssi, uint32_t now) {
  if (rssi < -127 || rssi > 20)
    return;
  for (auto *sensor : this->rssi_sensors_) sensor->sample(rssi, now);
}

void Receiver::tick_rssi_(bool connected, uint32_t now) {
  if (this->rssi_sensors_.empty())
    return;
  this->update_rssi_source_(connected, now);
  if (connected && !this->rssi_request_pending_ && now - this->last_rssi_request_ >= this->rssi_interval_) {
    this->last_rssi_request_ = now;
    const auto status = esp_ble_gap_read_rssi(this->parent()->get_remote_bda());
    this->rssi_request_pending_ = this->rssi_request_current_ = status == ESP_OK;
    if (status != ESP_OK)
      ESP_LOGD(TAG, "Could not request connection RSSI (%d)", status);
  }
  for (auto *sensor : this->rssi_sensors_) sensor->tick(now);
}

void Receiver::gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
  if (event != ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT || !this->rssi_request_pending_)
    return;
  const auto &result = param->read_rssi_cmpl;
  if (std::memcmp(result.remote_addr, this->parent()->get_remote_bda(), sizeof(result.remote_addr)) != 0)
    return;

  this->rssi_request_pending_ = false;
  const auto link = this->parent()->state();
  if (this->rssi_request_current_ && (link == ClientState::CONNECTED || link == ClientState::ESTABLISHED) &&
      result.status == ESP_BT_STATUS_SUCCESS)
    this->record_rssi_(result.rssi, millis());
  this->rssi_request_current_ = false;
}
#endif

void Receiver::record_presence_(uint32_t now) {
  this->last_presence_ms_ = now;
  this->set_presence_(true);
}

void Receiver::set_presence_(bool value) {
  if (this->presence_ == value)
    return;
  this->presence_ = value;
  ESP_LOGI(TAG, "Beacon presence %s", value ? "ON" : "OFF");
#ifdef USE_BINARY_SENSOR
  for (auto *sensor : this->presence_sensors_) sensor->publish_state(value);
#endif
}

void Receiver::set_authenticated_(bool value) {
  if (this->authenticated_ == value)
    return;
  this->authenticated_ = value;
  ESP_LOGI(TAG, "%s", value ? "Beacon authenticated" : "Beacon authentication cleared");
#ifdef USE_SECURE_BLE_RSSI
  for (auto *sensor : this->rssi_sensors_) sensor->authentication_changed(value);
#endif
#ifdef USE_BINARY_SENSOR
  for (auto *sensor : this->authenticated_sensors_) sensor->publish_state(value);
#endif
}

void Receiver::tick_() {
  const uint32_t now = millis();
  const auto link = this->parent()->state();
#ifdef USE_SECURE_BLE_RSSI
  this->tick_rssi_(link == ClientState::CONNECTED || link == ClientState::ESTABLISHED, now);
#endif
  if (link == ClientState::CONNECTED || link == ClientState::ESTABLISHED)
    this->record_presence_(now);
  else if (this->presence_ && now - this->last_presence_ms_ >= this->presence_timeout_ms_)
    this->set_presence_(false);
  switch (this->state_) {
    case State::SCANNING:
      if (link == ClientState::CONNECTING || link == ClientState::CONNECTED) {
        this->state_ = State::CONNECTING;
        this->state_since_ = now;
        ESP_LOGI(TAG, "Beacon detected");
      }
      break;
    case State::CONNECTING:
    case State::SUBSCRIBING:
      if (link == ClientState::IDLE || now - this->state_since_ >= CONNECTION_TIMEOUT_MS)
        this->disconnect_("BLE connection or subscription timed out");
      break;
    case State::READY:
      if (link != ClientState::ESTABLISHED) {
        this->disconnect_("BLE link lost");
      } else if (this->pending_) {
        if (now - this->challenge_since_ >= this->timeout_ms_)
          this->disconnect_("Authentication timed out");
      } else if (now - this->challenge_since_ >= this->interval_ms_) {
        this->send_challenge_(now);
      }
      break;
    case State::BACKOFF:
      if (link == ClientState::IDLE && now - this->state_since_ >= RECONNECT_DELAY_MS) {
        this->state_ = State::SCANNING;
        this->parent()->set_enabled(true);
      }
      break;
  }
}

void Receiver::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                   esp_ble_gattc_cb_param_t *param) {
  if (this->state_ == State::BACKOFF)
    return;

  switch (event) {
    case ESP_GATTC_OPEN_EVT:
      if (param->open.status != ESP_GATT_OK && param->open.status != ESP_GATT_ALREADY_OPEN) {
        this->disconnect_("BLE connection failed");
      } else if (this->state_ == State::SCANNING && this->parent()->state() == ClientState::CONNECTED) {
        this->state_ = State::CONNECTING;
        this->state_since_ = millis();
        ESP_LOGI(TAG, "Beacon detected");
      }
      break;
    case ESP_GATTC_SEARCH_CMPL_EVT:
      if (this->state_ != State::CONNECTING)
        break;
      if (param->search_cmpl.status == ESP_GATT_OK) {
        this->subscribe_(gattc_if);
      } else {
        this->disconnect_("GATT discovery failed");
      }
      break;
    case ESP_GATTC_REG_FOR_NOTIFY_EVT:
      if (this->state_ == State::SUBSCRIBING && param->reg_for_notify.handle == this->response_handle_ &&
          param->reg_for_notify.status != ESP_GATT_OK)
        this->disconnect_("Notification registration failed");
      break;
    case ESP_GATTC_WRITE_DESCR_EVT:
      if (this->state_ != State::SUBSCRIBING || param->write.handle != this->subscription_handle_)
        break;
      if (param->write.status == ESP_GATT_OK) {
        // Preserve ESPHome's GATT cache until it has finished enabling notifications.
        this->node_state = ClientState::ESTABLISHED;
        this->state_ = State::READY;
        this->send_challenge_(millis());
      } else {
        this->disconnect_("Notification subscription failed");
      }
      break;
    case ESP_GATTC_WRITE_CHAR_EVT:
      if (!this->pending_ || param->write.handle != this->challenge_handle_)
        break;
      if (param->write.status == ESP_GATT_OK) {
        this->write_confirmed_ = true;
        this->authenticate_if_complete_();
      } else {
        this->disconnect_("Challenge write failed");
      }
      break;
    case ESP_GATTC_NOTIFY_EVT:
      if (!this->pending_ || this->response_verified_ || param->notify.handle != this->response_handle_)
        break;
      if (millis() - this->challenge_since_ >= this->timeout_ms_) {
        this->disconnect_("Authentication timed out");
      } else if (protocol::verify_response(this->key_, this->nonce_, param->notify.value, param->notify.value_len)) {
        this->response_verified_ = true;
        this->authenticate_if_complete_();
      } else {
        this->disconnect_("Beacon authentication failed");
      }
      break;
    case ESP_GATTC_CLOSE_EVT:
    case ESP_GATTC_DISCONNECT_EVT:
      this->disconnect_("BLE link lost");
      break;
    default:
      break;
  }
}

void Receiver::subscribe_(esp_gatt_if_t gattc_if) {
  using esp32_ble_tracker::ESPBTUUID;
  const auto service = ESPBTUUID::from_raw(protocol::SERVICE_UUID);
  auto *challenge = this->parent()->get_characteristic(service, ESPBTUUID::from_raw(protocol::CHALLENGE_UUID));
  auto *response = this->parent()->get_characteristic(service, ESPBTUUID::from_raw(protocol::RESPONSE_UUID));
  auto *descriptor = response == nullptr ? nullptr : response->get_descriptor(ESP_GATT_UUID_CHAR_CLIENT_CONFIG);
  if (challenge == nullptr || descriptor == nullptr || !(challenge->properties & ESP_GATT_CHAR_PROP_BIT_WRITE) ||
      !(response->properties & ESP_GATT_CHAR_PROP_BIT_NOTIFY)) {
    this->disconnect_("Beacon GATT attributes missing or incompatible");
    return;
  }

  this->challenge_handle_ = challenge->handle;
  this->response_handle_ = response->handle;
  this->subscription_handle_ = descriptor->handle;
  this->state_ = State::SUBSCRIBING;
  if (esp_ble_gattc_register_for_notify(gattc_if, this->parent()->get_remote_bda(), this->response_handle_) != ESP_OK)
    this->disconnect_("Could not register for beacon notifications");
  // ESPHome's standard BLE client enables the CCCD when registration completes.
}

void Receiver::send_challenge_(uint32_t now) {
  esp_fill_random(this->nonce_.data(), this->nonce_.size());
  auto packet = protocol::encode_challenge(this->nonce_);
  this->pending_ = true;
  this->write_confirmed_ = false;
  this->response_verified_ = false;
  this->challenge_since_ = now;
  const auto status =
      esp_ble_gattc_write_char(this->parent()->get_gattc_if(), this->parent()->get_conn_id(), this->challenge_handle_,
                               packet.size(), packet.data(), ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE);
  if (status != ESP_OK)
    this->disconnect_("Could not send challenge");
}

void Receiver::authenticate_if_complete_() {
  if (!this->write_confirmed_ || !this->response_verified_)
    return;
  if (millis() - this->challenge_since_ >= this->timeout_ms_) {
    this->disconnect_("Authentication timed out");
    return;
  }
  this->pending_ = false;
  this->nonce_.fill(0);
  if (this->authenticated_)
    ESP_LOGD(TAG, "Beacon authentication renewed");
  this->set_authenticated_(true);
}

void Receiver::reset_session_() {
#ifdef USE_SECURE_BLE_RSSI
  this->update_rssi_source_(false, millis());
#endif
  this->challenge_handle_ = 0;
  this->response_handle_ = 0;
  this->subscription_handle_ = 0;
  this->pending_ = false;
  this->write_confirmed_ = false;
  this->response_verified_ = false;
  this->nonce_.fill(0);
  this->set_authenticated_(false);
}

void Receiver::disconnect_(const char *reason) {
  ESP_LOGW(TAG, "%s", reason);
  this->reset_session_();
  this->state_ = State::BACKOFF;
  this->state_since_ = millis();
  this->parent()->set_enabled(false);
}

}  // namespace esphome::secure_ble_presence
