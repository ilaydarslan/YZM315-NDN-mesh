// config.h - Derleme zamanında sabit boyutlar ve varsayılan değerler.
//
// G3: Tablo boyutları derleme zamanında sabittir; çalışma sırasında bellek büyümez.
// Bu dosyadaki sayıları değiştirip yeniden derleyerek bellek/başarım dengesini
// deneyebilirsiniz (rapordaki "tablo boyutları" bölümü için).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ndnmesh {

// --- Paket ve ad sınırları ---
constexpr size_t kMaxPacket = 320;      // bir NDN paketinin (TLV) en fazla boyutu, bayt
constexpr size_t kNameMaxLen = 64;      // Name TLV-VALUE en fazla bayt
constexpr size_t kNameMaxComps = 8;     // bir addaki en fazla bileşen
constexpr size_t kContentMax = 128;     // Data içeriği en fazla bayt

// --- Tablo boyutları (G3) ---
constexpr size_t kPitSize = 24;         // PIT kayıt sayısı
constexpr size_t kPitMaxFaces = 4;      // bir PIT kaydındaki en fazla giriş/çıkış yüzü
constexpr size_t kFibSize = 12;         // FIB kayıt sayısı
constexpr size_t kCsSize = 12;          // CS (önbellek) kayıt sayısı
constexpr size_t kDnlSize = 64;         // Dead Nonce List (tekrar/döngü tespiti)
constexpr size_t kSendQueueSize = 8;    // gecikmeli gönderim kuyruğu
constexpr size_t kMaxNeighbors = 6;     // komşu filtresindeki en fazla komşu
constexpr size_t kConsumerWindow = 16;  // tüketicinin aynı anda beklediği en fazla Interest

// --- Zamanlama varsayılanları (ms) ---
constexpr uint32_t kDefaultInterestLifetimeMs = 4000;  // NDN v0.3 varsayılanı
constexpr uint32_t kDnlLifetimeMs = 6000;              // Nonce'un "görüldü" sayılma süresi
constexpr uint32_t kForwardDelayMinMs = 5;             // G6: yeniden yayın öncesi rastgele gecikme
constexpr uint32_t kForwardDelayMaxMs = 50;
constexpr uint32_t kDataDelayMinMs = 1;                // Data geri dönüşü için küçük titreşim
constexpr uint32_t kDataDelayMaxMs = 10;

// --- Kendi kendine öğrenme ---
// Data adının ilk kaç bileşeni FIB'e önek olarak yazılsın: /mesh/A -> 2
constexpr size_t kLearnPrefixComps = 2;

// --- Uygulama ---
constexpr uint8_t kDefaultHopLimit = 16;

}  // namespace ndnmesh
