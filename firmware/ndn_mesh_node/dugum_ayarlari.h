// dugum_ayarlari.h - Düğüm kimliği ve deney ayarları.
//
// Dört kartlı düzen (ödev Bölüm 4.2: E çıkarılır, D tüketici olur):
//
//     A --- B
//     |     |        A üretici (sıcaklık), B ve C ara düğüm, D tüketici.
//     C --- D        A ile D komşu değildir: veri B ya da C üzerinden gelir.
//
// Wi-Fi adı ve şifresi burada değil, depoya girmeyen wifi_ayarlari.h dosyasındadır.
#pragma once

// Bu kartın harfi. tools/derle.py her kart için derleme bayrağıyla verir (-DDUGUM=65, yani 'A').
// Arduino IDE ile yüklüyorsanız aşağıdaki harfi her kart için elle değiştirin.
#ifndef DUGUM
#define DUGUM 'A'
#endif

// 0: NDN çok noktaya yayın adresi 224.0.23.170:56363 (ödevdeki varsayılan)
// 1: aynı portta UDP yayını (broadcast) - erişim noktası çok noktaya yayını iletmiyorsa
//    (tools/derle.py --yayin)
#ifndef YAYIN_KULLAN
#define YAYIN_KULLAN 0
#endif

#define BES_DUGUM 0         // 0: dört kart (A-D), 1: beş kart (D'ye bağlı E eklenir, tüketici E olur)
#define STRATEJI_OGRENME 1  // 1: kendi kendine öğrenme, 0: taşkın (seri porttan da değişir)
#define CS_ACIK 1           // 1: içerik deposu açık (seri porttan "cs kapat" ile kapanır)

// Tüketici açılışta kendiliğinden başlasın mı? (0 ise seri porttan "iste A temp 1000" yazın)
#define TUKETICI_OTOMATIK 1
#define TUKETICI_PERIYOT_MS 1000
#define TUKETICI_OMUR_MS 2000
