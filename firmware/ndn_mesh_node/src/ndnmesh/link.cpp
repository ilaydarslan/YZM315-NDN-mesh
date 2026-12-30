// link.cpp - Bağlantı başlığı ve komşu filtresi.
#include "link.h"

#include <string.h>

namespace ndnmesh {

bool NeighborFilter::set(const char* ids) {
  size_t n = 0;
  for (const char* p = ids; *p != '\0'; ++p) {
    if (*p < 'A' || *p > 'Z') continue;  // boşluk, virgül vb. atla
    if (n >= kMaxNeighbors) return false;
    ids_[n++] = *p;
  }
  ids_[n] = '\0';
  return true;
}

bool NeighborFilter::allows(FaceId id) const {
  for (const char* p = ids_; *p != '\0'; ++p) {
    if (static_cast<FaceId>(*p) == id) return true;
  }
  return false;
}

bool LinkLayer::sendPacket(FaceId dst, const uint8_t* pkt, size_t len) {
  if (down_ || len > kMaxPacket) return false;
  frameBuf_[0] = kLinkMagic;
  frameBuf_[1] = kLinkVersion;
  frameBuf_[2] = static_cast<uint8_t>(self_);
  frameBuf_[3] = (dst == kFaceBroadcast) ? '*' : dst;
  memcpy(frameBuf_ + kLinkHeaderLen, pkt, len);
  return raw_.sendRaw(frameBuf_, kLinkHeaderLen + len);
}

bool LinkLayer::sendText(uint8_t kind, FaceId dst, const char* text) {
  size_t len = strlen(text);
  if (len > kMaxPacket) len = kMaxPacket;
  frameBuf_[0] = kLinkMagic;
  frameBuf_[1] = kind;
  frameBuf_[2] = static_cast<uint8_t>(self_);
  frameBuf_[3] = dst;
  memcpy(frameBuf_ + kLinkHeaderLen, text, len);
  return raw_.sendRaw(frameBuf_, kLinkHeaderLen + len);
}

bool LinkLayer::isText(const uint8_t* frame, size_t len) {
  return len > kLinkHeaderLen && frame[0] == kLinkMagic && (frame[1] == kLinkCommand || frame[1] == kLinkReply);
}

bool LinkLayer::acceptText(const uint8_t* frame, size_t len, uint8_t& kind, FaceId& from, char* text,
                           size_t cap) const {
  if (!isText(frame, len) || frame[3] != static_cast<uint8_t>(self_) || !isNeighborFace(frame[2])) return false;
  size_t n = len - kLinkHeaderLen;
  if (n > cap - 1) n = cap - 1;
  memcpy(text, frame + kLinkHeaderLen, n);
  text[n] = '\0';
  kind = frame[1];
  from = frame[2];
  return true;
}

LinkLayer::Verdict LinkLayer::acceptFrame(const uint8_t* frame, size_t len, FaceId& from, const uint8_t*& pkt,
                                          size_t& pktLen, const char*& reason) const {
  reason = "";
  if (down_) return Verdict::Ignore;
  if (len <= kLinkHeaderLen || frame[0] != kLinkMagic || frame[1] != kLinkVersion) {
    reason = "bozuk_baslik";
    return Verdict::Reject;
  }
  const FaceId src = frame[2];
  const uint8_t dst = frame[3];
  if (src == static_cast<FaceId>(self_)) return Verdict::Ignore;  // çok noktaya yayının kendi yankısı
  if (!isNeighborFace(src)) {
    reason = "bozuk_baslik";
    return Verdict::Reject;
  }
  if (filterEnabled_ && !filter_.allows(src)) {
    from = src;
    reason = "komsu_degil";  // menzil dışını yazılımla taklit eden filtre
    return Verdict::Reject;
  }
  if (dst != '*' && dst != static_cast<uint8_t>(self_)) return Verdict::Ignore;  // başka komşuya özel
  from = src;
  pkt = frame + kLinkHeaderLen;
  pktLen = len - kLinkHeaderLen;
  return Verdict::Accept;
}

}  // namespace ndnmesh
