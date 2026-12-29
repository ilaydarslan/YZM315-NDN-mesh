// name.h - NDN adı (/mesh/A/temp/42 gibi).
//
// Ad, Name TLV'sinin değer kısmı (bileşen TLV'lerinin art arda dizisi) olarak
// sabit boyutlu bir dizide tutulur. Böylece önek karşılaştırması tek bir memcmp ile
// yapılır ve hiç dinamik bellek kullanılmaz.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "tlv.h"

namespace ndnmesh {

class Name {
 public:
  Name() = default;

  void clear() { len_ = 0; nComps_ = 0; }

  // Bileşen ekleme (yer kalmazsa false)
  bool append(const uint8_t* p, size_t n, uint32_t type = tlv::GenericNameComponent);
  bool append(const char* text);
  bool appendNumber(uint32_t n);  // ondalık metin olarak: 42 -> "42"

  // "/mesh/A/temp/42" biçimindeki URI'den ad üretir (%XX çözülür).
  static bool fromUri(const char* uri, Name& out);
  // Adı URI olarak yazar; yazılan karakter sayısını döner.
  size_t toUri(char* out, size_t cap) const;

  // Name TLV-VALUE'dan çözer / Name TLV'si olarak kodlar.
  bool decodeValue(const uint8_t* value, size_t len);
  void encode(tlv::Encoder& enc) const;

  size_t size() const { return nComps_; }
  bool empty() const { return nComps_ == 0; }
  bool component(size_t i, const uint8_t*& p, size_t& n) const;
  bool componentEquals(size_t i, const char* text) const;
  // Bileşen ondalık bir sayıysa değerini verir.
  bool componentAsNumber(size_t i, uint32_t& out) const;

  bool isPrefixOf(const Name& other) const;
  bool equals(const Name& other) const;
  Name prefix(size_t nComps) const;  // ilk nComps bileşen
  uint32_t hash() const;             // FNV-1a (DNL için)

  const uint8_t* wireValue() const { return value_; }
  size_t wireValueLength() const { return len_; }

 private:
  size_t byteLengthOfFirst(size_t k) const { return k < nComps_ ? offsets_[k] : len_; }

  uint8_t value_[kNameMaxLen] = {};
  uint8_t offsets_[kNameMaxComps] = {};  // her bileşen TLV'sinin başlangıcı
  uint8_t len_ = 0;
  uint8_t nComps_ = 0;
};

}  // namespace ndnmesh
