# Secure BLE Presence design

Status: MVP in development. Protocol version: 2.

## 1. Scope and hardware

Provide reusable external ESPHome components that discover a Bluetooth Low Energy (BLE) beacon and verify that it knows a shared key. Authentication runs locally without internet access or a real-time clock. A beacon can operate without Wi-Fi.

The target framework is ESP-IDF. Hardware must support BLE in the role assigned to it and expose the required ESPHome BLE APIs. The first beacon build targets ESP32-C3. Validate builds and runtime behavior before listing additional boards as supported.

## 2. Architecture

The repository provides separate ESPHome configuration sections for `secure_ble_beacon` and `secure_ble_receiver`. Both use the shared `secure_ble_presence` protocol implementation. The beacon is a BLE peripheral that advertises a service UUID and accepts connections. The receiver is a BLE central that discovers the beacon, connects over GATT, and verifies a challenge response. Advertising provides discovery. The GATT exchange provides authentication.

Reuse ESPHome's BLE stack and ESP-IDF's cryptographic primitives. The MVP receiver uses a fixed BLE MAC address because the standard ESPHome BLE client requires one. Dynamic discovery by service UUID and support for random addresses can follow. Reuse the existing BLE tracker on receiver nodes. The receiver can publish status and measurements to Home Assistant over the ESPHome API.

## 3. Configuration

Generate a globally unique, random 256-bit pre-shared key (PSK) for each beacon on a trusted computer before building its firmware. Use the exact same key for the beacon and every receiver that authenticates it. Generate a different key for every other beacon. Use `openssl rand -hex 32`, store the result as a quoted string in the ESPHome secrets file, and reference it with `!secret`. Mark the schema field sensitive. Keep keys out of logs, diagnostics, checked-in examples, and release assets. Generated sources and firmware also contain the key.

The PSK must contain exactly 64 hexadecimal characters. The PSK identifies the beacon cryptographically. The Bluetooth MAC is used for discovery.

See [the beacon example](examples/beacon.yaml) for the current configuration. The planned `tx_power` option applies to advertising. Validate the supported discrete power levels for each chip. Connection transmit power requires explicit stack support.

The [receiver example](examples/receiver.yaml) shows the current configuration. Set the beacon's Bluetooth address on the ESPHome BLE client. Configure optional state entities under ESPHome's standard binary sensor platform.

```yaml
secure_ble_receiver:
  id: presence_receiver
  ble_client_id: presence_ble_client
  psk: !secret ble_presence_psk
  authentication_interval: 5s
  authentication_timeout: 2s
  presence_timeout: 15s

binary_sensor:
  - platform: secure_ble_receiver
    receiver_id: presence_receiver
    type: presence
    name: "Beacon Presence"
  - platform: secure_ble_receiver
    receiver_id: presence_receiver
    type: authenticated
    name: "Beacon Authenticated"
```

Receiver intervals must be positive. The presence timeout must exceed both the authentication interval and authentication timeout. Entities are optional.

## 4. BLE protocol v2

| Attribute | UUID | Properties |
| --- | --- | --- |
| Service | `a721d8e4-6b35-4f92-8c17-03e9a2d56b40` | Advertised |
| Challenge | `a721d8e4-6b35-4f92-8c17-03e9a2d56b41` | Write with response |
| Response | `a721d8e4-6b35-4f92-8c17-03e9a2d56b42` | Notify |

The receiver connects, discovers the characteristics, and subscribes before writing its first challenge. Pairing and bonding are outside the MVP because authentication occurs at the application layer.

```text
challenge = 0x02 || nonce[16]
message   = ASCII("secure_ble_presence:beacon") || 0x00 || 0x02 || nonce[16]
tag       = HMAC-SHA256(psk_bytes, message)[0:16]
response  = 0x02 || tag[16]
```

Both packets are 17 binary bytes and fit the 20-byte value payload of the default ATT MTU of 23. Compare tags in constant time.

Generate each nonce with `esp_fill_random()` after BLE starts with hardware entropy available. Keep one outstanding challenge per connection and use a fresh nonce for each retry. Accept only one timely response to that challenge and discard the nonce when the transaction ends. Reject malformed, unexpected, and late responses. The beacon sends a response only to the writer, limits concurrent connections and request frequency, and returns no authentication response if HMAC computation fails.

## 5. Receiver behavior

| Entity | Meaning |
| --- | --- |
| `presence` | A UUID/MAC candidate was seen recently or is connected. Clears when evidence expires. |
| `authenticated` | The current connection passed HMAC verification and trust is current. Clears on failure, timeout, disconnect, or restart. |
| `rssi` | Latest valid sample from the current source, in dBm. Before authentication this describes the candidate. |
| `rssi_smoothed` | Exponential moving average of fresh RSSI samples, in dBm. |
| `distance` | Optional approximate distance in meters, available with current authentication, an active connection, and fresh RSSI. |

The receiver progresses through `SCANNING → CONNECTING → AUTHENTICATING → AUTHENTICATED`. Recheck every 5 seconds on the open connection by default. The initial connection and discovery deadline is 5 seconds and the HMAC timeout is 2 seconds. On failure, clear trust, disconnect, and resume scanning with a bounded backoff of 1–10 seconds. Start with authentication off and keep trust state in RAM.

Use asynchronous callbacks and monotonic timers. Measure memory use and stability across repeated reconnects alongside normal Wi-Fi, ESPHome API, and application activity.

### RSSI and distance

RSSI measurement entities use ESPHome's `sensor:` platform. Each sensor has its own `update_interval` and `timeout`. The smoothed sensor also accepts `alpha`.

Use advertisement RSSI from the current candidate while scanning and asynchronously sampled connection RSSI while connected. If the connected RSSI API is unavailable, report the limitation and expire the value without interrupting the connection. Never mix samples from different candidates, sources, or sessions.

Both RSSI entities use the `signal_strength` device class and `measurement` state class. Display raw RSSI with zero decimals and smoothed RSSI with one decimal. Publish at most once per sampling interval, using the latest new valid sample. Reset the filter and expire stale samples when the source, candidate, or session changes. After the RSSI timeout, publish `NaN` for both RSSI entities. Clear distance immediately when authentication is lost.

Initialize the EMA with the first sample, then update it only for new samples.

```text
s[0] = r[0]
s[k] = alpha * r[k] + (1 - alpha) * s[k-1]
```

The default alpha is 0.3 and the supported range is `0 < alpha <= 1`. Smaller values smooth more heavily.

The optional distance sensor uses the `distance` device class and `measurement` state class. With only a sensor name configured, the default model uses -65 dBm at one meter and a path loss exponent of 2.0. The exponent must be finite and positive.

```text
distance_m = 10 ^ ((rssi_at_1m - rssi_smoothed) / (10 * path_loss_exponent))
```

Return `NaN` if the connection, fresh signal, current authentication, or a valid numerical result is unavailable. Calibration is optional. Antenna placement, obstructions, propagation, and transmit power all affect accuracy.

### Optional distance calibration

Use the ESPHome [calibrate_linear](https://esphome.io/components/sensor/filter/calibrate_linear/) pair syntax for `calibration.datapoints` on the distance sensor. The first value is smoothed RSSI in dBm and the second is measured distance in meters.

```yaml
sensor:
  - platform: secure_ble_receiver
    receiver_id: presence_receiver
    type: distance
    name: "Beacon Estimated Distance"
    calibration:
      datapoints:
        - -85.0 -> 20.0
        - -73.0 -> 8.0
        - -65.0 -> 3.0
```

- With no points, use the default logarithmic model.
- With one point `(r0, d0)`, use `d = d0 * 10 ^ ((r0 - rssi_smoothed) / (10 * n))`, where `n` is the configured path loss exponent.
- With multiple points, sort by RSSI and interpolate linearly between neighboring points. Use the logarithmic formula anchored to the nearest endpoint outside the table. This keeps the model continuous and positive.
- Require finite, nonpositive RSSI and finite, positive distance. Reject duplicate RSSI values and tables in which distance fails to strictly decrease as RSSI increases.

Calibration changes only the distance estimate after smoothing. It applies on the receiver and requires no beacon firmware changes. To calibrate, measure known distances with consistent antenna placement, transmit power, and RSSI source. Record stable smoothed readings after the filter settles.

## 6. Security and limitations

A correct HMAC over a fresh nonce protects against impersonation using public identifiers and replay of a previously recorded response. The protocol authenticates the beacon to the receiver. It provides no confidentiality, mutual authentication, or protection against live relays, interference, denial of service, or extraction of a key from firmware.

RSSI and distance estimates are unsuitable as security controls. Rotate the PSK and reflash both devices if a key is exposed. Flash encryption and secure boot can be evaluated separately.

## 7. Repository layout

```text
components/
  secure_ble_presence/  Shared protocol, HMAC, and configuration validators
  secure_ble_beacon/    GATT peripheral and beacon schema
  secure_ble_receiver/  GATT client, receiver schema, state, and entities
examples/              User configurations pinned to a GitHub release
tests/                 Host protocol and measurement tests
  firmware/            Firmware configurations using the current checkout
```

Publish compatible versions as Git tags after build and hardware verification. Consumers should pin a tag when loading the component through ESPHome.

## 8. Verification plan

1. Check packet encoding and HMAC against RFC 4231 and independent Python vectors. Reject altered tags, wrong keys, stale nonces, and incorrect packet versions or lengths.
2. Compile the beacon on the pinned ESPHome version and verify advertising, challenge writes, notification subscription, and a 17-byte response using nRF Connect. Verify the request rate limit and behavior after reconnect.
3. Implement the receiver, its configuration schema, and optional entities. Compile its example and exercise GATT discovery, default MTU, timeouts, reconnect, and resumed scanning. Verify that a correct key authenticates and an incorrect key, replay, or malformed response leaves authentication off.
4. Measure first authentication within 5 seconds under normal signal conditions and presence expiry within 15 seconds after the last evidence. Run a 24-hour test for memory use, stability, and coexistence with active Wi-Fi and ESPHome API.
5. For EMA alpha 0.3, verify that -80, -70, and -60 dBm yield -80, -77, and -71.9 dBm. Verify alpha 1, filter reset on source change, expiry, and distance invalidation. With defaults, -65 and -85 dBm yield model estimates of 1 and 10 meters.
6. Verify calibration with zero, one, and multiple points. In the example table, -79 dBm yields 14 m and -69 dBm yields 5.5 m. At exponent 2, a single -73 dBm → 8 m point yields 80 m at -93 dBm. Verify continuity, monotonicity, endpoint extrapolation, and invalid input rejection.

Open implementation checks include receiver connection RSSI availability, advertising transmit power options, supported BLE-capable ESP32 variants, and runtime memory use.

## References

- [ESPHome External Components](https://esphome.io/components/external_components/)
- [ESPHome BLE Server](https://esphome.io/components/esp32_ble_server/)
- [ESPHome BLE Client](https://esphome.io/components/ble_client/)
- [ESPHome BLE Tracker](https://esphome.io/components/esp32_ble_tracker/)
- [ESPHome Bluetooth LE developer documentation](https://developers.esphome.io/architecture/components/bluetooth/)
- [ESP-IDF random number generation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/random.html)
- [RFC 2104: HMAC](https://www.rfc-editor.org/rfc/rfc2104)
- [RFC 4231: HMAC-SHA test vectors](https://www.rfc-editor.org/rfc/rfc4231)
