// test_main.cpp - Çekirdek kod için birim testleri (G2-G6 ve öğrenme davranışı).
// Derleme: cmake --build build && ./build/ndn_testler
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ndnmesh/apps.h"
#include "ndnmesh/forwarder.h"
#include "ndnmesh/link.h"
#include "ndnmesh/node.h"
#include "ndnmesh/packet.h"
#include "ndnmesh/sha256.h"

using namespace ndnmesh;

static int gFailures = 0, gChecks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++gChecks;                                                          \
    if (!(cond)) {                                                      \
      ++gFailures;                                                      \
      printf("  BASARISIZ %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
    }                                                                   \
  } while (0)

// ---------------------------------------------------------------- sahte platform / bağlantı
struct FakePlatform : Platform {
  uint32_t t = 0, r = 12345;
  uint32_t nowMs() override { return t; }
  uint32_t random32() override { r = r * 1103515245u + 12345u; return r; }
};

struct Sent {
  FaceId dst;
  std::vector<uint8_t> pkt;
  uint32_t at;
};

struct FakeLink : PacketSender {
  FakePlatform* p;
  std::vector<Sent> sent;
  bool sendPacket(FaceId dst, const uint8_t* pkt, size_t len) override {
    sent.push_back({dst, std::vector<uint8_t>(pkt, pkt + len), p->t});
    return true;
  }
};

struct Recorder : EventSink {
  std::vector<std::string> events;  // "KIND:info"
  void onEvent(const Event& ev) override { events.push_back(std::string(ev.kind) + ":" + ev.info); }
  bool has(const std::string& s) const {
    for (const auto& e : events) if (e == s) return true;
    return false;
  }
};

struct FakeApp : AppFace {
  Forwarder* fw = nullptr;
  int interests = 0, datas = 0;
  void onInterest(const Interest& i) override {
    ++interests;
    Data d;
    d.name = i.name;
    d.setContentText("x");
    fw->putData(d);
  }
  void onData(const Data&) override { ++datas; }
};

static std::vector<uint8_t> makeInterest(const char* uri, uint32_t nonce, int hop = -1) {
  Interest i;
  Name::fromUri(uri, i.name);
  i.hasNonce = true;
  i.nonce = nonce;
  i.hasLifetime = true;
  i.lifetimeMs = 1000;
  if (hop >= 0) {
    i.hasHopLimit = true;
    i.hopLimit = static_cast<uint8_t>(hop);
  }
  uint8_t buf[kMaxPacket];
  size_t n = i.encode(buf, sizeof(buf));
  return std::vector<uint8_t>(buf, buf + n);
}

static std::vector<uint8_t> makeData(const char* uri) {
  Data d;
  Name::fromUri(uri, d.name);
  d.setContentText("t=24.0");
  d.hasFreshness = true;
  d.freshnessMs = 5000;
  uint8_t buf[kMaxPacket];
  size_t n = d.encode(buf, sizeof(buf));
  return std::vector<uint8_t>(buf, buf + n);
}

// Kuyruktaki gecikmeli gönderimleri boşalt.
static void runFor(Forwarder& fw, FakePlatform& p, uint32_t ms) {
  for (uint32_t i = 0; i < ms; ++i) {
    ++p.t;
    fw.tick();
  }
}

// ---------------------------------------------------------------- testler
static void testSha256() {
  uint8_t d[32];
  Sha256::hash(reinterpret_cast<const uint8_t*>("abc"), 3, d);
  const uint8_t abc[4] = {0xba, 0x78, 0x16, 0xbf};
  CHECK(memcmp(d, abc, 4) == 0);
  Sha256::hash(nullptr, 0, d);
  const uint8_t empty[4] = {0xe3, 0xb0, 0xc4, 0x42};
  CHECK(memcmp(d, empty, 4) == 0);
}

static void testTlvAndName() {
  uint8_t buf[16];
  tlv::Encoder e(buf, sizeof(buf));
  e.appendVarNumber(252);
  e.appendVarNumber(253);
  e.appendVarNumber(70000);
  CHECK(e.size() == 1 + 3 + 5);
  const uint8_t* p = buf;
  uint64_t v;
  CHECK(tlv::readVarNumber(p, buf + e.size(), v) && v == 252);
  CHECK(tlv::readVarNumber(p, buf + e.size(), v) && v == 253);
  CHECK(tlv::readVarNumber(p, buf + e.size(), v) && v == 70000);
  const uint8_t notShortest[3] = {253, 0, 10};  // 10, 3 baytla yazılmış: geçersiz
  p = notShortest;
  CHECK(!tlv::readVarNumber(p, notShortest + 3, v));

  Name n;
  CHECK(Name::fromUri("/mesh/A/temp/42", n));
  CHECK(n.size() == 4);
  char uri[64];
  n.toUri(uri, sizeof(uri));
  CHECK(strcmp(uri, "/mesh/A/temp/42") == 0);
  Name pfx;
  Name::fromUri("/mesh/A", pfx);
  CHECK(pfx.isPrefixOf(n) && !n.isPrefixOf(pfx));
  CHECK(n.prefix(2).equals(pfx));
  uint32_t seq;
  CHECK(n.componentAsNumber(3, seq) && seq == 42);
  Name sp;
  CHECK(Name::fromUri("/a%20b", sp));
  sp.toUri(uri, sizeof(uri));
  CHECK(strcmp(uri, "/a%20b") == 0);
}

static void testInterestEncoding() {
  // Elle hesaplanmış beklenen baytlar (NDN v0.3): /A, Nonce=01020304, Lifetime=4000, HopLimit=16
  const uint8_t expected[] = {0x05, 0x12, 0x07, 0x03, 0x08, 0x01, 0x41, 0x0A, 0x04, 0x01, 0x02,
                              0x03, 0x04, 0x0C, 0x02, 0x0F, 0xA0, 0x22, 0x01, 0x10};
  Interest i;
  Name::fromUri("/A", i.name);
  i.hasNonce = true;
  i.nonce = 0x01020304;
  i.hasLifetime = true;
  i.lifetimeMs = 4000;
  i.hasHopLimit = true;
  i.hopLimit = 16;
  uint8_t buf[64];
  size_t n = i.encode(buf, sizeof(buf));
  CHECK(n == sizeof(expected) && memcmp(buf, expected, n) == 0);

  Interest back;
  CHECK(back.decode(buf, n));
  CHECK(back.nonce == 0x01020304 && back.hopLimit == 16 && back.lifetimeMs == 4000);

  // Tanınmayan kritik olmayan öğe (tip 0x40 çift) atlanır, kritik (0x41 tek) reddedilir.
  uint8_t withUnknown[] = {0x05, 0x07, 0x07, 0x03, 0x08, 0x01, 0x41, 0x40, 0x00};
  CHECK(back.decode(withUnknown, sizeof(withUnknown)));
  withUnknown[7] = 0x41;
  CHECK(!back.decode(withUnknown, sizeof(withUnknown)));
}

static void testDataSignature() {
  std::vector<uint8_t> w = makeData("/mesh/A/temp/1");
  Data d;
  CHECK(d.decode(w.data(), w.size()) == Data::DecodeResult::Ok);
  CHECK(d.freshnessMs == 5000 && d.contentLen == 6);
  w[w.size() - 40] ^= 0x01;  // içerik/imza bölgesinde bir bit değiştir
  CHECK(d.decode(w.data(), w.size()) != Data::DecodeResult::Ok);
}

static void testDuplicateAndHopLimit() {  // G4
  FakePlatform p;
  FakeLink link;
  link.p = &p;
  Recorder rec;
  Forwarder fw(p, link);
  FloodingStrategy flood;
  fw.setStrategy(&flood);
  fw.setEventSink(&rec);

  auto i1 = makeInterest("/mesh/A/temp/1", 111, 5);
  fw.receivePacket('E', i1.data(), i1.size());
  fw.receivePacket('C', i1.data(), i1.size());  // aynı ad + aynı Nonce: döngü kopyası
  CHECK(rec.has("DROP:tekrar_nonce"));
  runFor(fw, p, 60);
  CHECK(link.sent.size() == 1 && link.sent[0].dst == kFaceBroadcast);
  // G6: gecikme 5-50 ms arasında
  CHECK(link.sent[0].at >= kForwardDelayMinMs && link.sent[0].at <= kForwardDelayMaxMs + 1);
  // İletilen Interest'in HopLimit'i bir azaltılmış olmalı
  Interest fwd;
  CHECK(fwd.decode(link.sent[0].pkt.data(), link.sent[0].pkt.size()) && fwd.hopLimit == 4);

  auto i0 = makeInterest("/mesh/A/temp/2", 222, 0);
  fw.receivePacket('E', i0.data(), i0.size());
  CHECK(rec.has("DROP:hoplimit_0"));
  auto i1hop = makeInterest("/mesh/A/temp/3", 333, 1);  // azaltınca 0 olur: iletilmez
  fw.receivePacket('E', i1hop.data(), i1hop.size());
  CHECK(rec.has("DROP:hoplimit_bitti"));
  runFor(fw, p, 60);
  CHECK(link.sent.size() == 1);
}

static void testUnsolicitedAndCs() {  // G5 + CS
  FakePlatform p;
  FakeLink link;
  link.p = &p;
  Recorder rec;
  Forwarder fw(p, link);
  SelfLearningStrategy learn;
  fw.setStrategy(&learn);
  fw.setEventSink(&rec);

  auto d0 = makeData("/mesh/A/temp/9");
  fw.receivePacket('B', d0.data(), d0.size());
  CHECK(rec.has("DROP:istenmemis_data"));
  CHECK(fw.cs().used() == 0);  // istenmemiş Data önbelleğe alınmaz

  auto i = makeInterest("/mesh/A/temp/9", 444, 8);
  fw.receivePacket('E', i.data(), i.size());
  runFor(fw, p, 60);
  fw.receivePacket('B', d0.data(), d0.size());
  runFor(fw, p, 20);
  CHECK(fw.cs().used() == 1);
  CHECK(link.sent.back().dst == 'E');  // Data PIT izini izleyerek E'ye döndü

  auto again = makeInterest("/mesh/A/temp/9", 555, 8);  // başka Nonce ile aynı ad
  size_t before = link.sent.size();
  fw.receivePacket('E', again.data(), again.size());
  CHECK(rec.has("CS_HIT:"));
  runFor(fw, p, 20);
  CHECK(link.sent.size() == before + 1 && link.sent.back().dst == 'E');
}

static void testSelfLearning() {  // İş paketi 4
  FakePlatform p;
  FakeLink link;
  link.p = &p;
  Recorder rec;
  Forwarder fw(p, link);
  SelfLearningStrategy learn;
  fw.setStrategy(&learn);
  fw.setEventSink(&rec);

  auto i1 = makeInterest("/mesh/A/temp/1", 1, 8);
  fw.receivePacket('E', i1.data(), i1.size());
  runFor(fw, p, 60);
  CHECK(link.sent.back().dst == kFaceBroadcast);  // yol bilinmiyor: taşkın
  auto d1 = makeData("/mesh/A/temp/1");
  fw.receivePacket('B', d1.data(), d1.size());
  Name a;
  Name::fromUri("/mesh/A", a);
  FibEntry* r = fw.fib().longestPrefixMatch(a);
  CHECK(r != nullptr && r->nextHop == 'B');  // Data'nın geldiği komşu öğrenildi

  auto i2 = makeInterest("/mesh/A/temp/2", 2, 8);
  fw.receivePacket('E', i2.data(), i2.size());
  runFor(fw, p, 60);
  CHECK(link.sent.back().dst == 'B');  // artık yalnızca B'ye
  runFor(fw, p, 1100);                 // B yanıt vermiyor: zaman aşımı
  CHECK(rec.has("FIB_DEL:zaman_asimi"));
  CHECK(fw.fib().longestPrefixMatch(a) == nullptr);

  auto i3 = makeInterest("/mesh/A/temp/3", 3, 8);
  fw.receivePacket('E', i3.data(), i3.size());
  runFor(fw, p, 60);
  CHECK(link.sent.back().dst == kFaceBroadcast);  // yeniden taşkın
}

static void testLocalProducer() {
  FakePlatform p;
  FakeLink link;
  link.p = &p;
  Forwarder fw(p, link);
  FloodingStrategy flood;
  FakeApp app;
  app.fw = &fw;
  fw.setStrategy(&flood);
  fw.setAppFace(&app);
  Name a;
  Name::fromUri("/mesh/A", a);
  fw.registerPrefix(a);
  auto i = makeInterest("/mesh/A/ping/1", 9, 8);
  fw.receivePacket('B', i.data(), i.size());
  runFor(fw, p, 20);
  CHECK(app.interests == 1);
  CHECK(link.sent.size() == 1 && link.sent[0].dst == 'B');
  Data d;
  CHECK(d.decode(link.sent[0].pkt.data(), link.sent[0].pkt.size()) == Data::DecodeResult::Ok);
}

static void testConsumerDone() {  // "istekler bitti" son yanıttan önce bildirilmez
  FakePlatform p;
  FakeLink link;
  link.p = &p;
  Recorder rec;
  Forwarder fw(p, link);
  FloodingStrategy flood;
  fw.setStrategy(&flood);
  fw.setEventSink(&rec);
  Consumer c;
  c.begin(&fw, &p);
  ConsumerConfig cfg;
  strcpy(cfg.service, "ping");
  cfg.periodMs = 100;
  cfg.lifetimeMs = 500;
  cfg.count = 1;
  c.configure(cfg);
  c.start();
  for (int i = 0; i < 300; ++i) {  // istek gitti, bir sonraki gönderim zamanı geçti, yanıt yok
    ++p.t;
    fw.tick();
    c.tick();
  }
  CHECK(c.sent() == 1 && c.running() && !rec.has("APP_DONE:ping"));
  Data d;
  Name::fromUri("/mesh/A/ping/0", d.name);
  d.setContentText("h=1");
  c.onData(d);
  c.tick();
  CHECK(c.received() == 1 && !c.running() && rec.has("APP_DONE:ping"));
}

struct CaptureRaw : FrameSender {
  std::vector<uint8_t> last;
  bool sendRaw(const uint8_t* f, size_t n) override {
    last.assign(f, f + n);
    return true;
  }
};

static void testNeighborFilter() {
  CaptureRaw raw;
  LinkLayer b('B', raw);
  b.neighbors().set("AD");
  LinkLayer e('E', raw);
  e.neighbors().set("D");
  auto i = makeInterest("/mesh/A/ping/1", 1, 8);
  b.sendPacket(kFaceBroadcast, i.data(), i.size());
  FaceId from;
  const uint8_t* pkt;
  size_t len;
  const char* reason;
  CHECK(e.acceptFrame(raw.last.data(), raw.last.size(), from, pkt, len, reason) == LinkLayer::Verdict::Reject);
  CHECK(strcmp(reason, "komsu_degil") == 0);
  LinkLayer d('D', raw);
  d.neighbors().set("BCE");
  CHECK(d.acceptFrame(raw.last.data(), raw.last.size(), from, pkt, len, reason) == LinkLayer::Verdict::Accept);
  CHECK(from == 'B' && len == i.size());
  b.sendPacket('A', i.data(), i.size());  // A'ya özel: D yok sayar
  CHECK(d.acceptFrame(raw.last.data(), raw.last.size(), from, pkt, len, reason) == LinkLayer::Verdict::Ignore);
}

struct SignalPlatform : FakePlatform {
  const char* boardName() override { return "PicoWH"; }
  int32_t rssiDbm() override { return -57; }
};

struct CaptureLines : LineWriter {
  std::vector<std::string> lines;
  void writeLine(const char* line) override { lines.push_back(line); }
};

static void testStatsLine() {  // "durum": 9 alanlı tek CSV satırı (analiz.py bunu okur)
  SignalPlatform p;
  CaptureRaw raw;
  CaptureLines out;
  Node node(p, raw, out, nullptr);
  NodeConfig cfg;
  cfg.id = 'B';
  strcpy(cfg.neighbors, "AD");
  node.begin(cfg);
  out.lines.clear();
  CHECK(node.command("durum"));
  const std::string s = out.lines.empty() ? "" : out.lines[0];
  CHECK(s.find(",B,STATS,") != std::string::npos);
  CHECK(std::count(s.begin(), s.end(), ',') == 8);
  CHECK(s.find("kart=PicoWH;pit=0/24;fib=0/12;cs=0/12;") != std::string::npos);
  CHECK(s.size() > 9 && s.compare(s.size() - 9, 9, ";rssi=-57") == 0);  // satır sonu kesilmemiş
}

struct Air : FrameSender {  // gönderilen çerçeveleri sırayla saklar
  std::vector<std::vector<uint8_t>> frames;
  bool sendRaw(const uint8_t* f, size_t n) override {
    frames.emplace_back(f, f + n);
    return true;
  }
};

static void testRemoteCommand() {  // "uzak A komsu B": bilgisayara takılı olmayan A'yı D üzerinden yönetme
  FakePlatform p;
  Air air;
  CaptureLines outA, outC, outD;
  Node a(p, air, outA, nullptr), c(p, air, outC, nullptr), d(p, air, outD, nullptr);
  NodeConfig cfg;
  cfg.id = 'A'; strcpy(cfg.neighbors, "BC"); a.begin(cfg);
  cfg.id = 'C'; strcpy(cfg.neighbors, "AD"); c.begin(cfg);
  cfg.id = 'D'; strcpy(cfg.neighbors, "BC"); d.begin(cfg);
  auto deliver = [&] {  // herkes herkesi duyar; A ile D komşu değildir ama yönetim çerçevesi geçer
    while (!air.frames.empty()) {
      auto f = air.frames.front();
      air.frames.erase(air.frames.begin());
      for (Node* n : {&a, &c, &d}) {
        if (static_cast<uint8_t>(n->config().id) != f[2]) n->onFrame(f.data(), f.size());
      }
    }
  };
  outA.lines.clear(); outC.lines.clear(); outD.lines.clear();
  CHECK(d.command("uzak A komsu B"));
  deliver();
  CHECK(outA.lines.size() == 1 && outA.lines[0] == "# A komsular=B");
  CHECK(outD.lines.size() == 1 && outD.lines[0] == "# A komsular=B");  // yanıt D'nin seri portunda
  CHECK(outC.lines.empty());                                          // C'yi ilgilendirmez, kayda da yazmaz
  d.command("uzak A dugum kapat");
  deliver();
  CHECK(a.isDown());
  d.command("uzak A dugum ac");  // susturulmuş kart yönetim komutunu yine duyar
  deliver();
  CHECK(!a.isDown());
  CHECK(a.forwarder().stats().rxInterest == 0 && a.forwarder().stats().drops == 0);  // sayaçlara karışmaz
}

static void testReset() {  // "sifirla": iki deney arasında kart açılıştaki hâline döner
  FakePlatform p;
  Air air;
  CaptureLines out;
  Node b(p, air, out, nullptr);
  NodeConfig cfg;
  cfg.id = 'B';
  strcpy(cfg.neighbors, "AD");
  b.begin(cfg);
  b.command("komsu AC");
  b.command("cs kapat");
  b.command("strateji taskin");
  b.command("iste A ping 100 5");
  b.command("dugum kapat");
  b.command("dugum ac");
  for (int i = 0; i < 250; ++i) { ++p.t; b.tick(); }
  CHECK(b.consumer().sent() == 3 && b.forwarder().stats().txInterest == 3);
  out.lines.clear();
  CHECK(b.command("sifirla"));
  bool banner = false;
  for (const auto& l : out.lines) banner = banner || l == "# B dugum=B kart=PC komsular=AD strateji=ogrenme cs=acik uretici=hayir";
  CHECK(banner);
  CHECK(b.forwarder().stats().txInterest == 0 && b.forwarder().pit().used() == 0 && !b.consumer().running());
  const size_t before = air.frames.size();
  for (int i = 0; i < 3000; ++i) { ++p.t; b.tick(); }
  CHECK(air.frames.size() == before);  // eski deneyden kalan gönderim yok
}

int main() {
  struct { const char* name; void (*fn)(); } tests[] = {
      {"sha256", testSha256},
      {"tlv ve ad", testTlvAndName},
      {"interest kodlama (G2)", testInterestEncoding},
      {"data imzasi", testDataSignature},
      {"tekrar ve hoplimit (G4, G6)", testDuplicateAndHopLimit},
      {"istenmemis data ve CS (G5)", testUnsolicitedAndCs},
      {"kendi kendine ogrenme", testSelfLearning},
      {"yerel uretici", testLocalProducer},
      {"tuketici bitisi", testConsumerDone},
      {"komsu filtresi", testNeighborFilter},
      {"durum satiri", testStatsLine},
      {"uzaktan komut", testRemoteCommand},
      {"sifirla", testReset},
  };
  for (auto& t : tests) {
    int before = gFailures;
    t.fn();
    printf("%-32s %s\n", t.name, gFailures == before ? "TAMAM" : "HATA");
  }
  printf("%d kontrol, %d hata\n", gChecks, gFailures);
  return gFailures == 0 ? 0 : 1;
}
