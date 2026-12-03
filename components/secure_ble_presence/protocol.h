#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace esphome::secure_ble_presence::protocol {

inline constexpr uint8_t VERSION = 2;
inline constexpr char SERVICE_UUID[] = "a721d8e4-6b35-4f92-8c17-03e9a2d56b40";
inline constexpr char CHALLENGE_UUID[] = "a721d8e4-6b35-4f92-8c17-03e9a2d56b41";
inline constexpr char RESPONSE_UUID[] = "a721d8e4-6b35-4f92-8c17-03e9a2d56b42";
inline constexpr std::size_t PACKET_SIZE = 17;
using Key = std::array<uint8_t, 32>;
using Nonce = std::array<uint8_t, 16>;
using Packet = std::array<uint8_t, PACKET_SIZE>;

Packet encode_challenge(const Nonce &nonce);
bool decode_challenge(const uint8_t *data, std::size_t size, Nonce &nonce);
bool encode_response(const Key &key, const Nonce &nonce, Packet &response);
bool verify_response(const Key &key, const Nonce &nonce, const uint8_t *data, std::size_t size);

}  // namespace esphome::secure_ble_presence::protocol
