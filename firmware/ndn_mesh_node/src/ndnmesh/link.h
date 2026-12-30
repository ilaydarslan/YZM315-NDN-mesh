// link.h - Yüz (face) katmanı: bağlantı başlığı + komşu filtresi (Bölüm 4.1).
//
// Tüm düğümler aynı Wi-Fi'da olduğu için herkes herkesi duyar. Çok atlamalı yapı
// komşu filtresiyle kurulur: düğüm yalnızca yapılandırmadaki komşularından gelen
// çerçeveleri kabul eder. Kimin gönderdiğini bilmek için her UDP yükünün başına
// 4 baytlık küçük bir bağlantı başlığı eklenir; NDN paketi bunun arkasından,
// NDN Paket Biçimi v0.3'e uygun olarak, olduğu gibi gelir.
//
//   bayt 0 : 'N'  (sihirli bayt)
//   bayt 1 : 1    (başlık sürümü)
//   bayt 2 : gönderen düğüm ('A'..'Z')
//   bayt 3 : alıcı düğüm ('A'..'Z') ya da '*' (tüm komşular)
//   bayt 4-: NDN paketi (Interest ya da Data TLV)
//
// Yönetim çerçevesi: bayt 1'de sürüm yerine 'K' (komut) ya da 'Y' (yanıt satırı) yazar, arkasından düz
// metin gelir. Bilgisayara takılı olmayan bir kartı deney sırasında yönetmek içindir. NDN paketi
// değildir: komşu filtresine takılmaz, ileticiye girmez, ölçüm sayaçlarına ve kayda karışmaz.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "interfaces.h"

namespace ndnmesh {

constexpr uint8_t kLinkMagic = 'N';
constexpr uint8_t kLinkVersion = 1;
constexpr size_t kLinkHeaderLen = 4;
constexpr size_t kMaxFrame = kLinkHeaderLen + kMaxPacket;
constexpr uint8_t kLinkCommand = 'K';  // yönetim: komut satırı
constexpr uint8_t kLinkReply = 'Y';    // yönetim: komutun yazdığı satır

class NeighborFilter {
 public:
  bool set(const char* ids);  // örn. "BC"
  bool allows(FaceId id) const;
  const char* list() const { return ids_; }

 private:
  char ids_[kMaxNeighbors + 1] = {};
};

class LinkLayer : public PacketSender {
 public:
  enum class Verdict { Accept, Ignore, Reject };

  LinkLayer(char selfId, FrameSender& raw) : self_(selfId), raw_(raw) {}

  void setSelf(char id) { self_ = id; }
  char self() const { return self_; }
  NeighborFilter& neighbors() { return filter_; }
  void setFilterEnabled(bool on) { filterEnabled_ = on; }  // B1 (gerçek LoRa mesh) için kapatılabilir
  void setDown(bool down) { down_ = down; }               // düğüm arızası benzetimi
  bool isDown() const { return down_; }

  // PacketSender: NDN paketini başlıkla sarıp ortama basar.
  bool sendPacket(FaceId dst, const uint8_t* pkt, size_t len) override;

  // Gelen çerçeveyi denetler. Accept ise from/pkt/pktLen doldurulur.
  // Ignore: kendi yankımız ya da başka düğüme özel çerçeve (sessizce atılır).
  // Reject: bozuk başlık ya da komşu olmayan gönderen (reason doldurulur, kaydedilir).
  Verdict acceptFrame(const uint8_t* frame, size_t len, FaceId& from, const uint8_t*& pkt, size_t& pktLen,
                      const char*& reason) const;

  // Yönetim çerçevesi (kind: kLinkCommand / kLinkReply). Düğüm "dugum kapat" ile susturulmuşken de
  // çalışır; yoksa uzaktaki kart yeniden açılamazdı. Uzun metin kMaxPacket baytta kesilir.
  bool sendText(uint8_t kind, FaceId dst, const char* text);
  static bool isText(const uint8_t* frame, size_t len);
  // Bu düğüme gelen yönetim çerçevesiyse kind, from ve text (sonu '\0') doldurulur.
  bool acceptText(const uint8_t* frame, size_t len, uint8_t& kind, FaceId& from, char* text, size_t cap) const;

 private:
  char self_;
  FrameSender& raw_;
  NeighborFilter filter_;
  bool filterEnabled_ = true;
  bool down_ = false;
  uint8_t frameBuf_[kMaxFrame] = {};
};

}  // namespace ndnmesh
