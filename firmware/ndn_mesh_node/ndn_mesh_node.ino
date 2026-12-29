// ndn_mesh_node.ino - Raspberry Pi Pico 2 W üzerinde NDN mesh düğümü.
//
// Kart: Arduino IDE > Raspberry Pi Pico/RP2040/RP2350 (Earle Philhower) > "Raspberry Pi Pico 2W"
// Her kart için dugum_ayarlari.h içindeki DUGUM harfini değiştirip yükleyin.
// Seri Monitör: 115200 baud. "yardim" yazınca komutlar listelenir.
//
// NOT: Bu dosya donanımda henüz denenmedi. Çekirdek kod (src/ndnmesh) bilgisayarda
// birim testleri ve simülatörle sınandı; yalnızca Wi-Fi/UDP yapıştırıcısı buradadır.
#include <WiFi.h>
#include <WiFiUdp.h>

#include "dugum_ayarlari.h"
#include "src/ndnmesh/node.h"

using namespace ndnmesh;

#if !BES_DUGUM && DUGUM == 'E'
#error "Dort kartli duzende E dugumu yoktur (BES_DUGUM 0)."
#endif

static const IPAddress kNdnGroup(224, 0, 23, 170);  // NDN'e ayrılmış çok noktaya yayın adresi
static const uint16_t kNdnPort = 56363;

WiFiUDP udp;
IPAddress gBroadcast;

// ---------------------------------------------------------------- platform yapıştırıcıları
class PicoPlatform : public Platform {
 public:
  uint32_t nowMs() override { return millis(); }
  uint32_t random32() override { return rp2040.hwrand32(); }
  int32_t freeHeap() override { return rp2040.getFreeHeap(); }
};

class UdpFrameSender : public FrameSender {  // Adapter: Arduino UDP -> FrameSender
 public:
  bool sendRaw(const uint8_t* frame, size_t len) override {
#if YAYIN_KULLAN
    if (!udp.beginPacket(gBroadcast, kNdnPort)) return false;
#else
    if (!udp.beginPacketMulticast(kNdnGroup, kNdnPort, WiFi.localIP())) return false;
#endif
    udp.write(frame, len);
    return udp.endPacket() == 1;
  }
};

class SerialLineWriter : public LineWriter {
 public:
  void writeLine(const char* line) override { Serial.println(line); }
};

class PicoTemperature : public SensorReader {  // RP2350'nin dahili sıcaklık sensörü
 public:
  float readTemperatureC() override { return analogReadTemp(); }
};

PicoPlatform gPlatform;
UdpFrameSender gSender;
SerialLineWriter gWriter;
PicoTemperature gSensor;
Node gNode(gPlatform, gSender, gWriter, &gSensor);

// ---------------------------------------------------------------- yapılandırma
static NodeConfig buildConfig() {
  NodeConfig c;
  c.id = DUGUM;
#if BES_DUGUM
  const char* komsular[] = {"BC", "AD", "AD", "BCE", "D"};
  const char tuketici = 'E';
#else
  const char* komsular[] = {"BC", "AD", "AD", "BC"};
  const char tuketici = 'D';
#endif
  strncpy(c.neighbors, komsular[DUGUM - 'A'], kMaxNeighbors);
  c.producer = (DUGUM == 'A');
  c.learning = STRATEJI_OGRENME;
  c.csEnabled = CS_ACIK;
  c.consumer = (DUGUM == tuketici) && TUKETICI_OTOMATIK;
  c.consumerCfg.target = 'A';
  strncpy(c.consumerCfg.service, "temp", sizeof(c.consumerCfg.service) - 1);
  c.consumerCfg.periodMs = TUKETICI_PERIYOT_MS;
  c.consumerCfg.lifetimeMs = TUKETICI_OMUR_MS;
  return c;
}

static void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_AD, WIFI_SIFRE);
  Serial.printf("# %c Wi-Fi'a baglaniyor: %s\n", DUGUM, WIFI_AD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
  }
  WiFi.noLowPowerMode();  // güç tasarrufu çok noktaya yayın paketlerini geciktirebilir
  IPAddress ip = WiFi.localIP();
  IPAddress mask = WiFi.subnetMask();
  gBroadcast = IPAddress(ip[0] | (~mask[0] & 0xFF), ip[1] | (~mask[1] & 0xFF), ip[2] | (~mask[2] & 0xFF),
                         ip[3] | (~mask[3] & 0xFF));
  Serial.printf("# %c baglandi ip=%s\n", DUGUM, ip.toString().c_str());
#if YAYIN_KULLAN
  udp.begin(kNdnPort);
#else
  udp.beginMulticast(WiFi.localIP(), kNdnGroup, kNdnPort);
#endif
}

// ---------------------------------------------------------------- Arduino
void setup() {
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) {
  }  // USB seri bağlantısını en fazla 3 sn bekle (bilgisayarsız da çalışsın)
  connectWifi();
  gNode.begin(buildConfig());
}

void loop() {
  static uint8_t frame[kMaxFrame];
  static char cmd[96];
  static size_t cmdLen = 0;
  static uint32_t lastWifiCheck = 0;

  // 1) Ortamdan gelen tüm çerçeveleri işle
  for (int n = udp.parsePacket(); n > 0; n = udp.parsePacket()) {
    int len = udp.read(frame, sizeof(frame));
    if (len > 0) gNode.onFrame(frame, static_cast<size_t>(len));
  }

  // 2) Zamanlayıcılar: gecikmeli gönderimler, PIT süreleri, tüketici, istatistik
  gNode.tick();

  // 3) Seri port komutları ("yardim", "durum", "dugum kapat", "strateji taskin" ...)
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (cmdLen > 0) {
        cmd[cmdLen] = '\0';
        gNode.command(cmd);
        cmdLen = 0;
      }
    } else if (cmdLen < sizeof(cmd) - 1) {
      cmd[cmdLen++] = c;
    }
  }

  // 4) Wi-Fi koptuysa yeniden bağlan
  if (millis() - lastWifiCheck > 5000) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.printf("# %c Wi-Fi koptu, yeniden baglaniliyor\n", DUGUM);
      connectWifi();
    }
  }
}
