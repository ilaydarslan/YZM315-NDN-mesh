// tlv.cpp - TLV kodlayıcı / çözücü gerçeklemesi.
#include "tlv.h"

#include <string.h>

namespace ndnmesh {
namespace tlv {

bool readVarNumber(const uint8_t*& pos, const uint8_t* end, uint64_t& out) {
  if (pos >= end) return false;
  uint8_t first = *pos++;
  size_t extra = 0;
  if (first < 253) {
    out = first;
    return true;
  } else if (first == 253) {
    extra = 2;
  } else if (first == 254) {
    extra = 4;
  } else {
    extra = 8;
  }
  if (static_cast<size_t>(end - pos) < extra) return false;
  uint64_t v = 0;
  for (size_t i = 0; i < extra; ++i) v = (v << 8) | *pos++;
  // En kısa biçim kuralı: uzun biçim yalnızca gerektiğinde kullanılabilir.
  if ((extra == 2 && v < 253) || (extra == 4 && v <= 0xFFFF) ||
      (extra == 8 && v <= 0xFFFFFFFFull)) {
    return false;
  }
  out = v;
  return true;
}

bool readNonNegative(const uint8_t* value, size_t length, uint64_t& out) {
  if (length != 1 && length != 2 && length != 4 && length != 8) return false;
  uint64_t v = 0;
  for (size_t i = 0; i < length; ++i) v = (v << 8) | value[i];
  out = v;
  return true;
}

size_t varNumberSize(uint64_t v) {
  if (v < 253) return 1;
  if (v <= 0xFFFF) return 3;
  if (v <= 0xFFFFFFFFull) return 5;
  return 9;
}

bool Decoder::next(Element& e) {
  if (error_ || pos_ >= end_) return false;
  const uint8_t* start = pos_;
  uint64_t type = 0, length = 0;
  if (!readVarNumber(pos_, end_, type) || !readVarNumber(pos_, end_, length) ||
      type == 0 || type > 0xFFFFFFFFull ||
      length > static_cast<uint64_t>(end_ - pos_)) {
    error_ = true;
    return false;
  }
  e.type = static_cast<uint32_t>(type);
  e.value = pos_;
  e.length = static_cast<size_t>(length);
  pos_ += e.length;
  e.wire = start;
  e.wireLength = static_cast<size_t>(pos_ - start);
  return true;
}

bool Encoder::reserve(size_t n) {
  if (!ok_ || cap_ - pos_ < n) {
    ok_ = false;
    return false;
  }
  return true;
}

void Encoder::appendVarNumber(uint64_t v) {
  size_t n = varNumberSize(v);
  if (!reserve(n)) return;
  if (n == 1) {
    buf_[pos_++] = static_cast<uint8_t>(v);
    return;
  }
  buf_[pos_++] = (n == 3) ? 253 : (n == 5) ? 254 : 255;
  for (size_t i = n - 1; i > 0; --i) {
    buf_[pos_++] = static_cast<uint8_t>(v >> (8 * (i - 1)));
  }
}

void Encoder::appendRaw(const uint8_t* p, size_t n) {
  if (n == 0 || !reserve(n)) return;
  memcpy(buf_ + pos_, p, n);
  pos_ += n;
}

void Encoder::appendTlv(uint32_t type, const uint8_t* value, size_t len) {
  appendVarNumber(type);
  appendVarNumber(len);
  appendRaw(value, len);
}

void Encoder::appendNonNegativeTlv(uint32_t type, uint64_t v) {
  uint8_t tmp[8];
  size_t n = (v <= 0xFF) ? 1 : (v <= 0xFFFF) ? 2 : (v <= 0xFFFFFFFFull) ? 4 : 8;
  for (size_t i = 0; i < n; ++i) tmp[i] = static_cast<uint8_t>(v >> (8 * (n - 1 - i)));
  appendTlv(type, tmp, n);
}

size_t Encoder::beginNested(uint32_t type) {
  appendVarNumber(type);
  size_t marker = pos_;
  // Uzunluk için 3 bayt yer ayır (0xFD + 2 bayt); endNested gerekirse kısaltır.
  if (reserve(3)) pos_ += 3;
  return marker;
}

void Encoder::endNested(size_t marker) {
  if (!ok_) return;
  size_t valueStart = marker + 3;
  size_t len = pos_ - valueStart;
  if (len < 253) {
    buf_[marker] = static_cast<uint8_t>(len);
    memmove(buf_ + marker + 1, buf_ + valueStart, len);
    pos_ -= 2;
  } else if (len <= 0xFFFF) {
    buf_[marker] = 253;
    buf_[marker + 1] = static_cast<uint8_t>(len >> 8);
    buf_[marker + 2] = static_cast<uint8_t>(len);
  } else {
    ok_ = false;
  }
}

}  // namespace tlv
}  // namespace ndnmesh
