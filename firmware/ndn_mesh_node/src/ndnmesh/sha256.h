// sha256.h - Küçük, bağımsız SHA-256 (DigestSha256 imzası için).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ndnmesh {

class Sha256 {
 public:
  Sha256() { reset(); }
  void reset();
  void update(const uint8_t* data, size_t len);
  void finish(uint8_t out[32]);

  static void hash(const uint8_t* data, size_t len, uint8_t out[32]) {
    Sha256 s;
    s.update(data, len);
    s.finish(out);
  }

 private:
  void block(const uint8_t* p);
  uint32_t h_[8];
  uint8_t buf_[64];
  uint64_t total_ = 0;
  size_t used_ = 0;
};

}  // namespace ndnmesh
