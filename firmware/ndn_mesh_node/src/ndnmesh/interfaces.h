// interfaces.h - Çekirdeğin dış dünyaya bağlandığı soyut arayüzler.
//
// Bağımlılığı tersine çevirme (SOLID - D): İletici Arduino'yu, Wi-Fi'ı ya da
// simülatörü bilmez; yalnızca bu arayüzleri bilir. Pico'da bunları Arduino
// sınıfları, PC'de simülatör gerçekler. Aynı çekirdek kod iki yerde de çalışır.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "name.h"
#include "tables.h"

namespace ndnmesh {

struct Interest;
struct Data;

// Saat, rastgele sayı, bellek ve kart bilgisi
class Platform {
 public:
  virtual ~Platform() = default;
  virtual uint32_t nowMs() = 0;
  virtual uint32_t random32() = 0;
  virtual int32_t freeHeap() { return -1; }  // bilinmiyorsa -1
  virtual const char* boardName() { return "PC"; }  // "PicoWH", "Pico2W" ...
  virtual int32_t rssiDbm() { return 0; }           // Wi-Fi sinyal gücü (ör. -55 iyi, -80 zayıf); bilinmiyorsa 0
  uint32_t randomBetween(uint32_t lo, uint32_t hi) { return lo + (hi > lo ? random32() % (hi - lo + 1) : 0); }
};

// Ham çerçeveyi ortama (UDP çok noktaya yayın, LoRa, simülatör) basan katman.
class FrameSender {
 public:
  virtual ~FrameSender() = default;
  virtual bool sendRaw(const uint8_t* frame, size_t len) = 0;
};

// İleticinin paket gönderdiği katman (bağlantı katmanı bunu gerçekler).
class PacketSender {
 public:
  virtual ~PacketSender() = default;
  // dst: komşu ('A'..'Z') ya da kFaceBroadcast
  virtual bool sendPacket(FaceId dst, const uint8_t* pkt, size_t len) = 0;
};

// Yerel uygulama yüzü: ileticinin uygulamaya teslim ettikleri
class AppFace {
 public:
  virtual ~AppFace() = default;
  virtual void onInterest(const Interest& interest) = 0;  // üretici için
  virtual void onData(const Data& data) = 0;              // tüketici için
};

// Olay kaydı (Observer deseni): ileticide olan her şey buraya bildirilir (G8).
struct Event {
  const char* kind = "";   // TX, RX, DROP, CS_HIT, AGG, SAT, TIMEOUT, FIB_ADD, ...
  char pkt = '-';          // 'I' Interest, 'D' Data, '-' yok
  const Name* name = nullptr;
  uint32_t nonce = 0;
  FaceId face = kFaceNone;
  int32_t value = 0;       // olaya göre: RTT, hop, boş bellek ...
  const char* info = "";   // olaya göre: düşürme nedeni, istatistik ...
};

class EventSink {
 public:
  virtual ~EventSink() = default;
  virtual void onEvent(const Event& ev) = 0;
};

// Satır yazıcı (Serial.println ya da dosya)
class LineWriter {
 public:
  virtual ~LineWriter() = default;
  virtual void writeLine(const char* line) = 0;
};

// Sensör okuyucu (üretici). Pico'da analogReadTemp(), PC'de yapay değer.
class SensorReader {
 public:
  virtual ~SensorReader() = default;
  virtual float readTemperatureC() = 0;
};

}  // namespace ndnmesh
