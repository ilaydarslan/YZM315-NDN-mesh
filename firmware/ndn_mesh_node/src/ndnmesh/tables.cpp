// tables.cpp - PIT, FIB, CS ve Dead Nonce List gerçeklemesi.
#include "tables.h"

#include <string.h>

namespace ndnmesh {

// ---------------------------------------------------------------- PitEntry

bool PitEntry::addInRecord(FaceId face, uint32_t nonce, uint32_t exp) {
  for (uint8_t i = 0; i < nIn; ++i) {
    if (in[i].face == face) {  // aynı yüzden yeniden gönderim: kaydı tazele
      in[i].nonce = nonce;
      in[i].expiry = exp;
      if (!timeReached(expiry, exp)) expiry = exp;
      return true;
    }
  }
  if (nIn >= kPitMaxFaces) return false;
  in[nIn++] = InRecord{face, nonce, exp};
  if (!timeReached(expiry, exp)) expiry = exp;
  return true;
}

void PitEntry::addOutRecord(FaceId face) {
  for (uint8_t i = 0; i < nOut; ++i) {
    if (out[i] == face) return;
  }
  if (nOut < kPitMaxFaces) out[nOut++] = face;
}

bool PitEntry::hasInFace(FaceId face) const {
  for (uint8_t i = 0; i < nIn; ++i) {
    if (in[i].face == face) return true;
  }
  return false;
}

bool PitEntry::hasNonce(uint32_t nonce) const {
  for (uint8_t i = 0; i < nIn; ++i) {
    if (in[i].nonce == nonce) return true;
  }
  return false;
}

// ---------------------------------------------------------------- Pit

PitEntry* Pit::find(const Interest& interest) {
  for (auto& e : entries_) {
    if (e.used && e.canBePrefix == interest.canBePrefix && e.mustBeFresh == interest.mustBeFresh &&
        e.name.equals(interest.name)) {
      return &e;
    }
  }
  return nullptr;
}

PitEntry* Pit::insert(const Interest& interest, uint32_t now) {
  for (auto& e : entries_) {
    if (!e.used) {
      e = PitEntry();
      e.used = true;
      e.name = interest.name;
      e.canBePrefix = interest.canBePrefix;
      e.mustBeFresh = interest.mustBeFresh;
      e.createdMs = now;
      e.expiry = now;
      return &e;
    }
  }
  return nullptr;
}

bool Pit::hasNonce(const Name& name, uint32_t nonce) const {
  for (const auto& e : entries_) {
    if (e.used && e.name.equals(name) && e.hasNonce(nonce)) return true;
  }
  return false;
}

bool Pit::matches(const PitEntry& e, const Data& data) {
  if (!e.used) return false;
  if (e.name.equals(data.name)) return true;
  return e.canBePrefix && e.name.isPrefixOf(data.name);
}

size_t Pit::used() const {
  size_t n = 0;
  for (const auto& e : entries_) n += e.used ? 1 : 0;
  return n;
}

// ---------------------------------------------------------------- Fib

FibEntry* Fib::longestPrefixMatch(const Name& name) {
  FibEntry* best = nullptr;
  for (auto& e : entries_) {
    if (e.used && e.prefix.isPrefixOf(name) && (best == nullptr || e.prefix.size() > best->prefix.size())) {
      best = &e;
    }
  }
  return best;
}

int Fib::upsert(const Name& prefix, FaceId nextHop, bool learned, uint32_t now) {
  FibEntry* slot = nullptr;
  for (auto& e : entries_) {
    if (e.used && e.prefix.equals(prefix)) {
      if (e.nextHop == nextHop) {
        e.updatedMs = now;
        return 0;
      }
      slot = &e;
      break;
    }
  }
  if (slot == nullptr) {
    for (auto& e : entries_) {
      if (!e.used) {
        slot = &e;
        break;
      }
    }
  }
  if (slot == nullptr && learned) {  // dolu: en eski öğrenilmiş kaydı feda et
    for (auto& e : entries_) {
      if (e.learned && (slot == nullptr || !timeReached(e.updatedMs, slot->updatedMs))) slot = &e;
    }
  }
  if (slot == nullptr) return -1;
  slot->used = true;
  slot->prefix = prefix;
  slot->nextHop = nextHop;
  slot->learned = learned;
  slot->updatedMs = now;
  return 1;
}

bool Fib::remove(const Name& prefix) {
  for (auto& e : entries_) {
    if (e.used && e.prefix.equals(prefix)) {
      e.used = false;
      return true;
    }
  }
  return false;
}

size_t Fib::used() const {
  size_t n = 0;
  for (const auto& e : entries_) n += e.used ? 1 : 0;
  return n;
}

// ---------------------------------------------------------------- Cs

const CsEntry* Cs::find(const Interest& interest, uint32_t now) {
  if (!enabled_) return nullptr;
  for (auto& e : entries_) {
    if (!e.used) continue;
    bool nameOk = interest.canBePrefix ? interest.name.isPrefixOf(e.name) : interest.name.equals(e.name);
    if (!nameOk) continue;
    if (interest.mustBeFresh && timeReached(now, e.staleAt)) continue;
    e.lastUsed = now;
    return &e;
  }
  return nullptr;
}

void Cs::insert(const Data& data, const uint8_t* wire, size_t len, uint32_t now) {
  if (!enabled_ || len > kMaxPacket) return;
  CsEntry* slot = nullptr;
  for (auto& e : entries_) {
    if (e.used && e.name.equals(data.name)) {
      slot = &e;
      break;
    }
  }
  if (slot == nullptr) {
    for (auto& e : entries_) {
      if (!e.used) {
        slot = &e;
        break;
      }
    }
  }
  if (slot == nullptr) {  // LRU: en uzun süredir kullanılmayanı çıkar
    for (auto& e : entries_) {
      if (slot == nullptr || !timeReached(e.lastUsed, slot->lastUsed)) slot = &e;
    }
  }
  slot->used = true;
  slot->name = data.name;
  slot->staleAt = now + (data.hasFreshness ? data.freshnessMs : 0);
  slot->lastUsed = now;
  slot->len = static_cast<uint16_t>(len);
  memcpy(slot->wire, wire, len);
}

void Cs::clear() {
  for (auto& e : entries_) e.used = false;
}

size_t Cs::used() const {
  size_t n = 0;
  for (const auto& e : entries_) n += e.used ? 1 : 0;
  return n;
}

// ---------------------------------------------------------------- DeadNonceList

void DeadNonceList::add(uint32_t nameHash, uint32_t nonce, uint32_t now) {
  items_[next_] = Item{nameHash, nonce, now + kDnlLifetimeMs, true};
  next_ = (next_ + 1) % kDnlSize;
}

bool DeadNonceList::has(uint32_t nameHash, uint32_t nonce, uint32_t now) const {
  for (const auto& it : items_) {
    if (it.used && it.nameHash == nameHash && it.nonce == nonce && !timeReached(now, it.expiry)) return true;
  }
  return false;
}

}  // namespace ndnmesh
