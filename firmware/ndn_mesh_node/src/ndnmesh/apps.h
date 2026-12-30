// apps.h - Uygulama katmanı: üretici (sensör verisi yayınlar) ve tüketici
// (periyodik Interest gönderir, RTT ölçer). Bölüm 4.3 ve İş Paketi 5.
//
// Ad biçimi: /mesh/<düğüm>/<hizmet>/<sıra-no>   ör. /mesh/A/temp/42
#pragma once

#include <stdint.h>

#include "config.h"
#include "forwarder.h"
#include "interfaces.h"

namespace ndnmesh {

class Producer {
 public:
  void begin(Forwarder* fw, SensorReader* sensor, char selfId) {
    fw_ = fw;
    sensor_ = sensor;
    self_ = selfId;
  }
  // /mesh/<self>/temp/<n> -> "t=23.4;h=3"   /mesh/<self>/ping/<n> -> "h=3"
  // h: Interest'in kaç atlamada geldiği (tüketici HopLimit'i kDefaultHopLimit ile başlatır).
  void onInterest(const Interest& interest);

 private:
  Forwarder* fw_ = nullptr;
  SensorReader* sensor_ = nullptr;
  char self_ = '?';
};

struct ConsumerConfig {
  char target = 'A';          // üretici düğüm
  char service[8] = "temp";   // temp | ping
  uint32_t periodMs = 1000;   // Interest aralığı
  uint32_t lifetimeMs = 2000; // InterestLifetime
  uint32_t count = 0;         // 0: sınırsız
  uint32_t repeatWindow = 0;  // 0: her seferinde yeni ad; N>0: sıra-no = sayaç % N (CS deneyi)
  bool mustBeFresh = false;
};

class Consumer {
 public:
  void begin(Forwarder* fw, Platform* platform) {
    fw_ = fw;
    platform_ = platform;
  }
  void configure(const ConsumerConfig& cfg) { cfg_ = cfg; }
  const ConsumerConfig& config() const { return cfg_; }
  void start();
  void stop() { running_ = false; }
  void reset();  // durur, beklenen yanıtları ve sayaçları unutur (sıra numarası sürer: adlar yinelenmesin)
  bool running() const { return running_; }
  void tick();
  void onData(const Data& data);

  uint32_t sent() const { return sent_; }
  uint32_t received() const { return received_; }
  uint32_t timeouts() const { return timeouts_; }

 private:
  struct Pending {
    bool used = false;
    uint32_t seq = 0;
    uint32_t sentAt = 0;
    uint32_t deadline = 0;
    uint32_t nonce = 0;
    Name name;
  };
  void sendNext();

  Forwarder* fw_ = nullptr;
  Platform* platform_ = nullptr;
  ConsumerConfig cfg_;
  Pending pending_[kConsumerWindow];
  bool running_ = false;
  uint32_t counter_ = 0, nextSend_ = 0;
  uint32_t sent_ = 0, received_ = 0, timeouts_ = 0;
};

}  // namespace ndnmesh
