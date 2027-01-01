# 4. Ölçümler ve yorum

## Yöntem

Her deneyden önce kartlar açılış hâline döndürüldü. Kartlar telefonun Wi-Fi erişim noktasına bağlandı. RTT (isteğin gönderilmesinden yanıtın alınmasına kadar geçen süre) tüketicinin kendi saatiyle ölçüldü. B, C ve D'nin paket kayıtları bilgisayarda toplandı. Bilgisayara bağlı olmayan A'nın iletim sayısı, deney öncesi ve sonrası sayaçlarının farkından bulundu. Grafikler gerçek kart ölçümlerinin özet CSV dosyalarından üretildi.

## RTT ve karşılanma oranı

Önbellek kapalıyken 200 ms aralıkla 200'er istek gönderildi. Üç atlama için A-B-C-D tek hat düzeni kullanıldı.

| Atlama | Karşılanan | Oran | Ortalama RTT (ms) | Ortanca (ms) | %95 (ms) |
|---|---:|---:|---:|---:|---:|
| 1 | 200/200 | %100 | 17,4 | 17 | 23 |
| 2 | 199/200 | %99,5 | 62,7 | 63 | 83 |
| 3 | 199/200 | %99,5 | 106,4 | 108 | 139,1 |

![Atlama sayısına göre RTT dağılımı](grafikler/rtt_atlama.png)

Her ara düğüm RTT'ye yaklaşık 45 ms ekledi: yaklaşık 28 ms Interest iletilmeden önceki 5–50 ms rastgele beklemeden, yaklaşık 5 ms Data öncesindeki 1–10 ms beklemeden, kalanı paketlerin havada geçirdiği süreden kaynaklanır. Yanıtı gelmeyen istek yeniden gönderilmez. Daha zayıf sinyalli ilk oturumda karşılanma %91–95 iken RTT yaklaşık aynıydı; Wi-Fi çok noktaya yayınlarında onay ve yeniden gönderim olmadığı için sinyal zayıfladıkça kayıp artar.

## Önbelleğin etkisi

D aynı 10 adı 20 kez istedi. Önbellek yokken toplam 800 iletim ve 64,9 ms ortalama RTT ölçüldü. Yalnız ara düğümlerde açıkken sonuç 418 iletim ve 19,7 ms; bütün kartlarda açıkken 40 iletim ve 3,2 ms oldu. Karşılanan istek sayıları sırasıyla 200, 198 ve 200'dür. Ara düğümler ilk isteklerden sonra veriyi yerel olarak yanıtlayabilir; tüketicinin önbelleği de açıksa tekrarlanan istek ağa çıkmaz ve RTT 0 ms olabilir. NDN'nin veriyi adıyla istemesi bunu sağlar.

![Önbellek konumuna göre iletim sayısı ve ortalama RTT](grafikler/onbellek.png)

## Taşkın ve öğrenme

Taşkında D yayın yapar, iki ara düğüm iletir, A yanıtlar ve ara düğüm yanıtı D'ye taşır: istek başına 5 iletim. Öğrenmede tek ara düğüm seçilir: istek başına 4 iletim ve %20 daha az toplam iletim (1.000 yerine 800). İki stratejide de 200/200 istek karşılandı. Taşkının ortalama RTT'si 53,5 ms, öğrenmenin 61,8 ms'dir; taşkında daha az bekleyen ara düğümün isteği önce ulaşır.

![Stratejiye göre Interest ve Data iletimleri](grafikler/strateji.png)

## Toparlanma süresi

D'nin kullandığı ara düğüm kapatıldı; kapanıştan sonraki ilk verinin gelişine kadar geçen süre ölçüldü. Interest ömrü 500, 1.000 ve 2.000 ms iken 10'ar arızanın ortanca toparlanma süresi sırasıyla 739, 1.245,5 ve 2.373 ms oldu. Yolun bozulduğu Interest ömrü dolunca anlaşılır; yol silinir ve sonraki istek komşulara yayılarak alternatif yol öğrenilir. Kısa ömür toparlanmayı hızlandırır, ancak normal RTT'den belirgin uzun olmalıdır; aksi hâlde sağlam yol gecikmiş bir yanıt nedeniyle silinebilir.

![Interest ömrüne göre arıza sonrası toparlanma süreleri ve ortancalar](grafikler/toparlanma.png)

## 10 dakikalık çalışma ve istek aralığı

Saniyede bir istekle 600 isteğin 599'u karşılandı (%99,8); ortalama RTT 95,3 ms ve %95 değeri 120 ms oldu. İki veri arasındaki en uzun ara 2.025 ms idi. Tek kayıp yolu bozmadı; sonraki istekler aynı yoldan karşılandı.

![10 dakikada RTT ve yanıtsız istek](grafikler/uzun.png)

İstek aralığı 100–200 ms iken ilk atlama ortancası 5 ms, 700–1.000 ms iken 40 ms oldu; RTT de yaklaşık 35 ms uzadı. 400 ms'de iki durum karışık görüldü. Ağ yaklaşık 0,3 saniyeden uzun süre sessiz kalınca ilk paket gecikiyor; sonraki atlamalar normal kalıyor. Kartların Wi-Fi güç tasarrufu kapalıydı. Telefonun erişim noktası olası neden olsa da bu ayrıca ölçülmedi.

![İstek aralığına göre RTT ve ilk atlama ortancaları](grafikler/aralik.png)

## Bellek

En az boş yığın A (Pico 2 W) için 433.760 bayt; B, C ve D (Pico WH) için 172.496 bayttı ve çalışma boyunca değişmedi. PIT'in en yüksek doluluğu A/B/C/D için 0/24, 8/24, 7/24 ve 5/24; FIB her kartta 1/12, CS 12/12 oldu. Tablolar derleme zamanında sabit boyutludur; çalışma sırasında bellek ayrılmaz. Tek üretici olduğu için FIB'de tek kayıt bulunur; dolu CS'de en uzun süredir kullanılmayan kayıt çıkarılır.
