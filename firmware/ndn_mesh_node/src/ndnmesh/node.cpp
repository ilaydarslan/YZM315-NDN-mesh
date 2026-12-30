// node.cpp - Düğüm cephesi (facade) ve seri port komutları.
#include "node.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace ndnmesh {

Node::Node(Platform& platform, FrameSender& raw, LineWriter& out, SensorReader* sensor)
    : platform_(platform),
      sensor_(sensor),
      link_('?', raw),
      out_(out, link_),
      log_(platform, out_),
      fw_(platform, link_) {}

void Node::begin(const NodeConfig& cfg) {
  cfg_ = cfg;
  link_.setSelf(cfg.id);
  link_.neighbors().set(cfg.neighbors);
  log_.setNode(cfg.id);
  fw_.setEventSink(&log_);
  fw_.setAppFace(this);
  fw_.setStrategy(cfg.learning ? static_cast<ForwardingStrategy*>(&learning_) : &flooding_);
  fw_.setCsEnabled(cfg.csEnabled);
  producer_.begin(&fw_, sensor_, cfg.id);
  consumer_.begin(&fw_, &platform_);
  consumer_.configure(cfg.consumerCfg);

  char buf[140];
  snprintf(buf, sizeof(buf), "# %s", CsvLog::header());
  out_.writeLine(buf);
  snprintf(buf, sizeof(buf), "dugum=%c kart=%s komsular=%s strateji=%s cs=%s uretici=%s", cfg.id,
           platform_.boardName(), link_.neighbors().list(), fw_.strategy()->name(),
           cfg.csEnabled ? "acik" : "kapali", cfg.producer ? "evet" : "hayir");
  say(buf);
  if (cfg.producer) {
    Name prefix;
    const char id[2] = {cfg.id, '\0'};
    prefix.append("mesh");
    prefix.append(id);
    fw_.registerPrefix(prefix);
  }
  if (cfg.consumer) consumer_.start();
  nextStats_ = platform_.nowMs() + cfg.statsPeriodMs;
}

void Node::reset() {
  link_.setDown(false);
  consumer_.reset();
  fw_.resetState();
  fw_.resetStats();
  linkRejects_ = linkIgnored_ = 0;
  const NodeConfig boot = cfg_;
  begin(boot);
}

void Node::onText(const uint8_t* frame, size_t len) {
  char text[kMaxPacket + 1];
  uint8_t kind = 0;
  FaceId from = kFaceNone;
  if (!link_.acceptText(frame, len, kind, from, text, sizeof(text))) return;  // başka düğüme
  if (kind == kLinkReply) {
    out_.writeLine(text);  // uzaktaki kartın satırı, kendi harfiyle: "# A komsular=B"
    return;
  }
  out_.setPeer(from);
  command(text);
  out_.setPeer(kFaceNone);
}

void Node::onFrame(const uint8_t* frame, size_t len) {
  if (LinkLayer::isText(frame, len)) {
    onText(frame, len);
    return;
  }
  FaceId from = kFaceNone;
  const uint8_t* pkt = nullptr;
  size_t pktLen = 0;
  const char* reason = "";
  switch (link_.acceptFrame(frame, len, from, pkt, pktLen, reason)) {
    case LinkLayer::Verdict::Accept:
      fw_.receivePacket(from, pkt, pktLen);
      break;
    case LinkLayer::Verdict::Reject: {
      ++linkRejects_;
      // Kayıtta hangi paketin düşürüldüğü görünsün diye tipini ve adını çöz.
      char t = '-';
      Name name;
      uint32_t nonce = 0;
      bool haveName = false;
      if (len > kLinkHeaderLen) {
        const uint8_t* p = frame + kLinkHeaderLen;
        size_t n = len - kLinkHeaderLen;
        uint32_t type = packetType(p, n);
        if (type == tlv::Interest) {
          Interest i;
          t = 'I';
          if (i.decode(p, n)) {
            name = i.name;
            nonce = i.nonce;
            haveName = true;
          }
        } else if (type == tlv::Data) {
          Data d;
          t = 'D';
          if (d.decode(p, n, false) == Data::DecodeResult::Ok) {
            name = d.name;
            haveName = true;
          }
        }
      }
      fw_.emit("DROP", t, haveName ? &name : nullptr, nonce, from, 0, reason);
      break;
    }
    case LinkLayer::Verdict::Ignore:
      ++linkIgnored_;
      break;
  }
}

void Node::tick() {
  if (link_.isDown()) return;  // kapalı düğüm hiçbir şey yapmaz
  fw_.tick();
  consumer_.tick();
  if (cfg_.statsPeriodMs != 0 && timeReached(platform_.nowMs(), nextStats_)) {
    nextStats_ = platform_.nowMs() + cfg_.statsPeriodMs;
    printStats();
  }
}

void Node::setDown(bool down) {
  if (down == link_.isDown()) return;
  if (down) {
    fw_.emit("NODE", '-', nullptr, 0, kFaceNone, 0, "kapandi");
    link_.setDown(true);
  } else {
    link_.setDown(false);
    fw_.resetState();  // yeniden başlatma: PIT, CS ve öğrenilmiş yollar boşalır
    fw_.emit("NODE", '-', nullptr, 0, kFaceNone, 1, "acildi");
  }
}

void Node::printStats() {
  const ForwarderStats& s = fw_.stats();
  char info[200];
  snprintf(info, sizeof(info),
           "kart=%s;pit=%u/%u;fib=%u/%u;cs=%u/%u;rxI=%lu;rxD=%lu;txI=%lu;txD=%lu;drop=%lu;cs_hit=%lu;"
           "komsu_red=%lu;strateji=%s;cs=%s;rssi=%ld",
           platform_.boardName(),
           static_cast<unsigned>(fw_.pit().used()), static_cast<unsigned>(fw_.pit().capacity()),
           static_cast<unsigned>(fw_.fib().used()), static_cast<unsigned>(fw_.fib().capacity()),
           static_cast<unsigned>(fw_.cs().used()), static_cast<unsigned>(fw_.cs().capacity()),
           static_cast<unsigned long>(s.rxInterest), static_cast<unsigned long>(s.rxData),
           static_cast<unsigned long>(s.txInterest), static_cast<unsigned long>(s.txData),
           static_cast<unsigned long>(s.drops), static_cast<unsigned long>(s.csHits),
           static_cast<unsigned long>(linkRejects_), fw_.strategy()->name(), fw_.csEnabled() ? "acik" : "kapali",
           static_cast<long>(platform_.rssiDbm()));
  fw_.emit("STATS", '-', nullptr, 0, kFaceNone, platform_.freeHeap(), info);
}

bool Node::command(const char* line) {
  char buf[96];
  strncpy(buf, line, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';
  char* argv[8];
  int argc = 0;
  for (char* tok = strtok(buf, " \t\r\n"); tok != nullptr && argc < 8; tok = strtok(nullptr, " \t\r\n")) {
    argv[argc++] = tok;
  }
  if (argc == 0) return false;
  char msg[120];

  if (strcmp(argv[0], "yardim") == 0) {
    say("komutlar: durum | fib | cs ac|kapat | strateji taskin|ogrenme | dugum kapat|ac");
    say("          komsu <BC> | iste <hedef> <temp|ping> <periyot_ms> [adet] [pencere] [omur_ms] | dur");
    say("          sifirla | uzak <dugum> <komut> (bilgisayara takili olmayan karta kablosuz komut)");
    return true;
  }
  if (strcmp(argv[0], "durum") == 0) {
    printStats();
    snprintf(msg, sizeof(msg), "tuketici: gonderilen=%lu alinan=%lu zaman_asimi=%lu",
             static_cast<unsigned long>(consumer_.sent()), static_cast<unsigned long>(consumer_.received()),
             static_cast<unsigned long>(consumer_.timeouts()));
    say(msg);
    return command("fib");
  }
  if (strcmp(argv[0], "fib") == 0) {
    for (size_t i = 0; i < fw_.fib().capacity(); ++i) {
      FibEntry* e = fw_.fib().at(i);
      if (!e->used) continue;
      char uri[kNameMaxLen + 32];
      char face[4];
      e->prefix.toUri(uri, sizeof(uri));
      CsvLog::faceToText(e->nextHop, face);
      snprintf(msg, sizeof(msg), "fib %s -> %s (%s)", uri, face, e->learned ? "ogrenilmis" : "sabit");
      say(msg);
    }
    return true;
  }
  if (strcmp(argv[0], "cs") == 0 && argc >= 2) {
    bool on = strcmp(argv[1], "ac") == 0;
    fw_.setCsEnabled(on);
    if (!on) fw_.cs().clear();
    say(on ? "cs acik" : "cs kapali");
    return true;
  }
  if (strcmp(argv[0], "strateji") == 0 && argc >= 2) {
    if (strcmp(argv[1], "taskin") == 0) {
      fw_.setStrategy(&flooding_);
    } else if (strcmp(argv[1], "ogrenme") == 0) {
      fw_.setStrategy(&learning_);
    } else {
      return false;
    }
    snprintf(msg, sizeof(msg), "strateji=%s", fw_.strategy()->name());
    say(msg);
    return true;
  }
  if (strcmp(argv[0], "dugum") == 0 && argc >= 2) {
    setDown(strcmp(argv[1], "kapat") == 0);
    return true;
  }
  if (strcmp(argv[0], "komsu") == 0 && argc >= 2) {
    link_.neighbors().set(argv[1]);
    snprintf(msg, sizeof(msg), "komsular=%s", link_.neighbors().list());
    say(msg);
    return true;
  }
  if (strcmp(argv[0], "iste") == 0 && argc >= 4) {
    ConsumerConfig c = consumer_.config();
    c.target = argv[1][0];
    strncpy(c.service, argv[2], sizeof(c.service) - 1);
    c.service[sizeof(c.service) - 1] = '\0';
    c.periodMs = static_cast<uint32_t>(strtoul(argv[3], nullptr, 10));
    c.count = argc >= 5 ? static_cast<uint32_t>(strtoul(argv[4], nullptr, 10)) : 0;
    c.repeatWindow = argc >= 6 ? static_cast<uint32_t>(strtoul(argv[5], nullptr, 10)) : 0;
    if (argc >= 7) c.lifetimeMs = static_cast<uint32_t>(strtoul(argv[6], nullptr, 10));
    if (c.periodMs == 0) c.periodMs = 1000;
    consumer_.configure(c);
    consumer_.start();
    snprintf(msg, sizeof(msg), "tuketici basladi: /mesh/%c/%s periyot=%lu adet=%lu pencere=%lu omur=%lu", c.target,
             c.service, static_cast<unsigned long>(c.periodMs), static_cast<unsigned long>(c.count),
             static_cast<unsigned long>(c.repeatWindow), static_cast<unsigned long>(c.lifetimeMs));
    say(msg);
    return true;
  }
  if (strcmp(argv[0], "sifirla") == 0) {
    reset();
    return true;
  }
  if (strcmp(argv[0], "uzak") == 0 && argc >= 3 && isNeighborFace(static_cast<FaceId>(argv[1][0]))) {
    const char* rest = line + (argv[2] - buf);  // komutun kalanı olduğu gibi gider
    if (!link_.sendText(kLinkCommand, static_cast<FaceId>(argv[1][0]), rest)) say("uzak komut gonderilemedi");
    return true;
  }
  if (strcmp(argv[0], "dur") == 0) {
    consumer_.stop();
    say("tuketici durdu");
    return true;
  }
  say("bilinmeyen komut (yardim yazin)");
  return false;
}

}  // namespace ndnmesh
