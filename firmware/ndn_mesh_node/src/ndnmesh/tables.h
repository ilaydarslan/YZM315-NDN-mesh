// tables.h - İleticinin üç tablosu (PIT, FIB, CS) ve Dead Nonce List.
//
// Hepsi sabit boyutlu dizilerdir (G3): new/malloc yoktur, bellek büyümez.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "name.h"
#include "packet.h"

namespace ndnmesh {

// ---------------------------------------------------------------- Yüzler
// Yüz (face) kimliği tek bayttır:
//   kFaceApp       : yerel uygulama (üretici / tüketici)
//   'A'..'Z'       : komşu düğüm (komşu başına bir mantıksal yüz)
//   kFaceBroadcast : tüm komşulara tek bir yayın
using FaceId = uint8_t;
constexpr FaceId kFaceNone = 0;
constexpr FaceId kFaceApp = 1;
constexpr FaceId kFaceBroadcast = '*';
inline bool isNeighborFace(FaceId f) { return f >= 'A' && f <= 'Z'; }

// Saat taşmasına dayanıklı zaman karşılaştırması (millis() ~49 günde sıfırlanır).
inline bool timeReached(uint32_t now, uint32_t t) { return static_cast<int32_t>(now - t) >= 0; }

// ---------------------------------------------------------------- PIT
struct InRecord {
  FaceId face = kFaceNone;
  uint32_t nonce = 0;
  uint32_t expiry = 0;
};

struct PitEntry {
  bool used = false;
  Name name;
  bool canBePrefix = false;
  bool mustBeFresh = false;
  uint32_t createdMs = 0;
  uint32_t expiry = 0;
  InRecord in[kPitMaxFaces];
  uint8_t nIn = 0;
  FaceId out[kPitMaxFaces] = {};
  uint8_t nOut = 0;
  // Kendi kendine öğrenme için: Interest FIB'deki bir komşuya mı gönderildi?
  bool forwardedViaFib = false;
  FaceId fibNextHop = kFaceNone;

  bool addInRecord(FaceId face, uint32_t nonce, uint32_t expiry);
  void addOutRecord(FaceId face);
  bool hasInFace(FaceId face) const;
  bool hasNonce(uint32_t nonce) const;
};

class Pit {
 public:
  PitEntry* find(const Interest& interest);           // aynı ad + aynı seçiciler
  PitEntry* insert(const Interest& interest, uint32_t now);  // dolu ise nullptr
  bool hasNonce(const Name& name, uint32_t nonce) const;     // döngü/tekrar tespiti
  static bool matches(const PitEntry& e, const Data& data);  // Data bu kaydı karşılar mı?
  void erase(PitEntry* e) { e->used = false; }
  size_t used() const;
  size_t capacity() const { return kPitSize; }
  PitEntry* at(size_t i) { return &entries_[i]; }

 private:
  PitEntry entries_[kPitSize];
};

// ---------------------------------------------------------------- FIB
struct FibEntry {
  bool used = false;
  Name prefix;
  FaceId nextHop = kFaceNone;
  bool learned = false;  // kendi kendine öğrenmeyle mi eklendi?
  uint32_t updatedMs = 0;
};

class Fib {
 public:
  // En uzun önek eşleşmesi.
  FibEntry* longestPrefixMatch(const Name& name);
  // Ekler veya günceller. Dolu ise en eski öğrenilmiş kaydın yerine yazar.
  // Döner: 0 değişmedi, 1 yeni/güncellendi, -1 yer yok.
  int upsert(const Name& prefix, FaceId nextHop, bool learned, uint32_t now);
  bool remove(const Name& prefix);
  size_t used() const;
  size_t capacity() const { return kFibSize; }
  FibEntry* at(size_t i) { return &entries_[i]; }

 private:
  FibEntry entries_[kFibSize];
};

// ---------------------------------------------------------------- CS
struct CsEntry {
  bool used = false;
  Name name;
  uint32_t staleAt = 0;  // bu andan sonra "bayat" (MustBeFresh karşılanmaz)
  uint32_t lastUsed = 0;
  uint16_t len = 0;
  uint8_t wire[kMaxPacket] = {};
};

class Cs {
 public:
  void setEnabled(bool on) { enabled_ = on; }
  bool enabled() const { return enabled_; }
  const CsEntry* find(const Interest& interest, uint32_t now);
  void insert(const Data& data, const uint8_t* wire, size_t len, uint32_t now);
  void clear();
  size_t used() const;
  size_t capacity() const { return kCsSize; }

 private:
  CsEntry entries_[kCsSize];
  bool enabled_ = true;
};

// ---------------------------------------------------------------- Dead Nonce List
// PIT kaydı silindikten sonra da aynı (ad, Nonce) çiftinin bir süre "görüldü"
// sayılmasını sağlar; geç gelen döngü kopyaları böylece yakalanır (G4).
class DeadNonceList {
 public:
  void add(uint32_t nameHash, uint32_t nonce, uint32_t now);
  bool has(uint32_t nameHash, uint32_t nonce, uint32_t now) const;

 private:
  struct Item {
    uint32_t nameHash = 0;
    uint32_t nonce = 0;
    uint32_t expiry = 0;
    bool used = false;
  };
  Item items_[kDnlSize];
  size_t next_ = 0;
};

}  // namespace ndnmesh
