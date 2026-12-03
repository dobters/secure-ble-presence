#include "protocol.h"

#include <algorithm>

extern "C" {
#include <mbedtls/constant_time.h>
}
#include <mbedtls/md.h>

namespace esphome::secure_ble_presence::protocol {
namespace {

constexpr char BEACON_HMAC_DOMAIN[] = "secure_ble_presence:beacon";

bool valid_packet(const uint8_t *data, std::size_t size) {
  return data != nullptr && size == PACKET_SIZE && data[0] == VERSION;
}

}  // namespace

Packet encode_challenge(const Nonce &nonce) {
  Packet challenge{};
  challenge[0] = VERSION;
  std::copy(nonce.begin(), nonce.end(), challenge.begin() + 1);
  return challenge;
}

bool decode_challenge(const uint8_t *data, std::size_t size, Nonce &nonce) {
  if (!valid_packet(data, size))
    return false;
  std::copy_n(data + 1, nonce.size(), nonce.begin());
  return true;
}

bool encode_response(const Key &key, const Nonce &nonce, Packet &response) {
  // Include the domain's terminating zero as a separator.
  std::array<uint8_t, sizeof(BEACON_HMAC_DOMAIN) + 1 + Nonce{}.size()> message{};
  auto cursor = std::copy_n(BEACON_HMAC_DOMAIN, sizeof(BEACON_HMAC_DOMAIN), message.begin());
  *cursor++ = VERSION;
  std::copy(nonce.begin(), nonce.end(), cursor);

  std::array<uint8_t, 32> digest{};
  const auto *sha256 = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (sha256 == nullptr ||
      mbedtls_md_hmac(sha256, key.data(), key.size(), message.data(), message.size(), digest.data()) != 0)
    return false;

  response[0] = VERSION;
  std::copy_n(digest.begin(), response.size() - 1, response.begin() + 1);
  return true;
}

bool verify_response(const Key &key, const Nonce &nonce, const uint8_t *data, std::size_t size) {
  Packet expected{};
  return valid_packet(data, size) && encode_response(key, nonce, expected) &&
         mbedtls_ct_memcmp(data + 1, expected.data() + 1, expected.size() - 1) == 0;
}

}  // namespace esphome::secure_ble_presence::protocol
