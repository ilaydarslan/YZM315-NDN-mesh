// dugum_ayarlari.h - Her kart için yalnızca DUGUM satırını değiştirip yükleyin.
//
// Referans topoloji (ödev Şekil 1):   A - B - D - E
//                                       \     /
//                                         C
// A üretici (sıcaklık), E tüketici. Dört kartla çalışırken BES_DUGUM 0 yapın:
// E çıkar, D tüketici olur.
#pragma once

#define DUGUM 'A'  // <-- bu kartın kimliği: 'A', 'B', 'C', 'D' ya da 'E'

// Ortak Wi-Fi (2,4 GHz). Telefon erişim noktasında "istemci yalıtımı" kapalı olmalı.
#define WIFI_AD "mesh-lab"
#define WIFI_SIFRE "degistir-beni"

// 0: NDN çok noktaya yayın adresi 224.0.23.170:56363 (ödevdeki varsayılan)
// 1: aynı portta UDP yayını (broadcast) - erişim noktası çok noktaya yayını iletmiyorsa
#define YAYIN_KULLAN 0

#define BES_DUGUM 1         // 1: beş kart (A-E), 0: dört kart (A-D)
#define STRATEJI_OGRENME 1  // 1: kendi kendine öğrenme, 0: taşkın (seri porttan da değişir)
#define CS_ACIK 1           // 1: içerik deposu açık (seri porttan "cs kapat" ile kapanır)

// Tüketici açılışta kendiliğinden başlasın mı? (0 ise seri porttan "iste A temp 1000" yazın)
#define TUKETICI_OTOMATIK 1
#define TUKETICI_PERIYOT_MS 1000
#define TUKETICI_OMUR_MS 2000
