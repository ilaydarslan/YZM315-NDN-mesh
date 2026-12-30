// test_util.h - Bütün test dosyalarının ortak parçaları: CHECK, sahte saat / bağlantı / kayıt, paket üreticiler.
//
// Yeni bir test dosyası eklemek için tests/test_<konu>.cpp açın, bu dosyayı include edin ve main içinde
// runTests({...}) çağırın. CMake ve GitHub Actions yeni dosyayı kendiliğinden bulur, başka yeri değiştirmek gerekmez.
#pragma once

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "ndnmesh/forwarder.h"
#include "ndnmesh/packet.h"

using namespace ndnmesh;

// ---------------------------------------------------------------- kontrol ve çalıştırma
struct TestCounter {
  int checks = 0, failures = 0;
};
inline TestCounter& counter() {
  static TestCounter c;
  return c;
}

// Koşul yanlışsa dosya ve satır numarasıyla yazar, test sürer.
#define CHECK(cond)                                                 \
  do {                                                              \
    ++counter().checks;                                             \
    if (!(cond)) {                                                  \
      ++counter().failures;                                         \
      printf("  BASARISIZ %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                               \
  } while (0)

struct TestCase {
  const char* name;
  void (*fn)();
};

// Testleri sırayla çalıştırır. Hepsi geçtiyse 0, geçmediyse 1 döner (main bunu döndürür).
inline int runTests(std::initializer_list<TestCase> tests) {
  for (const TestCase& t : tests) {
    const int before = counter().failures;
    t.fn();
    printf("%-32s %s\n", t.name, counter().failures == before ? "TAMAM" : "HATA");
  }
  printf("%d kontrol, %d hata\n", counter().checks, counter().failures);
  return counter().failures == 0 ? 0 : 1;
}

// ---------------------------------------------------------------- sahte platform / bağlantı / kayıt
struct FakePlatform : Platform {  // saat elle ilerletilir: p.t = 1000
  uint32_t t = 0, r = 12345;
  uint32_t nowMs() override { return t; }
  uint32_t random32() override { r = r * 1103515245u + 12345u; return r; }
};

struct Sent {
  FaceId dst;
  std::vector<uint8_t> pkt;
  uint32_t at;
};

struct FakeLink : PacketSender {  // gönderilen paketleri havaya basmak yerine saklar
  FakePlatform* p = nullptr;
  std::vector<Sent> sent;
  bool sendPacket(FaceId dst, const uint8_t* pkt, size_t len) override {
    sent.push_back({dst, std::vector<uint8_t>(pkt, pkt + len), p->t});
    return true;
  }
};

struct Recorder : EventSink {
  std::vector<std::string> events;  // "KIND:info", ör. "DROP:tekrar_nonce"
  void onEvent(const Event& ev) override { events.push_back(std::string(ev.kind) + ":" + ev.info); }
  bool has(const std::string& s) const {
    for (const auto& e : events) if (e == s) return true;
    return false;
  }
};

// ---------------------------------------------------------------- paket üreticiler
inline Name makeName(const char* uri) {
  Name n;
  Name::fromUri(uri, n);
  return n;
}

inline std::vector<uint8_t> makeInterest(const char* uri, uint32_t nonce, int hop = -1) {
  Interest i;
  i.name = makeName(uri);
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

inline std::vector<uint8_t> makeData(const char* uri) {
  Data d;
  d.name = makeName(uri);
  d.setContentText("t=24.0");
  d.hasFreshness = true;
  d.freshnessMs = 5000;
  uint8_t buf[kMaxPacket];
  size_t n = d.encode(buf, sizeof(buf));
  return std::vector<uint8_t>(buf, buf + n);
}

// Saati ms kadar ilerletir; kuyruktaki gecikmeli gönderimler ve süreler işler.
inline void runFor(Forwarder& fw, FakePlatform& p, uint32_t ms) {
  for (uint32_t i = 0; i < ms; ++i) {
    ++p.t;
    fw.tick();
  }
}
