// sim_main.cpp - Pico'daki çekirdek kodun BİREBİR AYNISINI bilgisayarda çalıştıran
// ayrık olay simülatörü. Donanım gelmeden iletici mantığını ve ölçüm betiklerini
// denemek için kullanılır.
//
// Ortam modeli: Wi-Fi'daki gibi herkes herkesi duyar (her çerçeve tüm düğümlere
// 2-6 ms gecikmeyle ulaşır, isteğe bağlı kayıp olasılığıyla). Çok atlamalı yapıyı
// Pico'daki gibi komşu filtresi kurar. Zaman sanaldır: 10 dakikalık deney saniyeler sürer.
//
// Kullanım:
//   ndn_sim <senaryo> [--strateji taskin|ogrenme] [--cs ac|kapat|ara] [--kayip 0.02]
//                     [--tohum 1] [--cikti dosya.csv] [--dugum-sayisi 4|5]
// --cs ara: önbellek yalnızca ara düğümlerde açık (tüketicinin kendi CS'i kapalı);
//           ağ içi önbelleğin etkisini tüketicinin yerel önbelleğinden ayırmak için.
// Senaryolar:
//   rtt      : B, D, E sırayla A'dan 100'er ping ister (1, 2, 3 atlama)
//   cs       : E, A'nın sıcaklığını 10'luk tekrar penceresiyle 100 kez ister
//   strateji : E, A'nın sıcaklığını 100 kez ister (toplam iletim sayısı için)
//   ariza    : E sürekli ister; 20. saniyede D'nin kullandığı ara düğüm kapatılır
//   uzun     : 10 dakika kesintisiz çalışma (İş Paketi 5 kabul ölçütü)
//   hat      : dört düğüm "komsu" komutlarıyla A-B-C-D hattına çevrilir; B, C, D sırayla
//              100'er ping ister (dört kartla 1, 2, 3 atlama)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <queue>
#include <random>
#include <string>
#include <vector>

#include "ndnmesh/node.h"

using namespace ndnmesh;

namespace {

uint32_t gNow = 0;  // sanal saat (ms)

class SimPlatform : public Platform {
 public:
  explicit SimPlatform(uint32_t seed) : rng_(seed) {}
  uint32_t nowMs() override { return gNow; }
  uint32_t random32() override { return rng_(); }

 private:
  std::mt19937 rng_;
};

class FileWriter : public LineWriter {
 public:
  explicit FileWriter(FILE* f) : f_(f) {}
  void writeLine(const char* line) override {
    fputs(line, f_);
    fputc('\n', f_);
  }

 private:
  FILE* f_;
};

class SimSensor : public SensorReader {
 public:
  explicit SimSensor(uint32_t seed) : rng_(seed) {}
  float readTemperatureC() override {
    std::normal_distribution<float> n(0.0f, 0.1f);
    t_ += n(rng_);
    return t_;
  }

 private:
  std::mt19937 rng_;
  float t_ = 24.0f;
};

struct Delivery {
  uint32_t at;
  uint64_t seq;
  int target;
  std::vector<uint8_t> frame;
  bool operator>(const Delivery& o) const { return at != o.at ? at > o.at : seq > o.seq; }
};

class Medium;

class SimRadio : public FrameSender {
 public:
  SimRadio(Medium& m, int idx) : m_(m), idx_(idx) {}
  bool sendRaw(const uint8_t* frame, size_t len) override;

 private:
  Medium& m_;
  int idx_;
};

struct SimNode {
  SimNode(Medium& m, int idx, uint32_t seed, FILE* out)
      : platform(seed), radio(m, idx), writer(out), sensor(seed * 7 + 1), node(platform, radio, writer, &sensor) {}
  SimPlatform platform;
  SimRadio radio;
  FileWriter writer;
  SimSensor sensor;
  Node node;
};

class Medium {
 public:
  Medium(uint32_t seed, double loss) : rng_(seed), loss_(loss) {}
  void attach(std::vector<std::unique_ptr<SimNode>>* nodes) { nodes_ = nodes; }

  bool transmit(int from, const uint8_t* frame, size_t len) {
    ++frames_;
    std::uniform_int_distribution<uint32_t> delay(2, 6);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    for (int j = 0; j < static_cast<int>(nodes_->size()); ++j) {
      if (j == from || u(rng_) < loss_) continue;
      queue_.push(Delivery{gNow + delay(rng_), seq_++, j, std::vector<uint8_t>(frame, frame + len)});
    }
    return true;
  }

  void deliverUntil(uint32_t now) {
    while (!queue_.empty() && queue_.top().at <= now) {
      Delivery d = queue_.top();
      queue_.pop();
      (*nodes_)[d.target]->node.onFrame(d.frame.data(), d.frame.size());
    }
  }
  uint64_t frames() const { return frames_; }

 private:
  std::priority_queue<Delivery, std::vector<Delivery>, std::greater<Delivery>> queue_;
  std::vector<std::unique_ptr<SimNode>>* nodes_ = nullptr;
  std::mt19937 rng_;
  double loss_;
  uint64_t seq_ = 0, frames_ = 0;
};

bool SimRadio::sendRaw(const uint8_t* frame, size_t len) { return m_.transmit(idx_, frame, len); }

struct Options {
  std::string scenario = "rtt";
  bool learning = true;
  std::string cs = "ac";
  double loss = 0.0;
  uint32_t seed = 1;
  int nodes = 5;
  std::string out;
};

struct Action {
  uint32_t at;
  char node;
  std::string command;
};

int indexOf(char id) { return id - 'A'; }

}  // namespace

int main(int argc, char** argv) {
  Options o;
  if (argc >= 2) o.scenario = argv[1];
  for (int i = 2; i + 1 < argc; i += 2) {
    std::string k = argv[i], v = argv[i + 1];
    if (k == "--strateji") o.learning = (v != "taskin");
    else if (k == "--cs") o.cs = v;
    else if (k == "--kayip") o.loss = atof(v.c_str());
    else if (k == "--tohum") o.seed = static_cast<uint32_t>(atoi(v.c_str()));
    else if (k == "--cikti") o.out = v;
    else if (k == "--dugum-sayisi") o.nodes = atoi(v.c_str());
  }
  if (o.scenario == "hat") o.nodes = 4;
  if (o.out.empty()) o.out = "sim_" + o.scenario + ".csv";
  FILE* out = fopen(o.out.c_str(), "w");
  if (out == nullptr) {
    fprintf(stderr, "cikti dosyasi acilamadi: %s\n", o.out.c_str());
    return 1;
  }

  // Referans topoloji (Şekil 1): A-B, A-C, B-D, C-D, D-E. 4 kartla E çıkarılır, D tüketici olur.
  const char* neighbors5[5] = {"BC", "AD", "AD", "BCE", "D"};
  const char* neighbors4[4] = {"BC", "AD", "AD", "BC"};
  const char consumerId = (o.nodes == 5) ? 'E' : 'D';

  Medium medium(o.seed * 101 + 7, o.loss);
  std::vector<std::unique_ptr<SimNode>> nodes;
  for (int i = 0; i < o.nodes; ++i) nodes.emplace_back(new SimNode(medium, i, o.seed * 1000 + i, out));
  medium.attach(&nodes);

  for (int i = 0; i < o.nodes; ++i) {
    NodeConfig c;
    c.id = static_cast<char>('A' + i);
    strncpy(c.neighbors, o.nodes == 5 ? neighbors5[i] : neighbors4[i], kMaxNeighbors);
    c.producer = (c.id == 'A');
    c.learning = o.learning;
    c.csEnabled = (o.cs == "ac") || (o.cs == "ara" && c.id != consumerId);
    c.statsPeriodMs = 10000;
    nodes[i]->node.begin(c);
  }

  std::vector<Action> actions;
  uint32_t duration = 0;
  char failedNode = 0;
  uint32_t failAt = 0;
  if (o.scenario == "rtt") {
    // ping adları her seferinde yenidir; CS etkisi olmaz, saf RTT ölçülür.
    actions.push_back({1000, 'B', "iste A ping 200 100"});
    actions.push_back({23000, 'D', "iste A ping 200 100"});
    if (o.nodes == 5) actions.push_back({45000, 'E', "iste A ping 200 100"});
    duration = (o.nodes == 5) ? 68000 : 46000;
  } else if (o.scenario == "cs") {
    actions.push_back({1000, consumerId, "iste A temp 200 100 10"});
    duration = 23000;
  } else if (o.scenario == "strateji") {
    actions.push_back({1000, consumerId, "iste A temp 200 100"});
    duration = 23000;
  } else if (o.scenario == "ariza") {
    actions.push_back({1000, consumerId, "iste A temp 250 0 0 1000"});
    failAt = 20000;
    duration = 60000;
  } else if (o.scenario == "uzun") {
    actions.push_back({1000, consumerId, "iste A temp 1000"});
    duration = 601000;
  } else if (o.scenario == "hat") {
    // Kartlarda seri porttan yazılacak komutların aynısı.
    const char* hat[4] = {"komsu B", "komsu AC", "komsu BD", "komsu C"};
    for (int i = 0; i < 4; ++i) actions.push_back({100, static_cast<char>('A' + i), hat[i]});
    for (char n = 'A'; n <= 'D'; ++n) actions.push_back({200, n, "dugum kapat"});
    for (char n = 'A'; n <= 'D'; ++n) actions.push_back({300, n, "dugum ac"});
    actions.push_back({1000, 'B', "iste A ping 200 100"});
    actions.push_back({23000, 'C', "iste A ping 200 100"});
    actions.push_back({45000, 'D', "iste A ping 200 100"});
    duration = 68000;
  } else {
    fprintf(stderr, "bilinmeyen senaryo: %s\n", o.scenario.c_str());
    return 1;
  }

  size_t nextAction = 0;
  for (gNow = 0; gNow <= duration; ++gNow) {
    medium.deliverUntil(gNow);
    while (nextAction < actions.size() && actions[nextAction].at <= gNow) {
      const Action& a = actions[nextAction++];
      nodes[indexOf(a.node)]->node.command(a.command.c_str());
    }
    if (failAt != 0 && gNow == failAt) {
      // D'nin A'ya giden öğrenilmiş yolu hangi komşudaysa onu kapat (taşkında B'yi kapat).
      Name a;
      Name::fromUri("/mesh/A", a);
      FibEntry* r = nodes[indexOf('D')]->node.forwarder().fib().longestPrefixMatch(a);
      failedNode = (r != nullptr && isNeighborFace(r->nextHop)) ? static_cast<char>(r->nextHop) : 'B';
      nodes[indexOf(failedNode)]->node.setDown(true);
    }
    for (auto& n : nodes) n->node.tick();
  }
  for (auto& n : nodes) n->node.printStats();
  fclose(out);

  Consumer& c = nodes[indexOf(consumerId)]->node.consumer();
  printf("senaryo=%s strateji=%s cs=%s kayip=%.3f tohum=%u dugum=%d\n", o.scenario.c_str(),
         o.learning ? "ogrenme" : "taskin", o.cs.c_str(), o.loss, o.seed, o.nodes);
  printf("ortama basilan cerceve sayisi=%lu\n", static_cast<unsigned long>(medium.frames()));
  printf("tuketici %c: gonderilen=%u alinan=%u zaman_asimi=%u\n", consumerId, c.sent(), c.received(), c.timeouts());
  if (failedNode != 0) printf("ariza: %c dugumu %u ms'de kapatildi\n", failedNode, failAt);
  printf("kayit: %s\n", o.out.c_str());
  return 0;
}
