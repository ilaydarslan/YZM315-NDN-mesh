// apps.cpp - Üretici ve tüketici uygulamaları.
#include "apps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace ndnmesh {

// ---------------------------------------------------------------- Producer

void Producer::onInterest(const Interest& interest) {
  const Name& n = interest.name;
  if (n.size() < 3 || !n.componentEquals(0, "mesh")) return;
  // Interest kaç atlamada geldi? Tüketici HopLimit'i kDefaultHopLimit ile başlatır,
  // her alıcı düğüm 1 azaltır.
  unsigned hops = 0;
  if (interest.hasHopLimit && interest.hopLimit <= kDefaultHopLimit) hops = kDefaultHopLimit - interest.hopLimit;

  Data data;
  data.name = n;
  char text[40];
  if (n.componentEquals(2, "temp")) {
    float c = (sensor_ != nullptr) ? sensor_->readTemperatureC() : 0.0f;
    int tenths = static_cast<int>(c * 10.0f + (c >= 0 ? 0.5f : -0.5f));
    snprintf(text, sizeof(text), "t=%s%d.%d;h=%u", tenths < 0 ? "-" : "", abs(tenths) / 10, abs(tenths) % 10,
             hops);
    data.hasFreshness = true;
    data.freshnessMs = 10000;
  } else if (n.componentEquals(2, "ping")) {
    snprintf(text, sizeof(text), "h=%u", hops);
    data.hasFreshness = true;
    data.freshnessMs = 1000;
  } else {
    fw_->emit("DROP", 'I', &n, interest.nonce, kFaceApp, 0, "bilinmeyen_hizmet");
    return;  // Data yok: Interest zaman aşımına uğrar
  }
  data.setContentText(text);
  fw_->emit("APP_DATA", 'D', &n, 0, kFaceApp, static_cast<int32_t>(hops), text);
  fw_->putData(data);
}

// ---------------------------------------------------------------- Consumer

void Consumer::reset() {
  for (auto& p : pending_) p.used = false;
  sent_ = received_ = timeouts_ = 0;
  running_ = false;
}

void Consumer::start() {
  reset();
  nextSend_ = platform_->nowMs();
  running_ = true;
}

void Consumer::tick() {
  const uint32_t now = platform_->nowMs();
  for (auto& p : pending_) {
    if (p.used && timeReached(now, p.deadline)) {
      p.used = false;
      ++timeouts_;
      fw_->emit("APP_TO", 'I', &p.name, p.nonce, kFaceApp, static_cast<int32_t>(now - p.sentAt), cfg_.service);
    }
  }
  if (!running_ || !timeReached(now, nextSend_)) return;
  if (cfg_.count != 0 && sent_ >= cfg_.count) {
    for (const auto& p : pending_) {
      if (p.used) return;  // son isteklerin yanıtı ya da zaman aşımı bekleniyor
    }
    running_ = false;
    fw_->emit("APP_DONE", '-', nullptr, 0, kFaceApp, static_cast<int32_t>(received_), cfg_.service);
    return;
  }
  // Kayma olmasın diye bir sonraki zamanı periyot kadar ileri al; çok gerideysek yakala.
  nextSend_ += cfg_.periodMs;
  if (timeReached(now, nextSend_)) nextSend_ = now + cfg_.periodMs;
  sendNext();
}

void Consumer::sendNext() {
  const uint32_t now = platform_->nowMs();
  const uint32_t seq = (cfg_.repeatWindow != 0) ? counter_ % cfg_.repeatWindow : counter_;
  ++counter_;

  Interest interest;
  const char target[2] = {cfg_.target, '\0'};
  interest.name.append("mesh");
  interest.name.append(target);
  interest.name.append(cfg_.service);
  interest.name.appendNumber(seq);
  interest.mustBeFresh = cfg_.mustBeFresh;
  interest.hasLifetime = true;
  interest.lifetimeMs = cfg_.lifetimeMs;
  interest.hasHopLimit = true;
  interest.hopLimit = kDefaultHopLimit;
  interest.hasNonce = true;
  interest.nonce = platform_->random32();

  // Bekleyenler tablosuna önce yaz: CS hemen yanıtlayabilir.
  Pending* slot = nullptr;
  for (auto& p : pending_) {
    if (p.used && p.name.equals(interest.name)) slot = &p;
  }
  for (auto& p : pending_) {
    if (slot == nullptr && !p.used) slot = &p;
  }
  if (slot == nullptr) {  // dolu: en eskisini çıkar
    for (auto& p : pending_) {
      if (slot == nullptr || !timeReached(p.sentAt, slot->sentAt)) slot = &p;
    }
  }
  slot->used = true;
  slot->seq = seq;
  slot->sentAt = now;
  slot->deadline = now + cfg_.lifetimeMs;
  slot->nonce = interest.nonce;
  slot->name = interest.name;

  ++sent_;
  fw_->emit("APP_TX", 'I', &interest.name, interest.nonce, kFaceApp, static_cast<int32_t>(seq), cfg_.service);
  fw_->expressInterest(interest);
}

void Consumer::onData(const Data& data) {
  const uint32_t now = platform_->nowMs();
  for (auto& p : pending_) {
    if (!p.used || !p.name.equals(data.name)) continue;
    p.used = false;
    ++received_;
    char info[kContentMax < 40 ? kContentMax + 1 : 41];
    size_t n = data.contentLen < sizeof(info) - 1 ? data.contentLen : sizeof(info) - 1;
    for (size_t i = 0; i < n; ++i) {
      char c = static_cast<char>(data.content[i]);
      info[i] = (c == ',' || c == '\n' || c == '\r') ? ' ' : c;  // CSV'yi bozmasın
    }
    info[n] = '\0';
    fw_->emit("APP_RX", 'D', &data.name, p.nonce, kFaceApp, static_cast<int32_t>(now - p.sentAt), info);
    return;
  }
}

}  // namespace ndnmesh
