// node.h - Bir mesh düğümünün tamamı (Facade deseni).
//
// Yüz (LinkLayer) + iletici (Forwarder) + stratejiler + üretici/tüketici + kayıt
// tek bir nesnede birleşir. .ino dosyası ve simülatör yalnızca bu sınıfı kullanır:
//   node.begin(cfg);  loop: node.onFrame(...); node.tick(); node.command(satir);
#pragma once

#include "apps.h"
#include "config.h"
#include "forwarder.h"
#include "interfaces.h"
#include "link.h"
#include "log.h"
#include "strategy.h"

namespace ndnmesh {

// Decorator deseni: her satırı asıl yazıcıya (seri port) verir; uzaktan gelen bir komut çalışırken
// aynı satırı komutu gönderen düğüme de yollar.
class RemoteEcho : public LineWriter {
 public:
  RemoteEcho(LineWriter& out, LinkLayer& link) : out_(out), link_(link) {}
  void setPeer(FaceId peer) { peer_ = peer; }  // kFaceNone: yalnızca seri port
  void writeLine(const char* line) override {
    out_.writeLine(line);
    if (peer_ != kFaceNone) link_.sendText(kLinkReply, peer_, line);
  }

 private:
  LineWriter& out_;
  LinkLayer& link_;
  FaceId peer_ = kFaceNone;
};

struct NodeConfig {
  char id = 'A';
  char neighbors[kMaxNeighbors + 1] = "";
  bool producer = false;        // /mesh/<id> önekini sunar
  bool learning = true;         // true: kendi kendine öğrenme, false: taşkın
  bool csEnabled = true;
  bool consumer = false;        // açılışta tüketiciyi başlat
  ConsumerConfig consumerCfg;
  uint32_t statsPeriodMs = 10000;
};

class Node : public AppFace {
 public:
  Node(Platform& platform, FrameSender& raw, LineWriter& out, SensorReader* sensor);

  void begin(const NodeConfig& cfg);
  void onFrame(const uint8_t* frame, size_t len);  // ortamdan gelen her UDP yükü
  void tick();                                     // loop() içinde sık sık çağrılır
  bool command(const char* line);                  // seri port komutu ("yardim" ile liste)

  void setDown(bool down);  // arıza benzetimi: gönderme/almayı keser
  bool isDown() const { return link_.isDown(); }
  void reset();  // bütün ayarları, tabloları ve sayaçları açılıştaki hâline döndürür
  void printStats();

  Forwarder& forwarder() { return fw_; }
  Consumer& consumer() { return consumer_; }
  const NodeConfig& config() const { return cfg_; }

  // AppFace
  void onInterest(const Interest& interest) override { producer_.onInterest(interest); }
  void onData(const Data& data) override { consumer_.onData(data); }

 private:
  void say(const char* text) { log_.comment(text); }
  void onText(const uint8_t* frame, size_t len);  // uzaktan komut ya da onun yanıtı

  Platform& platform_;
  SensorReader* sensor_;
  LinkLayer link_;
  RemoteEcho out_;
  CsvLog log_;
  Forwarder fw_;
  FloodingStrategy flooding_;
  SelfLearningStrategy learning_;
  Producer producer_;
  Consumer consumer_;
  NodeConfig cfg_;
  uint32_t nextStats_ = 0;
  uint32_t linkRejects_ = 0, linkIgnored_ = 0;
};

}  // namespace ndnmesh
