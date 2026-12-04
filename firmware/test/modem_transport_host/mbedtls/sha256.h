#pragma once
// Host shim for cache invalidation tests; production uses ESP-IDF mbedTLS SHA-256.
#include <cstddef>
#include <cstdint>
struct mbedtls_sha256_context { uint32_t value = 2166136261u; };
inline void mbedtls_sha256_init(mbedtls_sha256_context* c) { c->value = 2166136261u; }
inline int mbedtls_sha256_starts(mbedtls_sha256_context*, int) { return 0; }
inline int mbedtls_sha256_update(mbedtls_sha256_context* c, const unsigned char* b, size_t n) {
  for (size_t i = 0; i < n; ++i) c->value = (c->value ^ b[i]) * 16777619u;
  return 0;
}
inline int mbedtls_sha256_finish(mbedtls_sha256_context* c, unsigned char* out) {
  for (size_t i = 0; i < 32; ++i) out[i] = static_cast<unsigned char>(c->value >> ((i % 4) * 8));
  return 0;
}
inline void mbedtls_sha256_free(mbedtls_sha256_context*) {}
