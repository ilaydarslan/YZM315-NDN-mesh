// ndn_mesh_node.ino - Wi-Fi'lı Raspberry Pi Pico kartlarında NDN mesh düğümü.
//
// Kartlar: Pico WH (RP2040) ve Pico 2 W (RP2350). Her kart tipi ayrı derlenir:
//   python tools/derle.py   ->  dist/A_Pico2W.uf2, dist/B_PicoWH.uf2 ...
// Seri port: 115200 baud. "yardim" yazınca komutlar listelenir.
//
// Karta özgü olan yalnızca bu dosyadır (Wi-Fi, UDP, seri port, sıcaklık sensörü). NDN'in
// kendisi src/ndnmesh içindedir ve bilgisayardaki testlerle simülatörde aynı kod çalışır.
#include <WiFi.h>
#include <WiFiUdp.h>
#include <pico/cyw43_arch.h>  // Wi-Fi çipine doğrudan erişim: bağlantı durumu, yayın süzgeci

#include "dugum_ayarlari.h"
#include "src/ndnmesh/node.h"
#if __has_include("wifi_ayarlari.h")
#include "wifi_ayarlari.h"
#else
#error "wifi_ayarlari.h yok: wifi_ayarlari.ornek.h dosyasini bu adla kopyalayip doldurun."
#endif

using namespace ndnmesh;

#if !BES_DUGUM && DUGUM == 'E'
#error "Dort kartli duzende E dugumu yoktur (BES_DUGUM 0)."
#endif

#if defined(ARDUINO_RASPBERRY_PI_PICO_2W)
static const char* const kKartAdi = "Pico2W";
#elif defined(ARDUINO_RASPBERRY_PI_PICO_W)
static const char* const kKartAdi = "PicoWH";
#else
#error "Wi-Fi'li bir Pico secin: Raspberry Pi Pico W ya da Raspberry Pi Pico 2W."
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
  const char* boardName() override { return kKartAdi; }
  int32_t rssiDbm() override { return WiFi.RSSI(); }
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

class PicoTemperature : public SensorReader {  // RP2040 ve RP2350'nin dahili sıcaklık sensörü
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

// ---------------------------------------------------------------- Wi-Fi
// Kartın üstündeki LED, düğüm ağdayken yanar. LED Wi-Fi çipine bağlı olduğu için yazmak
// yavaştır; bu yüzden yalnızca durum değişince yazılır.
static void setLed(bool on) {
  static bool last = false;
  if (on == last) return;
  last = on;
  digitalWrite(LED_BUILTIN, on ? HIGH : LOW);
}

// WiFi.status() yalnızca "IP adresim var mı?" diye bakar; erişim noktası kapanınca adres
// silinmediği için kopmayı göremez. Bu yüzden bağlantı ayrıca çipin kendisine sorulur.
static bool wifiUp() {
  return cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_JOIN && WiFi.status() == WL_CONNECTED;
}

// Çip gönderim hızını kendisi seçer ve ağa her girişte en yüksekten (65-72 Mbps) başlar. Ölçtük: bu hızda
// paketlerin çoğu telefona ulaşmıyor ve çip uygun hıza inene kadar ilk 102 paketin 36'sı kayboldu (çipin
// kendi sayacı). 11 Mbps'e sabitleyince hiç kaybolmadı. Paketlerimiz küçük, düşük hız gecikmeyi artırmaz.
static bool fixTxRate() {
  uint8_t var[] = {'2', 'g', '_', 'r', 'a', 't', 'e', 0, 22, 0, 0, 0};  // 22 x 500 kbps = 11 Mbps
  return cyw43_ioctl(&cyw43_state, CYW43_IOCTL_SET_VAR, sizeof(var), var, CYW43_ITF_STA) == 0;
}

static void connectWifi() {
  setLed(false);
  udp.stop();
  WiFi.mode(WIFI_STA);
  // begin() ağı en çok ~15 sn arar, sonra vazgeçer. Telefonun erişim noktası karttan sonra
  // açılmış olabileceği için bağlanana kadar yeniden denenir.
  for (unsigned long attempt = 1;; ++attempt) {
    Serial.printf("# %c Wi-Fi'a baglaniyor: %s (deneme %lu)\n", DUGUM, WIFI_AD, attempt);
    if (WiFi.begin(WIFI_AD, WIFI_SIFRE) != WL_IDLE_STATUS) {
      const uint32_t t0 = millis();  // ağa girildi, IP adresi (DHCP) bekleniyor
      while (!wifiUp() && millis() - t0 < 10000) delay(50);
      if (wifiUp()) break;
    }
    Serial.printf("# %c baglanamadi: hotspot acik mi, 2.4 GHz mi, ad ve sifre ayni mi?\n", DUGUM);
  }
  WiFi.noLowPowerMode();  // güç tasarrufu çok noktaya yayın paketlerini geciktirebilir
  if (!fixTxRate()) Serial.printf("# %c HATA: Wi-Fi hizi sabitlenemedi\n", DUGUM);

  IPAddress ip = WiFi.localIP();
  IPAddress mask = WiFi.subnetMask();
  gBroadcast = IPAddress(ip[0] | (~mask[0] & 0xFF), ip[1] | (~mask[1] & 0xFF), ip[2] | (~mask[2] & 0xFF),
                         ip[3] | (~mask[3] & 0xFF));
#if YAYIN_KULLAN
  const bool listening = udp.begin(kNdnPort);
#else
  // Çip, kendisine bildirilmeyen çok noktaya yayın adreslerini süzebilir ve kütüphane yalnızca
  // mDNS adresini bildirir. NDN grubunun MAC karşılığı (01:00:5E + IP'nin son 23 biti) eklenir.
  uint8_t groupMac[6] = {0x01, 0x00, 0x5E, static_cast<uint8_t>(kNdnGroup[1] & 0x7F), kNdnGroup[2], kNdnGroup[3]};
  cyw43_wifi_update_multicast_filter(&cyw43_state, groupMac, true);
  const bool listening = udp.beginMulticast(ip, kNdnGroup, kNdnPort);
#endif
  Serial.printf("# %c baglandi ip=%s kart=%s tasima=%s\n", DUGUM, ip.toString().c_str(), kKartAdi,
                YAYIN_KULLAN ? "broadcast" : "multicast");
  if (!listening) Serial.printf("# %c HATA: UDP %u portu dinlenemiyor\n", DUGUM, kNdnPort);
  setLed(true);
}

// ---------------------------------------------------------------- Arduino
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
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
        setLed(!gNode.isDown());  // "dugum kapat" verilen kartın ışığı söner
      }
    } else if (cmdLen < sizeof(cmd) - 1) {
      cmd[cmdLen++] = c;
    }
  }

  // 4) Wi-Fi koptuysa yeniden bağlan
  if (millis() - lastWifiCheck > 5000) {
    lastWifiCheck = millis();
    if (!wifiUp()) {
      Serial.printf("# %c Wi-Fi koptu, yeniden baglaniliyor\n", DUGUM);
      connectWifi();
      setLed(!gNode.isDown());
    }
  }
}
