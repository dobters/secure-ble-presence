#include "protocol.h"

#include <cassert>

#include <mbedtls/md.h>

using namespace esphome::secure_ble_presence::protocol;

namespace {

void test_rfc4231() {
  std::array<uint8_t, 20> key{};
  key.fill(0x0b);
  const unsigned char message[] = "Hi There";
  const std::array<uint8_t, 32> expected{0xb0, 0x34, 0x4c, 0x61, 0xd8, 0xdb, 0x38, 0x53, 0x5c, 0xa8, 0xaf,
                                         0xce, 0xaf, 0x0b, 0xf1, 0x2b, 0x88, 0x1d, 0xc2, 0x00, 0xc9, 0x83,
                                         0x3d, 0xa7, 0x26, 0xe9, 0x37, 0x6c, 0x2e, 0x32, 0xcf, 0xf7};
  std::array<uint8_t, 32> digest{};
  assert(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key.data(), key.size(), message,
                         sizeof(message) - 1, digest.data()) == 0);
  assert(digest == expected);
}

}  // namespace

int main() {
  test_rfc4231();

  Key key{};
  Nonce nonce{};
  for (std::size_t i = 0; i < key.size(); ++i) key[i] = static_cast<uint8_t>(i);
  for (std::size_t i = 0; i < nonce.size(); ++i) nonce[i] = static_cast<uint8_t>(i);

  Packet challenge = encode_challenge(nonce);
  const Packet expected_challenge{2, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
  assert(challenge == expected_challenge);
  Nonce decoded{};
  assert(decode_challenge(challenge.data(), challenge.size(), decoded));
  assert(decoded == nonce);
  assert(!decode_challenge(challenge.data(), challenge.size() - 1, decoded));
  assert(!decode_challenge(nullptr, challenge.size(), decoded));
  challenge[0] = 1;
  assert(!decode_challenge(challenge.data(), challenge.size(), decoded));

  // This v2 packet was computed independently with Python's hmac.digest.
  const Packet expected{2,    0xfb, 0xf6, 0xd0, 0x4f, 0x1b, 0xe1, 0x35, 0xb0,
                        0xf2, 0x3f, 0x52, 0x47, 0x78, 0xf3, 0x7d, 0x17};
  Packet response{};
  assert(encode_response(key, nonce, response) && response == expected);

  assert(verify_response(key, nonce, response.data(), response.size()));
  assert(!verify_response(Key{}, nonce, response.data(), response.size()));
  assert(!verify_response(key, Nonce{}, response.data(), response.size()));
  assert(!verify_response(key, nonce, response.data(), response.size() - 1));
  assert(!verify_response(key, nonce, response.data(), response.size() + 1));
  response.back() ^= 1;
  assert(!verify_response(key, nonce, response.data(), response.size()));
  response = expected;
  response[0] = 1;
  assert(!verify_response(key, nonce, response.data(), response.size()));
}
