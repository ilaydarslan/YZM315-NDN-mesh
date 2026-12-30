// packet.cpp - Interest / Data kodlama ve çözme.
#include "packet.h"

#include <string.h>

#include "sha256.h"

namespace ndnmesh {

namespace {
// Interest içinde tanıdığımız ama kullanmadığımız öğeler (yok sayılır).
bool isKnownIgnoredInterestElement(uint32_t type) {
  return type == 0x1E /*ForwardingHint*/ || type == 0x24 /*ApplicationParameters*/ ||
         type == 0x2C /*InterestSignatureInfo*/ || type == 0x2E /*InterestSignatureValue*/;
}
}  // namespace

uint32_t packetType(const uint8_t* wire, size_t len) {
  tlv::Decoder dec(wire, len);
  tlv::Element e;
  if (!dec.next(e) || !dec.atEnd()) return 0;
  return e.type;
}

// ---------------------------------------------------------------- Interest

size_t Interest::encode(uint8_t* buf, size_t cap) const {
  tlv::Encoder enc(buf, cap);
  size_t outer = enc.beginNested(tlv::Interest);
  name.encode(enc);
  if (canBePrefix) enc.appendEmptyTlv(tlv::CanBePrefix);
  if (mustBeFresh) enc.appendEmptyTlv(tlv::MustBeFresh);
  if (hasNonce) {
    uint8_t n[4] = {static_cast<uint8_t>(nonce >> 24), static_cast<uint8_t>(nonce >> 16),
                    static_cast<uint8_t>(nonce >> 8), static_cast<uint8_t>(nonce)};
    enc.appendTlv(tlv::Nonce, n, 4);
  }
  if (hasLifetime) enc.appendNonNegativeTlv(tlv::InterestLifetime, lifetimeMs);
  if (hasHopLimit) enc.appendTlv(tlv::HopLimit, &hopLimit, 1);
  enc.endNested(outer);
  return enc.ok() ? enc.size() : 0;
}

bool Interest::decode(const uint8_t* wire, size_t len) {
  *this = Interest();
  tlv::Decoder outerDec(wire, len);
  tlv::Element outer;
  if (!outerDec.next(outer) || outer.type != tlv::Interest || !outerDec.atEnd()) return false;

  tlv::Decoder dec(outer.value, outer.length);
  tlv::Element e;
  if (!dec.next(e) || e.type != tlv::Name || !name.decodeValue(e.value, e.length)) return false;

  while (dec.next(e)) {
    switch (e.type) {
      case tlv::CanBePrefix:
        canBePrefix = true;
        break;
      case tlv::MustBeFresh:
        mustBeFresh = true;
        break;
      case tlv::Nonce:
        if (e.length != 4) return false;
        hasNonce = true;
        nonce = (uint32_t(e.value[0]) << 24) | (uint32_t(e.value[1]) << 16) |
                (uint32_t(e.value[2]) << 8) | uint32_t(e.value[3]);
        break;
      case tlv::InterestLifetime: {
        uint64_t v;
        if (!tlv::readNonNegative(e.value, e.length, v) || v > 0xFFFFFFFFull) return false;
        hasLifetime = true;
        lifetimeMs = static_cast<uint32_t>(v);
        break;
      }
      case tlv::HopLimit:
        if (e.length != 1) return false;
        hasHopLimit = true;
        hopLimit = e.value[0];
        break;
      default:
        if (isKnownIgnoredInterestElement(e.type)) break;
        if (tlv::isCritical(e.type)) return false;  // tanınmayan kritik öğe
        break;                                      // tanınmayan kritik olmayan öğe: atla
    }
  }
  return !dec.hasError();
}

// ---------------------------------------------------------------- Data

bool Data::setContent(const uint8_t* p, size_t n) {
  if (n > kContentMax) return false;
  if (n > 0) memcpy(content, p, n);
  contentLen = n;
  return true;
}

bool Data::setContentText(const char* text) {
  return setContent(reinterpret_cast<const uint8_t*>(text), strlen(text));
}

size_t Data::encode(uint8_t* buf, size_t cap) const {
  tlv::Encoder enc(buf, cap);
  size_t outer = enc.beginNested(tlv::Data);
  size_t signedStart = enc.size();  // imzalanan kısım Name ile başlar
  name.encode(enc);
  if (hasFreshness) {
    size_t meta = enc.beginNested(tlv::MetaInfo);
    enc.appendNonNegativeTlv(tlv::FreshnessPeriod, freshnessMs);
    enc.endNested(meta);
  }
  enc.appendTlv(tlv::Content, content, contentLen);
  size_t sigInfo = enc.beginNested(tlv::SignatureInfo);
  enc.appendNonNegativeTlv(tlv::SignatureType, tlv::DigestSha256);
  enc.endNested(sigInfo);
  if (!enc.ok()) return 0;
  // DigestSha256: Name, MetaInfo, Content ve SignatureInfo'nun SHA-256 özeti.
  uint8_t digest[32];
  Sha256::hash(enc.data() + signedStart, enc.size() - signedStart, digest);
  enc.appendTlv(tlv::SignatureValue, digest, sizeof(digest));
  enc.endNested(outer);
  return enc.ok() ? enc.size() : 0;
}

Data::DecodeResult Data::decode(const uint8_t* wire, size_t len, bool verifyDigest) {
  *this = Data();
  tlv::Decoder outerDec(wire, len);
  tlv::Element outer;
  if (!outerDec.next(outer) || outer.type != tlv::Data || !outerDec.atEnd()) {
    return DecodeResult::Malformed;
  }
  tlv::Decoder dec(outer.value, outer.length);
  tlv::Element e;
  if (!dec.next(e) || e.type != tlv::Name || !name.decodeValue(e.value, e.length)) {
    return DecodeResult::Malformed;
  }
  const uint8_t* signedStart = e.wire;
  const uint8_t* signedEnd = nullptr;
  const uint8_t* sigValue = nullptr;
  size_t sigValueLen = 0;
  bool haveSigInfo = false;

  while (dec.next(e)) {
    switch (e.type) {
      case tlv::MetaInfo: {
        tlv::Decoder md(e.value, e.length);
        tlv::Element m;
        while (md.next(m)) {
          if (m.type == tlv::FreshnessPeriod) {
            uint64_t v;
            if (!tlv::readNonNegative(m.value, m.length, v) || v > 0xFFFFFFFFull) {
              return DecodeResult::Malformed;
            }
            hasFreshness = true;
            freshnessMs = static_cast<uint32_t>(v);
          } else if (m.type != tlv::ContentType && m.type != 0x1A /*FinalBlockId*/ &&
                     tlv::isCritical(m.type)) {
            return DecodeResult::Malformed;
          }
        }
        if (md.hasError()) return DecodeResult::Malformed;
        break;
      }
      case tlv::Content:
        if (!setContent(e.value, e.length)) return DecodeResult::Malformed;
        break;
      case tlv::SignatureInfo: {
        tlv::Decoder sd(e.value, e.length);
        tlv::Element s;
        if (!sd.next(s) || s.type != tlv::SignatureType) return DecodeResult::Malformed;
        uint64_t v;
        if (!tlv::readNonNegative(s.value, s.length, v) || v > 255) return DecodeResult::Malformed;
        signatureType = static_cast<uint8_t>(v);
        haveSigInfo = true;
        signedEnd = e.wire + e.wireLength;
        break;
      }
      case tlv::SignatureValue:
        sigValue = e.value;
        sigValueLen = e.length;
        break;
      default:
        if (tlv::isCritical(e.type)) return DecodeResult::Malformed;
        break;
    }
  }
  if (dec.hasError() || !haveSigInfo || sigValue == nullptr) return DecodeResult::Malformed;

  if (verifyDigest) {
    // Ağımızda tek imza türü DigestSha256'dır. Başka türü doğrulayamayız; kabul etseydik yalnızca tür
    // baytı bozulmuş bir paket imza denetiminden kaçardı.
    if (signatureType != tlv::DigestSha256 || sigValueLen != 32) return DecodeResult::BadSignature;
    uint8_t digest[32];
    Sha256::hash(signedStart, static_cast<size_t>(signedEnd - signedStart), digest);
    if (memcmp(digest, sigValue, 32) != 0) return DecodeResult::BadSignature;
  }
  return DecodeResult::Ok;
}

}  // namespace ndnmesh
