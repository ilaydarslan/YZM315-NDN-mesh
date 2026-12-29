// strategy.h - İletim stratejileri (Strategy tasarım deseni).
//
// İletici "Interest'i nereye göndereyim?" kararını bir strateji nesnesine bırakır.
// Böylece taşkın ve kendi kendine öğrenme stratejileri, iletici koduna
// dokunmadan değiştirilebilir (SOLID - O: genişlemeye açık, değişime kapalı).
// Çalışırken seri porttan "strateji taskin" / "strateji ogrenme" ile değiştirilir.
#pragma once

#include "packet.h"
#include "tables.h"

namespace ndnmesh {

class Forwarder;

class ForwardingStrategy {
 public:
  virtual ~ForwardingStrategy() = default;
  virtual const char* name() const = 0;
  // Yeni bir PIT kaydı açıldı: Interest nereye gönderilecek?
  virtual void afterReceiveInterest(Forwarder& fw, const Interest& interest, FaceId inFace,
                                    PitEntry& entry) = 0;
  // Data bu PIT kaydını karşıladı (kayıt silinmeden hemen önce).
  virtual void beforeSatisfyInterest(Forwarder& fw, const Data& data, FaceId inFace, PitEntry& entry) {
    (void)fw; (void)data; (void)inFace; (void)entry;
  }
  // PIT kaydının süresi Data gelmeden doldu.
  virtual void onInterestTimeout(Forwarder& fw, PitEntry& entry) { (void)fw; (void)entry; }
};

// Taşkın: her Interest tüm komşulara tek bir yayınla gönderilir.
class FloodingStrategy : public ForwardingStrategy {
 public:
  const char* name() const override { return "taskin"; }
  void afterReceiveInterest(Forwarder& fw, const Interest& interest, FaceId inFace, PitEntry& entry) override;
};

// Kendi kendine öğrenme (Shi ve diğ., 2017'nin sadeleştirilmiş hâli):
//  - FIB'de öğrenilmiş bir komşu varsa Interest yalnızca ona gönderilir,
//  - yoksa taşkın yapılır,
//  - Data hangi komşudan geldiyse o komşu FIB'e yazılır,
//  - FIB'deki komşuya giden Interest zaman aşımına uğrarsa kayıt silinir
//    (sonraki Interest'ler yeniden taşkınla yol arar -> G7).
class SelfLearningStrategy : public ForwardingStrategy {
 public:
  const char* name() const override { return "ogrenme"; }
  void afterReceiveInterest(Forwarder& fw, const Interest& interest, FaceId inFace, PitEntry& entry) override;
  void beforeSatisfyInterest(Forwarder& fw, const Data& data, FaceId inFace, PitEntry& entry) override;
  void onInterestTimeout(Forwarder& fw, PitEntry& entry) override;
};

}  // namespace ndnmesh
