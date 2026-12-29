// name.cpp - NDN adı gerçeklemesi.
#include "name.h"

#include <string.h>

namespace ndnmesh {

namespace {
bool isUnreserved(uint8_t c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '-' || c == '.' || c == '_' || c == '~';
}
int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
}  // namespace

bool Name::append(const uint8_t* p, size_t n, uint32_t type) {
  if (nComps_ >= kNameMaxComps) return false;
  size_t need = tlv::varNumberSize(type) + tlv::varNumberSize(n) + n;
  if (len_ + need > kNameMaxLen) return false;
  tlv::Encoder enc(value_ + len_, kNameMaxLen - len_);
  enc.appendTlv(type, p, n);
  if (!enc.ok()) return false;
  offsets_[nComps_++] = len_;
  len_ = static_cast<uint8_t>(len_ + enc.size());
  return true;
}

bool Name::append(const char* text) {
  return append(reinterpret_cast<const uint8_t*>(text), strlen(text));
}

bool Name::appendNumber(uint32_t n) {
  char tmp[11];
  size_t i = sizeof(tmp);
  do {
    tmp[--i] = static_cast<char>('0' + n % 10);
    n /= 10;
  } while (n != 0);
  return append(reinterpret_cast<const uint8_t*>(tmp + i), sizeof(tmp) - i);
}

bool Name::fromUri(const char* uri, Name& out) {
  out.clear();
  if (strncmp(uri, "ndn:", 4) == 0) uri += 4;
  uint8_t buf[kNameMaxLen];
  const char* p = uri;
  while (*p) {
    while (*p == '/') ++p;
    if (!*p) break;
    size_t n = 0;
    while (*p && *p != '/') {
      if (n >= sizeof(buf)) return false;
      if (*p == '%') {
        int hi = hexValue(p[1]);
        int lo = (hi < 0) ? -1 : hexValue(p[2]);
        if (lo < 0) return false;
        buf[n++] = static_cast<uint8_t>(hi * 16 + lo);
        p += 3;
      } else {
        buf[n++] = static_cast<uint8_t>(*p++);
      }
    }
    if (!out.append(buf, n)) return false;
  }
  return true;
}

size_t Name::toUri(char* out, size_t cap) const {
  static const char* kHex = "0123456789ABCDEF";
  size_t w = 0;
  auto put = [&](char c) {
    if (w + 1 < cap) out[w] = c;
    ++w;
  };
  if (nComps_ == 0) put('/');
  for (size_t i = 0; i < nComps_; ++i) {
    tlv::Decoder dec(value_ + offsets_[i], byteLengthOfFirst(i + 1) - offsets_[i]);
    tlv::Element e;
    if (!dec.next(e)) break;
    put('/');
    if (e.type != tlv::GenericNameComponent) {
      char num[11];
      size_t k = sizeof(num);
      uint32_t t = e.type;
      do { num[--k] = static_cast<char>('0' + t % 10); t /= 10; } while (t);
      while (k < sizeof(num)) put(num[k++]);
      put('=');
    }
    for (size_t j = 0; j < e.length; ++j) {
      uint8_t c = e.value[j];
      if (isUnreserved(c)) {
        put(static_cast<char>(c));
      } else {
        put('%');
        put(kHex[c >> 4]);
        put(kHex[c & 15]);
      }
    }
  }
  if (cap > 0) out[w < cap ? w : cap - 1] = '\0';
  return w;
}

bool Name::decodeValue(const uint8_t* value, size_t len) {
  clear();
  if (len > kNameMaxLen) return false;
  tlv::Decoder dec(value, len);
  tlv::Element e;
  while (dec.next(e)) {
    if (e.type == 0 || e.type > 0xFFFF || nComps_ >= kNameMaxComps) return false;
    offsets_[nComps_++] = static_cast<uint8_t>(e.wire - value);
  }
  if (dec.hasError()) {
    clear();
    return false;
  }
  memcpy(value_, value, len);
  len_ = static_cast<uint8_t>(len);
  return true;
}

void Name::encode(tlv::Encoder& enc) const { enc.appendTlv(tlv::Name, value_, len_); }

bool Name::component(size_t i, const uint8_t*& p, size_t& n) const {
  if (i >= nComps_) return false;
  tlv::Decoder dec(value_ + offsets_[i], byteLengthOfFirst(i + 1) - offsets_[i]);
  tlv::Element e;
  if (!dec.next(e)) return false;
  p = e.value;
  n = e.length;
  return true;
}

bool Name::componentEquals(size_t i, const char* text) const {
  const uint8_t* p;
  size_t n;
  return component(i, p, n) && n == strlen(text) && memcmp(p, text, n) == 0;
}

bool Name::componentAsNumber(size_t i, uint32_t& out) const {
  const uint8_t* p;
  size_t n;
  if (!component(i, p, n) || n == 0 || n > 9) return false;
  uint32_t v = 0;
  for (size_t j = 0; j < n; ++j) {
    if (p[j] < '0' || p[j] > '9') return false;
    v = v * 10 + (p[j] - '0');
  }
  out = v;
  return true;
}

bool Name::isPrefixOf(const Name& other) const {
  if (nComps_ > other.nComps_) return false;
  size_t n = other.byteLengthOfFirst(nComps_);
  return n == len_ && memcmp(value_, other.value_, len_) == 0;
}

bool Name::equals(const Name& other) const {
  return len_ == other.len_ && nComps_ == other.nComps_ && memcmp(value_, other.value_, len_) == 0;
}

Name Name::prefix(size_t nComps) const {
  Name p;
  if (nComps > nComps_) nComps = nComps_;
  size_t n = byteLengthOfFirst(nComps);
  memcpy(p.value_, value_, n);
  memcpy(p.offsets_, offsets_, nComps);
  p.len_ = static_cast<uint8_t>(n);
  p.nComps_ = static_cast<uint8_t>(nComps);
  return p;
}

uint32_t Name::hash() const {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len_; ++i) {
    h ^= value_[i];
    h *= 16777619u;
  }
  return h;
}

}  // namespace ndnmesh
