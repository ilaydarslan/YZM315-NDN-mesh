// packet.h - Interest ve Data paketleri (NDN Paket Biçimi v0.3, Ek A alt kümesi).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "name.h"

namespace ndnmesh {

// Tamponun başındaki paketin TLV tipini döner (Interest=0x05, Data=0x06); bozuksa 0.
uint32_t packetType(const uint8_t* wire, size_t len);

struct Interest {
  Name name;
  bool canBePrefix = false;
  bool mustBeFresh = false;
  bool hasNonce = false;
  uint32_t nonce = 0;  // 4 baytlık rastgele değer
  bool hasLifetime = false;
  uint32_t lifetimeMs = kDefaultInterestLifetimeMs;
  bool hasHopLimit = false;
  uint8_t hopLimit = 0;

  uint32_t lifetime() const { return hasLifetime ? lifetimeMs : kDefaultInterestLifetimeMs; }

  // Kodlanan bayt sayısını döner; tampon yetmezse 0.
  size_t encode(uint8_t* buf, size_t cap) const;
  // Çözme başarısızsa false (bozuk paket veya tanınmayan kritik öğe).
  bool decode(const uint8_t* wire, size_t len);
};

struct Data {
  enum class DecodeResult { Ok, Malformed, BadSignature };

  Name name;
  bool hasFreshness = false;
  uint32_t freshnessMs = 0;
  uint8_t content[kContentMax] = {};
  size_t contentLen = 0;
  uint8_t signatureType = tlv::DigestSha256;

  bool setContent(const uint8_t* p, size_t n);
  bool setContentText(const char* text);

  // DigestSha256 imzasıyla kodlar; kodlanan bayt sayısı veya 0.
  size_t encode(uint8_t* buf, size_t cap) const;
  // verifyDigest=true ise DigestSha256 imzasını doğrular; başka türde imza BadSignature sayılır.
  DecodeResult decode(const uint8_t* wire, size_t len, bool verifyDigest = true);
};

}  // namespace ndnmesh
