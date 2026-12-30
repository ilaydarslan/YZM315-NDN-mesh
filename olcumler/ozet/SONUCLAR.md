# Ölçüm sonuçları

Bu dosyayı `tools/ozet.py` ham kayıtlardan üretir, elle düzenlenmez. Süreler milisaniyedir.

## Gidiş-dönüş süresi (RTT)

| Atlama | İstek | Karşılanan | Oran | Ortalama | Ortanca | %95 |
|---|---|---|---|---|---|---|
| 1 | 200 | 200 | %100 | 17,4 | 17 | 23 |
| 2 | 200 | 199 | %99,5 | 62,7 | 63 | 83 |
| 3 | 200 | 199 | %99,5 | 106,4 | 108 | 139,1 |

Önbellek kapalı, 200 ms arayla. 3 atlama için kartlar A-B-C-D diye tek hatta dizildi.

## Önbelleğin etkisi

| Önbellek | Interest iletimi | Data iletimi | Toplam iletim | Önbellek isabeti | Ortalama RTT | Karşılanan |
|---|---|---|---|---|---|---|
| Hiçbir kartta yok | 400 | 400 | 800 | 0 | 64,9 | 200/200 |
| Yalnız ara düğümlerde | 210 | 208 | 418 | 188 | 19,7 | 198/200 |
| Bütün kartlarda | 20 | 20 | 40 | 190 | 3,2 | 200/200 |

D aynı 10 adı 20 kez ister.

## Taşkın ve öğrenme

| Strateji | Interest iletimi | Data iletimi | Toplam iletim | İstek başına | Ortalama RTT | Karşılanan |
|---|---|---|---|---|---|---|
| Taşkın | 600 | 400 | 1.000 | 5 | 53,5 | 200/200 |
| Öğrenme | 400 | 400 | 800 | 4 | 61,8 | 200/200 |

## Ara düğüm kapanınca toparlanma

| Interest ömrü | Arıza sayısı | En kısa | Ortanca | En uzun |
|---|---|---|---|---|
| 500 | 10 | 520 | 739 | 782 |
| 1.000 | 10 | 1.015 | 1.245,5 | 1.523 |
| 2.000 | 10 | 2.016 | 2.373 | 2.502 |

D'nin kullandığı ara düğüm kapatılır. Süre, kapanmadan sonra istenen ilk verinin gelmesine kadardır.

## 10 dakika kesintisiz çalışma

| Süre (dakika) | İstek | Karşılanan | Oran | Ortalama RTT | %95 | İki veri arasındaki en uzun ara |
|---|---|---|---|---|---|---|
| 10 | 600 | 599 | %99,8 | 95,3 | 120 | 2.025 |

Saniyede bir istek.

## İstek aralığının etkisi

| İstekler arası | Karşılanan | İlk atlama (ortanca) | RTT ortanca | RTT %95 |
|---|---|---|---|---|
| 100 | 100/100 | 5 | 66,5 | 83 |
| 200 | 100/100 | 5 | 60 | 81 |
| 400 | 99/100 | 23 | 77 | 114 |
| 700 | 100/100 | 40 | 92 | 114,2 |
| 1.000 | 99/100 | 40 | 99 | 119 |

İki atlama, önbellek kapalı. İlk atlama: Interest'in D'den ara düğüme ulaşma süresi.

## Bellek ve tablo doluluğu

| Düğüm | Kart | En az boş yığın (bayt) | PIT | FIB | CS | En zayıf sinyal |
|---|---|---|---|---|---|---|
| A | Pico2W | 433.760 | 0/24 | 1/12 | 12/12 | -39 dBm |
| B | PicoWH | 172.496 | 8/24 | 1/12 | 12/12 | -54 dBm |
| C | PicoWH | 172.496 | 7/24 | 1/12 | 12/12 | -59 dBm |
| D | PicoWH | 172.496 | 5/24 | 1/12 | 12/12 | -47 dBm |

Tablo sütunları: görülen en çok dolu kayıt / kapasite. Bütün deneylerin en kötü değerleri.
