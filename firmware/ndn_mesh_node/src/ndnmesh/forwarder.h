// forwarder.h - NDN iletici (PIT, FIB, CS ve iletim stratejisi). G3, G4, G5, G6, G9.
//
// Paket akışı:
//   Interest:  RX -> HopLimit -> tekrar (Nonce) kontrolü -> CS -> PIT -> yerel üretici mi?
//              -> strateji (taşkın / öğrenme) -> rastgele gecikme -> TX
//   Data:      RX -> imza (DigestSha256) -> PIT eşleşmesi (yoksa düşür) -> CS'e yaz
//              -> strateji (öğrenme) -> PIT'teki giriş yüzlerine TX
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "interfaces.h"
#include "packet.h"
#include "strategy.h"
#include "tables.h"

namespace ndnmesh {

struct ForwarderStats {
  uint32_t rxInterest = 0, rxData = 0;
  uint32_t txInterest = 0, txData = 0;
  uint32_t drops = 0, csHits = 0, satisfied = 0, timeouts = 0;
};

class Forwarder {
 public:
  Forwarder(Platform& platform, PacketSender& link);

  void setStrategy(ForwardingStrategy* strategy) { strategy_ = strategy; }
  ForwardingStrategy* strategy() const { return strategy_; }
  void setAppFace(AppFace* app) { app_ = app; }
  void setEventSink(EventSink* sink) { sink_ = sink; }
  void setCsEnabled(bool on) { cs_.setEnabled(on); }
  bool csEnabled() const { return cs_.enabled(); }
  // Yerel üreticinin önekini FIB'e kaydeder: /mesh/A -> uygulama yüzü
  void registerPrefix(const Name& prefix);

  // Girdiler
  void receivePacket(FaceId inFace, const uint8_t* wire, size_t len);  // komşudan
  void expressInterest(Interest& interest);  // yerel tüketiciden (Nonce'u burada atanır)
  void putData(const Data& data);            // yerel üreticiden
  void tick();                               // zamanlayıcılar: PIT süreleri, gecikmeli gönderimler
  void resetState();                         // yeniden başlatma: PIT, CS, kuyruk ve öğrenilmiş yollar silinir
  void resetStats() { stats_ = ForwarderStats(); }

  // Stratejilerin kullandığı yardımcılar
  void sendInterest(PitEntry& entry, const Interest& interest, FaceId dst, FaceId inFace);
  void emit(const char* kind, char pkt, const Name* name, uint32_t nonce, FaceId face, int32_t value = 0,
            const char* info = "");
  uint32_t now() { return platform_.nowMs(); }

  Pit& pit() { return pit_; }
  Fib& fib() { return fib_; }
  Cs& cs() { return cs_; }
  const ForwarderStats& stats() const { return stats_; }

 private:
  struct PendingSend {
    bool used = false;
    uint32_t due = 0;
    FaceId dst = kFaceNone;
    char pkt = '-';
    uint32_t nonce = 0;
    Name name;
    uint16_t len = 0;
    uint8_t wire[kMaxPacket] = {};
  };

  void processInterest(FaceId inFace, Interest& interest);
  void processData(FaceId inFace, const Data& data, const uint8_t* wire, size_t len);
  void deliverDataToApp(const uint8_t* wire, size_t len);
  void drop(char pkt, const Name* name, uint32_t nonce, FaceId face, const char* reason);
  void schedule(FaceId dst, const uint8_t* wire, size_t len, uint32_t delayMs, char pkt, const Name& name,
                uint32_t nonce);
  void transmit(FaceId dst, const uint8_t* wire, size_t len, char pkt, const Name& name, uint32_t nonce);
  void retire(PitEntry& entry);  // Nonce'ları DNL'e yaz ve kaydı sil

  Platform& platform_;
  PacketSender& link_;
  ForwardingStrategy* strategy_ = nullptr;
  AppFace* app_ = nullptr;
  EventSink* sink_ = nullptr;

  Pit pit_;
  Fib fib_;
  Cs cs_;
  DeadNonceList dnl_;
  PendingSend queue_[kSendQueueSize];
  ForwarderStats stats_;
  // Kodlama tamponları yığında değil nesnede durur (Pico'da yığın küçüktür).
  uint8_t interestScratch_[kMaxPacket] = {};
  uint8_t dataScratch_[kMaxPacket] = {};
};

}  // namespace ndnmesh
