// tlv.h - NDN Paket Biçimi v0.3 TLV kodlayıcı / çözücü (Ek A alt kümesi).
//
// Her TLV öğesi: TLV-TYPE (VAR-NUMBER) + TLV-LENGTH (VAR-NUMBER) + TLV-VALUE.
// VAR-NUMBER: < 253 ise 1 bayt; 253 -> +2 bayt, 254 -> +4 bayt, 255 -> +8 bayt.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ndnmesh {
namespace tlv {

// Ek A'daki tip numaraları (NDN Paket Biçimi v0.3)
enum Type : uint32_t {
  Interest = 0x05,
  Data = 0x06,
  Name = 0x07,
  GenericNameComponent = 0x08,
  Nonce = 0x0A,
  InterestLifetime = 0x0C,
  MustBeFresh = 0x12,
  MetaInfo = 0x14,
  Content = 0x15,
  SignatureInfo = 0x16,
  SignatureValue = 0x17,
  ContentType = 0x18,
  FreshnessPeriod = 0x19,
  SignatureType = 0x1B,
  CanBePrefix = 0x21,
  HopLimit = 0x22,
};

enum SignatureTypeValue : uint8_t {
  DigestSha256 = 0,
};

// Bilinmeyen bir öğe "kritik" mi? 0-31 arası her zaman kritik; diğerlerinde
// en düşük bit 1 ise kritik. Kritik ve tanınmayan öğe görülürse paket reddedilir.
inline bool isCritical(uint32_t type) { return type <= 31 || (type & 1u) != 0; }

// Çözülmüş bir TLV öğesi (değer, giriş tamponunu gösterir; kopya yoktur).
struct Element {
  uint32_t type = 0;
  const uint8_t* value = nullptr;
  size_t length = 0;
  const uint8_t* wire = nullptr;  // öğenin başı (TYPE dahil)
  size_t wireLength = 0;          // TYPE + LENGTH + VALUE
};

// VAR-NUMBER okur; başarısızsa false.
bool readVarNumber(const uint8_t*& pos, const uint8_t* end, uint64_t& out);
// NonNegativeInteger (1, 2, 4 veya 8 bayt, büyük-endian) okur.
bool readNonNegative(const uint8_t* value, size_t length, uint64_t& out);
size_t varNumberSize(uint64_t v);

// Bir tamponu sırayla TLV öğelerine ayırır.
class Decoder {
 public:
  Decoder(const uint8_t* buf, size_t len) : pos_(buf), end_(buf + len) {}
  // Sıradaki öğeyi okur. Tampon bittiyse veya hata varsa false döner.
  bool next(Element& e);
  bool atEnd() const { return pos_ == end_; }
  bool hasError() const { return error_; }

 private:
  const uint8_t* pos_;
  const uint8_t* end_;
  bool error_ = false;
};

// Sabit boyutlu bir tampona TLV yazar. Yer kalmazsa ok() false olur.
class Encoder {
 public:
  Encoder(uint8_t* buf, size_t cap) : buf_(buf), cap_(cap) {}

  void appendVarNumber(uint64_t v);
  void appendRaw(const uint8_t* p, size_t n);
  void appendTlv(uint32_t type, const uint8_t* value, size_t len);
  void appendEmptyTlv(uint32_t type) { appendTlv(type, nullptr, 0); }
  void appendNonNegativeTlv(uint32_t type, uint64_t v);

  // İç içe öğe: begin -> içerik yaz -> end. Uzunluk sonradan yerleştirilir.
  size_t beginNested(uint32_t type);
  void endNested(size_t marker);

  bool ok() const { return ok_; }
  size_t size() const { return pos_; }
  const uint8_t* data() const { return buf_; }
  uint8_t* mutableData() { return buf_; }

 private:
  bool reserve(size_t n);
  uint8_t* buf_;
  size_t cap_;
  size_t pos_ = 0;
  bool ok_ = true;
};

}  // namespace tlv
}  // namespace ndnmesh
