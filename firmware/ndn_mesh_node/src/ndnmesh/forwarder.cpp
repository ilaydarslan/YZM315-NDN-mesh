// forwarder.cpp - NDN iletici gerçeklemesi.
#include "forwarder.h"

#include <string.h>

namespace ndnmesh {

Forwarder::Forwarder(Platform& platform, PacketSender& link) : platform_(platform), link_(link) {}

void Forwarder::registerPrefix(const Name& prefix) {
  fib_.upsert(prefix, kFaceApp, false, now());
  emit("FIB_ADD", '-', &prefix, 0, kFaceApp, static_cast<int32_t>(fib_.used()), "uretici");
}

void Forwarder::emit(const char* kind, char pkt, const Name* name, uint32_t nonce, FaceId face, int32_t value,
                     const char* info) {
  if (sink_ == nullptr) return;
  Event ev;
  ev.kind = kind;
  ev.pkt = pkt;
  ev.name = name;
  ev.nonce = nonce;
  ev.face = face;
  ev.value = value;
  ev.info = info;
  sink_->onEvent(ev);
}

void Forwarder::drop(char pkt, const Name* name, uint32_t nonce, FaceId face, const char* reason) {
  ++stats_.drops;
  emit("DROP", pkt, name, nonce, face, 0, reason);
}

// ---------------------------------------------------------------- girdiler

void Forwarder::receivePacket(FaceId inFace, const uint8_t* wire, size_t len) {
  uint32_t type = packetType(wire, len);
  if (type == tlv::Interest) {
    Interest interest;
    if (!interest.decode(wire, len)) {
      drop('I', nullptr, 0, inFace, "bozuk_paket");
      return;
    }
    ++stats_.rxInterest;
    emit("RX", 'I', &interest.name, interest.nonce, inFace, interest.hasHopLimit ? interest.hopLimit : -1);
    processInterest(inFace, interest);
  } else if (type == tlv::Data) {
    Data data;
    Data::DecodeResult r = data.decode(wire, len, true);
    if (r == Data::DecodeResult::BadSignature) {
      drop('D', &data.name, 0, inFace, "imza_hatali");
      return;
    }
    if (r != Data::DecodeResult::Ok) {
      drop('D', nullptr, 0, inFace, "bozuk_paket");
      return;
    }
    ++stats_.rxData;
    emit("RX", 'D', &data.name, 0, inFace, static_cast<int32_t>(len));
    processData(inFace, data, wire, len);
  } else {
    drop('-', nullptr, 0, inFace, "bilinmeyen_tip");
  }
}

void Forwarder::expressInterest(Interest& interest) {
  if (!interest.hasNonce) {
    interest.hasNonce = true;
    interest.nonce = platform_.random32();
  }
  processInterest(kFaceApp, interest);
}

void Forwarder::putData(const Data& data) {
  size_t len = data.encode(dataScratch_, sizeof(dataScratch_));
  if (len == 0) {
    drop('D', &data.name, 0, kFaceApp, "kodlanamadi");
    return;
  }
  processData(kFaceApp, data, dataScratch_, len);
}

// ---------------------------------------------------------------- Interest

void Forwarder::processInterest(FaceId inFace, Interest& interest) {
  const uint32_t t = now();
  const bool fromApp = (inFace == kFaceApp);

  // G4: HopLimit. Komşudan 0 gelirse düşür; değilse bir azalt.
  if (interest.hasHopLimit && !fromApp) {
    if (interest.hopLimit == 0) {
      drop('I', &interest.name, interest.nonce, inFace, "hoplimit_0");
      return;
    }
    --interest.hopLimit;
  }
  // Azaltınca 0 olduysa yerelde karşılanabilir ama komşulara iletilmez.
  const bool mayForward = !(interest.hasHopLimit && interest.hopLimit == 0);

  // G4: aynı ad + Nonce daha önce görüldüyse (döngü ya da yinelenen yayın) düşür.
  const uint32_t nameHash = interest.name.hash();
  if (dnl_.has(nameHash, interest.nonce, t) || pit_.hasNonce(interest.name, interest.nonce)) {
    drop('I', &interest.name, interest.nonce, inFace, "tekrar_nonce");
    return;
  }

  // CS: önbellekte varsa doğrudan yanıtla.
  if (const CsEntry* hit = cs_.find(interest, t)) {
    ++stats_.csHits;
    emit("CS_HIT", 'I', &interest.name, interest.nonce, inFace);
    dnl_.add(nameHash, interest.nonce, t);
    if (fromApp) {
      deliverDataToApp(hit->wire, hit->len);
    } else {
      schedule(inFace, hit->wire, hit->len, platform_.randomBetween(kDataDelayMinMs, kDataDelayMaxMs), 'D',
               hit->name, 0);
    }
    return;
  }

  // PIT: aynı ad zaten bekleniyorsa birleştir (yeniden iletme).
  const uint32_t expiry = t + interest.lifetime();
  if (PitEntry* existing = pit_.find(interest)) {
    existing->addInRecord(inFace, interest.nonce, expiry);
    emit("AGG", 'I', &interest.name, interest.nonce, inFace, existing->nIn);
    return;
  }
  PitEntry* entry = pit_.insert(interest, t);
  if (entry == nullptr) {
    drop('I', &interest.name, interest.nonce, inFace, "pit_dolu");
    return;
  }
  entry->addInRecord(inFace, interest.nonce, expiry);

  // Yerel üretici bu adı sunuyor mu?
  FibEntry* route = fib_.longestPrefixMatch(interest.name);
  if (route != nullptr && route->nextHop == kFaceApp) {
    entry->addOutRecord(kFaceApp);
    if (app_ != nullptr) app_->onInterest(interest);  // üretici putData() çağırabilir
    return;
  }
  if (!mayForward) {
    drop('I', &interest.name, interest.nonce, inFace, "hoplimit_bitti");
    retire(*entry);
    return;
  }
  if (strategy_ == nullptr) {
    drop('I', &interest.name, interest.nonce, inFace, "strateji_yok");
    retire(*entry);
    return;
  }
  strategy_->afterReceiveInterest(*this, interest, inFace, *entry);
}

void Forwarder::sendInterest(PitEntry& entry, const Interest& interest, FaceId dst, FaceId inFace) {
  size_t len = interest.encode(interestScratch_, sizeof(interestScratch_));
  if (len == 0) {
    drop('I', &interest.name, interest.nonce, dst, "kodlanamadi");
    return;
  }
  entry.addOutRecord(dst);
  // G6: yeniden yayından önce 5-50 ms rastgele gecikme (kendi Interest'imiz için gecikme yok).
  uint32_t delay = (inFace == kFaceApp) ? 0 : platform_.randomBetween(kForwardDelayMinMs, kForwardDelayMaxMs);
  schedule(dst, interestScratch_, len, delay, 'I', interest.name, interest.nonce);
}

// ---------------------------------------------------------------- Data

void Forwarder::processData(FaceId inFace, const Data& data, const uint8_t* wire, size_t len) {
  const uint32_t t = now();
  FaceId faces[kPitMaxFaces * 2];
  size_t nFaces = 0;
  bool toApp = false;
  bool matched = false;

  for (size_t i = 0; i < pit_.capacity(); ++i) {
    PitEntry* e = pit_.at(i);
    if (!Pit::matches(*e, data)) continue;
    matched = true;
    if (strategy_ != nullptr) strategy_->beforeSatisfyInterest(*this, data, inFace, *e);
    for (uint8_t k = 0; k < e->nIn; ++k) {
      FaceId f = e->in[k].face;
      if (f == inFace) continue;
      if (f == kFaceApp) {
        toApp = true;
        continue;
      }
      bool seen = false;
      for (size_t j = 0; j < nFaces; ++j) seen = seen || faces[j] == f;
      if (!seen && nFaces < sizeof(faces)) faces[nFaces++] = f;
    }
    ++stats_.satisfied;
    emit("SAT", 'D', &data.name, 0, inFace, static_cast<int32_t>(t - e->createdMs));
    retire(*e);
  }

  // G5: PIT'te karşılığı olmayan Data düşürülür (ve önbelleğe alınmaz).
  if (!matched) {
    drop('D', &data.name, 0, inFace, "istenmemis_data");
    return;
  }
  cs_.insert(data, wire, len, t);

  uint32_t delay = platform_.randomBetween(kDataDelayMinMs, kDataDelayMaxMs);
  if (nFaces == 1) {
    schedule(faces[0], wire, len, delay, 'D', data.name, 0);  // tek alıcı: ona özel
  } else if (nFaces > 1) {
    schedule(kFaceBroadcast, wire, len, delay, 'D', data.name, 0);  // birden çok: tek yayın
  }
  if (toApp && app_ != nullptr) app_->onData(data);
}

void Forwarder::deliverDataToApp(const uint8_t* wire, size_t len) {
  if (app_ == nullptr) return;
  Data data;
  if (data.decode(wire, len, false) == Data::DecodeResult::Ok) app_->onData(data);
}

void Forwarder::retire(PitEntry& entry) {
  const uint32_t t = now();
  const uint32_t h = entry.name.hash();
  for (uint8_t i = 0; i < entry.nIn; ++i) dnl_.add(h, entry.in[i].nonce, t);
  pit_.erase(&entry);
}

// ---------------------------------------------------------------- gönderim ve zamanlayıcılar

void Forwarder::schedule(FaceId dst, const uint8_t* wire, size_t len, uint32_t delayMs, char pkt,
                         const Name& name, uint32_t nonce) {
  if (delayMs > 0 && len <= kMaxPacket) {
    for (auto& q : queue_) {
      if (q.used) continue;
      q.used = true;
      q.due = now() + delayMs;
      q.dst = dst;
      q.pkt = pkt;
      q.nonce = nonce;
      q.name = name;
      q.len = static_cast<uint16_t>(len);
      memcpy(q.wire, wire, len);
      return;
    }
  }
  transmit(dst, wire, len, pkt, name, nonce);  // gecikme yok ya da kuyruk dolu
}

void Forwarder::transmit(FaceId dst, const uint8_t* wire, size_t len, char pkt, const Name& name,
                         uint32_t nonce) {
  if (!link_.sendPacket(dst, wire, len)) {
    drop(pkt, &name, nonce, dst, "gonderilemedi");
    return;
  }
  if (pkt == 'I') {
    ++stats_.txInterest;
  } else {
    ++stats_.txData;
  }
  emit("TX", pkt, &name, nonce, dst, static_cast<int32_t>(len));
}

void Forwarder::resetState() {
  for (size_t i = 0; i < pit_.capacity(); ++i) pit_.erase(pit_.at(i));
  for (size_t i = 0; i < fib_.capacity(); ++i) {
    FibEntry* e = fib_.at(i);
    if (e->used && e->learned) e->used = false;  // sabit (uygulama) yolları kalır
  }
  cs_.clear();
  for (auto& q : queue_) q.used = false;
  dnl_ = DeadNonceList();
}

void Forwarder::tick() {
  const uint32_t t = now();
  for (auto& q : queue_) {
    if (q.used && timeReached(t, q.due)) {
      q.used = false;
      transmit(q.dst, q.wire, q.len, q.pkt, q.name, q.nonce);
    }
  }
  for (size_t i = 0; i < pit_.capacity(); ++i) {
    PitEntry* e = pit_.at(i);
    if (!e->used || !timeReached(t, e->expiry)) continue;
    ++stats_.timeouts;
    if (strategy_ != nullptr) strategy_->onInterestTimeout(*this, *e);
    emit("TIMEOUT", 'I', &e->name, e->nIn > 0 ? e->in[0].nonce : 0, e->nOut > 0 ? e->out[0] : kFaceNone,
         static_cast<int32_t>(t - e->createdMs));
    retire(*e);
  }
}

}  // namespace ndnmesh
