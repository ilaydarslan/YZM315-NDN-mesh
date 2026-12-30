# NDN Mesh: Pico kartlarında adlandırılmış veri ağı

[![testler](https://github.com/ilaydarslan/YZM315-NDN-mesh/actions/workflows/testler.yml/badge.svg)](https://github.com/ilaydarslan/YZM315-NDN-mesh/actions/workflows/testler.yml)

Raspberry Pi Pico kartlarında çalışan küçük bir NDN (Named Data Networking) iletici ve onunla kurulan dört
düğümlü, çok atlamalı ağ. D düğümü A'nın sıcaklığını adıyla ister (`/mesh/A/temp/42`), veri B ya da C
üzerinden gelir. B kapanırsa ağ kimse dokunmadan C üzerinden yeni yolu öğrenir.

```mermaid
graph LR
  A["A: üretici"] --- B["B: ara düğüm"] --- D["D: tüketici"]
  A --- C["C: ara düğüm"] --- D
```

**Kartları yükleyip denemek ve ölçüm yapmak için: [docs/ADIM_ADIM.md](docs/ADIM_ADIM.md)**

> **Durum (30 Aralık 2026):** Dört kart, telefonun erişim noktası üzerinden birlikte çalışıyor ve ödevdeki bütün
> ölçümler gerçek kartlarda alındı. 10 dakikalık kesintisiz çalışmada 600 isteğin 599'u karşılandı. Rapor `rapor/`
> klasöründe yazılıyor.

## Kart düzeni

| Düğüm | Kart | İşlemci, RAM | Görevi |
|---|---|---|---|
| A | Pico 2 W | RP2350, 520 KB | Üretici: dahili sıcaklık sensörünü `/mesh/A/temp` altında yayınlar |
| B, C | Pico WH | RP2040, 264 KB | Ara düğüm |
| D | Pico WH | RP2040, 264 KB | Tüketici: veriyi periyodik olarak ister |

Ödev belgesi (G1) Pico 2 W ister; üç düğümde Pico WH kullandık. İki kartın Wi-Fi çipi (CYW43439) ve gönderdiği
paketler aynıdır, program RP2040'ın RAM'inin %34'ünü kaplar. Hangi düğümün hangi kart olduğu kayıtlarda da
yazar (`STATS` satırındaki `kart=`).

## Klasörler

```
firmware/ndn_mesh_node/        Karta yüklenen program
  ndn_mesh_node.ino            Karta özgü kısım: Wi-Fi, UDP, seri port, sıcaklık sensörü
  dugum_ayarlari.h             Düğüm harfi ve deney ayarları
  wifi_ayarlari.ornek.h        Wi-Fi adı ve şifresi için örnek (gerçeği depoya girmez)
  src/ndnmesh/                 Çekirdek: kartta ve bilgisayarda AYNI kod
    tlv.*  name.*  packet.*    Paket katmanı: NDN v0.3 TLV, Interest, Data, DigestSha256
    sha256.*                   Data imzası için SHA-256
    tables.*                   PIT, FIB, CS, Dead Nonce List (sabit boyutlu)
    strategy.*                 Taşkın ve kendi kendine öğrenme stratejileri
    forwarder.*                İletici (paket akışı)
    link.*                     Yüz: bağlantı başlığı + komşu filtresi
    apps.*                     Üretici (sıcaklık) ve tüketici (RTT ölçümü)
    log.*                      Zaman damgalı CSV olay kaydı
    node.*                     Hepsini birleştiren düğüm + seri port komutları
    config.h                   Tablo boyutları ve süreler (derleme zamanında sabit)
sim/sim_main.cpp               Çekirdeği bilgisayarda 4 ya da 5 düğümle çalıştıran simülatör
tests/test_*.cpp               Birim testleri (her dosya ayrı bir program), ortak parçalar test_util.h içinde
tools/derle.py                 Her kart için ayrı .uf2 dosyası üretir
tools/seri_kayit.py            Takılı kartları bulur, kayıtlarını tek CSV'de toplar, komut gönderir
tools/deney.py                 Bölüm 7'deki deneyleri tek bilgisayardan sırayla yapar
tools/analiz.py                Tek bir kaydın ölçümlerini ve grafiklerini çıkarır
tools/ozet.py                  Bütün kayıtlardan raporun tablolarını üretir (olcumler/ozet/)
tools/demo.py  demo.html       Ağı tarayıcıda canlı gösterir (demo_baslat.bat ile çift tıklayarak açılır)
docs/ADIM_ADIM.md              Yükleme, ilk deneme, ölçüm ve demo adımları
docs/gorevler/                 Grup üyelerinin görev tarifleri (Issues sekmesindeki kayıtlar bunlara bağlanır)
docs/ornek_sim_sonuclari/      Beş düğümlü simülasyonun kayıtları ve grafikleri
olcumler/                      Kartlardan alınan ham ölçüm kayıtları (CSV); özetleri olcumler/ozet/ içinde
rapor/                         Proje raporunun bölümleri
.github/workflows/testler.yml  Her commit'te testleri GitHub'da kendiliğinden çalıştırır
```

## Gereksinimler nerede karşılanıyor?

| No | Gereksinim | Nerede |
|----|-----------|--------|
| G1 | En az 4 düğüm, en az bir yol ≥2 atlama | Dört kart; komşu tablosu `ndn_mesh_node.ino` içinde (`buildConfig`) |
| G2 | NDN v0.3 TLV (Ek A) | `tlv.cpp`, `packet.cpp`; tanınmayan kritik öğe reddedilir; test: `interest kodlama` |
| G3 | PIT, FIB, CS; boyutlar sabit | `tables.h`, `config.h` (`kPitSize`, `kFibSize`, `kCsSize`); hiç `new/malloc` yok |
| G4 | Aynı ad+Nonce düşürülür, HopLimit 0 iletilmez | `forwarder.cpp` `processInterest` (`tekrar_nonce`, `hoplimit_0`, `hoplimit_bitti`) + Dead Nonce List |
| G5 | PIT'te karşılığı olmayan Data düşürülür | `forwarder.cpp` `processData` (`istenmemis_data`), önbelleğe de alınmaz |
| G6 | Yeniden yayından önce 5–50 ms rastgele gecikme | `config.h` `kForwardDelayMinMs/MaxMs`, `Forwarder::sendInterest` |
| G7 | Ara düğüm düşünce elle müdahalesiz devam | `SelfLearningStrategy::onInterestTimeout` yolu siler, taşkınla yeni yol öğrenilir |
| G8 | Seri porttan zaman damgalı olay kaydı | `log.cpp` (TX, RX, DROP, CS_HIT, SAT, TIMEOUT, FIB_ADD/DEL, STATS...) |
| G9 | İletici grubun kendi kodu | `forwarder.*`, `tables.*`, `strategy.*`; hazır NDN kütüphanesi kullanılmadı |

İş paketleri: Aşama 2 `packet.*`, Aşama 3 `forwarder.*` ve `tables.*`, Aşama 4 `strategy.*` ve `link.*`,
Aşama 5 `apps.*`, Aşama 6 `tools/`.

## 1. Bilgisayarda deneme (kart gerekmez)

C++17 destekleyen bir g++ yeter:

```bash
g++ -std=c++17 -O2 -Ifirmware/ndn_mesh_node/src tests/test_main.cpp firmware/ndn_mesh_node/src/ndnmesh/*.cpp -o testler
./testler                                       # "0 hata" beklenir; öbür tests/test_*.cpp dosyaları da böyle derlenir
g++ -std=c++17 -O2 -Ifirmware/ndn_mesh_node/src sim/sim_main.cpp firmware/ndn_mesh_node/src/ndnmesh/*.cpp -o ndn_sim
./ndn_sim ariza --dugum-sayisi 4                # sim_ariza.csv üretir
python tools/analiz.py sim_ariza.csv --grafik grafikler
```

CMake kullananlar için: `cmake -S . -B build/pc && cmake --build build/pc && ctest --test-dir build/pc`. GitHub
Actions her commit'te aynısını bellek hatası denetimiyle (`-DSANITIZE=ON`) yapar.

Senaryolar: `rtt`, `cs`, `strateji`, `ariza`, `uzun` (10 dk), `hat` (4 düğümle 3 atlama). Seçenekler:
`--strateji taskin|ogrenme`, `--cs ac|kapat|ara`, `--kayip 0.02`, `--tohum 3`, `--dugum-sayisi 4|5`. `--cs ara`
önbelleği yalnızca ara düğümlerde açar; ağ içi önbelleğin etkisini tüketicinin kendi önbelleğinden ayırır.

## 2. Kart için derleme

Bir kez kurulur (denenen sürümler: arduino-cli 1.6.1, arduino-pico 6.5.0):

```powershell
winget install ArduinoSA.CLI
arduino-cli config init --additional-urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
arduino-cli core update-index
arduino-cli core install rp2040:rp2040
```

Sonra `firmware/ndn_mesh_node/wifi_ayarlari.ornek.h` dosyasını `wifi_ayarlari.h` adıyla kopyalayıp Wi-Fi adını
ve şifresini yazın, dosyaları üretin:

```powershell
python tools/derle.py            # dist/A_Pico2W.uf2, dist/B_PicoWH.uf2, dist/C_PicoWH.uf2, dist/D_PicoWH.uf2
python tools/derle.py --yayin    # erişim noktası çok noktaya yayını iletmiyorsa: broadcast, dist/yayin/
```

`.uf2` dosyaları Wi-Fi şifresini içerdiği için depoda yoktur. Arduino IDE ile de yüklenebilir: kart olarak
Raspberry Pi Pico W ya da Pico 2W seçilir, `dugum_ayarlari.h` içindeki `DUGUM` harfi her kart için değiştirilir.

## 3. Yükleme ve ölçüm

Adımlar ve sorun giderme: [docs/ADIM_ADIM.md](docs/ADIM_ADIM.md). B, C ve D bilgisayara takılıyken bütün
deneyler tek komutla yapılır; A başka bir USB güç kaynağında durabilir, kablosuz yönetilir:

```powershell
python tools/deney.py                                          # olcumler/rtt.csv, olcumler/hat.csv ...
python tools/ozet.py                                           # bütün kayıtlardan olcumler/ozet/
python tools/analiz.py olcumler/rtt.csv --grafik grafikler/rtt # tek kaydın ayrıntısı
```

Analizin verdikleri:

| Ölçüm (ödev Bölüm 7) | `analiz.py` çıktısı |
|---|---|
| RTT, 1/2/3 atlama (ortalama, ortanca, %95) | "RTT" tablosu, `rtt_atlama.png` |
| Interest karşılanma oranı | "Karşılanma" satırları |
| Önbelleğin etkisi, taşkın/öğrenme | `--karsilastir` tablosu ("iletim", "iletim/istek", "ort.RTT") |
| Toparlanma süresi | "Toparlanma" satırları, `rtt_zaman.png` |
| Boş yığın ve tablo doluluğu | "Bellek" satırları |

Bilgisayara takılı olmayan düğümün iletim sayısı, deneyin başında ve sonunda okunan sayaçlarının farkıdır.
Kartlar iki bilgisayara dağıtılırsa kayıtlar `+` ile birleştirilir (`bir.csv+iki.csv`); toparlanma süresi
yalnızca aynı bilgisayarda kaydedilen düğümler arasında hesaplanır, çünkü iki bilgisayarın saatleri farklıdır.

## 4. Canlı ekran (demo)

```powershell
python tools/demo.py                                           # ya da demo_baslat.bat dosyasına çift tıklayın
```

![Canlı ekran: B kapalı, veri C üzerinden geliyor](docs/canli_ekran.png)

Tarayıcıda açılan sayfa kartların seri port kayıtlarından beslenir: D'nin her isteği, verinin geçtiği ara düğüm,
kapanan kart ve ağın kaç saniyede toparlandığı görünür. Kablosu çekilip yeniden takılan kart kendiliğinden tanınır.
Çizimdeki paketler yavaşlatılmıştır, gerçekte gidiş dönüş yaklaşık 0,1 saniye sürer.

## Seri port komutları

```
yardim | durum | fib | cs ac|kapat | strateji taskin|ogrenme | dugum kapat|ac
komsu <BC>      çalışırken komşu listesini değiştirir (topoloji kod değiştirmeden düzenlenir)
iste <üretici> <temp|ping> <periyot_ms> [adet] [tekrar_penceresi] [InterestLifetime_ms]
dur             tüketiciyi durdurur
sifirla         ayarları, tabloları ve sayaçları açılıştaki hâline döndürür (iki deney arasında)
uzak <düğüm> <komut>   bilgisayara takılı olmayan karta kablosuz komut; yanıtı bu seri porta yazılır
```

`ping` adları hep yenidir (saf RTT). `temp` ile tekrar penceresi verilirse aynı adlar yeniden istenir (önbellek
deneyi). Ayarlar kalıcı değildir: kart yeniden takılınca başlangıç düzenine döner.

## Kayıt biçimi

```
t_ms,node,ev,pkt,name,nonce,face,val,info
1532,D,TX,I,/mesh/A/temp/7,5f2a91c3,B,35,
1590,D,APP_RX,D,/mesh/A/temp/7,5f2a91c3,APP,58,t=24.1;h=2
```

`face`: komşu harfi, `*` (tüm komşulara yayın) ya da `APP` (yerel uygulama).
`val`: olaya göre RTT (APP_RX), PIT'te kalma süresi (SAT), paket boyu (TX), boş yığın (STATS).
Olaylar: `TX RX DROP CS_HIT AGG SAT TIMEOUT FIB_ADD FIB_DEL APP_TX APP_RX APP_TO APP_DONE APP_DATA STATS NODE`. `seri_kayit.py`
satırın başına bilgisayarın saatini (`pc_ms`) ekler, gönderilen komutları `CMD`, kablosu çekilen kartı `PORT` olarak yazar.
Düşürme nedenleri (`info`): `komsu_degil tekrar_nonce hoplimit_0 hoplimit_bitti istenmemis_data imza_hatali pit_dolu bozuk_paket`.
Data içeriğindeki `h=2`, Interest'in üreticiye kaç atlamada ulaştığıdır (tüketici HopLimit'i 16 ile başlatır).

## Tasarım

```mermaid
classDiagram
  class Node { +begin() +onFrame() +tick() +command() }
  class LinkLayer { +sendPacket() +acceptFrame() }
  class Forwarder { +receivePacket() +expressInterest() +putData() +tick() }
  class ForwardingStrategy { <<interface>> +afterReceiveInterest() +beforeSatisfyInterest() +onInterestTimeout() }
  class EventSink { <<interface>> +onEvent() }
  class PacketSender { <<interface>> +sendPacket() }
  class FrameSender { <<interface>> +sendRaw() }
  class LineWriter { <<interface>> +writeLine() }
  class AppFace { <<interface>> +onInterest() +onData() }
  Node *-- LinkLayer
  Node *-- Forwarder
  Node *-- Producer
  Node *-- Consumer
  Node *-- CsvLog
  Node *-- RemoteEcho
  RemoteEcho ..|> LineWriter
  RemoteEcho --> LineWriter
  Node ..|> AppFace
  LinkLayer *-- NeighborFilter
  LinkLayer ..|> PacketSender
  LinkLayer --> FrameSender
  Forwarder *-- Pit
  Forwarder *-- Fib
  Forwarder *-- Cs
  Forwarder *-- DeadNonceList
  Forwarder --> ForwardingStrategy
  Forwarder --> PacketSender
  Forwarder --> EventSink
  FloodingStrategy ..|> ForwardingStrategy
  SelfLearningStrategy ..|> ForwardingStrategy
  CsvLog ..|> EventSink
  UdpFrameSender ..|> FrameSender
  SimRadio ..|> FrameSender
```

Kullanılan desenler:
- **Strategy:** `ForwardingStrategy` arayüzü, `FloodingStrategy` ve `SelfLearningStrategy`. Çalışırken değişir.
- **Facade:** `Node`, alt sistemleri tek arayüzde toplar; `.ino` ve simülatör yalnızca onu kullanır.
- **Adapter:** `UdpFrameSender` (Arduino `WiFiUDP` sınıfını `FrameSender` yapar), simülatörde `SimRadio`.
- **Observer:** iletici olay yayar (`EventSink`), `CsvLog` dinler. Kayıt biçimi ileticiye dokunmadan değişir.
- **Decorator:** `RemoteEcho`, seri port yazıcısını sarar; uzaktan gelen bir komut çalışırken her satırı komutu
  gönderen düğüme de yollar. Ne seri port ne de komut kodu bunu bilir.
- **Bağımlılığı tersine çevirme (SOLID-D):** çekirdek yalnızca `Platform`, `PacketSender`, `AppFace` gibi arayüzleri
  bilir. Bu sayede aynı kod iki kart tipinde ve bilgisayarda çalışır.

**Bağlantı başlığı.** Wi-Fi'da herkes herkesi duyduğundan, alıcının "bu paketi hangi komşu gönderdi?" sorusunu IP
adresine bakmadan yanıtlayabilmesi için her UDP yükünün başına 4 bayt eklenir:
`'N' | sürüm | gönderen | alıcı ('*' = tüm komşular)`. NDN paketi bunun arkasında olduğu gibi durur. Böylece
DHCP'nin verdiği adresler önemsizleşir ve öğrenme stratejisi paketi tek bir komşuya yöneltebilir. Sürüm yerine
`K` ya da `Y` yazan çerçeve NDN paketi değil, deney yönetimidir (`uzak` komutu ve yanıtı): komşu filtresine ve
sayaçlara karışmaz.

**Wi-Fi katmanındaki kararlar.** İlk üçü kütüphanenin kaynağı incelenerek, sonuncusu kartlarda ölçülerek bulundu:
- Kütüphane ağı ~15 saniye arayıp vazgeçer; hotspot sonradan açılabileceği için bağlanana kadar yeniden denenir.
- `WiFi.status()` yalnızca IP adresine bakar ve erişim noktasının kapandığını görmez; bağlantı Wi-Fi çipine sorulur.
- Çip, bildirilmeyen çok noktaya yayın adreslerini süzebilir; NDN grubunun MAC adresi süzgece elle eklenir.
- Çip ağa her girişte en yüksek hızdan (65-72 Mbps) başlar ve paketlerin çoğu telefona ulaşmaz. Uygun hıza inene
  kadar 102 paketin 36'sı kayboldu, 243 kez yeniden gönderdi. Hız 11 Mbps'e sabitlenince kayıp 0, yeniden
  gönderme 3 oldu (değerler çipin kendi sayaçlarından).

**Bellek.** Tablolar (`config.h`): PIT 24, FIB 12, CS 12, Dead Nonce List 64 kayıt; gönderim kuyruğu 8, paket en çok
320 bayt. Düğümün tamamı (`gNode`) iki kartta da 16.708 bayttır: PIT 3.456, FIB 1.008, CS 4.900, DNL 1.028. Wi-Fi ve
USB yığınlarıyla birlikte statik RAM Pico WH'de 89 KB (%34), Pico 2 W'de 90 KB (%17). Çalışırken boş yığın Pico
WH'de 172.496, Pico 2 W'de 433.760 bayttır ve ölçümler boyunca değişmedi.

## Kart sonuçları (30 Aralık 2026)

Dört kart, telefon erişim noktası, aksi yazmıyorsa 200 istek ve 200 ms aralık. Tabloların tamamı
[olcumler/ozet/SONUCLAR.md](olcumler/ozet/SONUCLAR.md) içindedir; `tools/ozet.py` ham kayıtlardan üretir.

| Ölçüm | Sonuç |
|---|---|
| RTT ortalama / ortanca / %95, 1 atlama (B) | 17,4 / 17 / 23 ms |
| RTT ortalama / ortanca / %95, 2 atlama (D) | 62,7 / 63 / 83 ms |
| RTT ortalama / ortanca / %95, 3 atlama (D, A-B-C-D hattı) | 106,4 / 108 / 139,1 ms |
| Karşılanan istek, 1 / 2 / 3 atlama | 200 / 199 / 199 (200'er istekten) |
| 10 dakika kesintisiz, saniyede bir istek | 599 / 600 |
| Toplam iletim, taşkın / öğrenme | 1000 / 800 |
| Toplam iletim, 10 ad yinelenirken CS kapalı / yalnız ara düğümler / hepsi | 800 / 418 / 40 |
| Aynı deneyde ortalama RTT | 64,9 / 19,7 / 3,2 ms |
| Ara düğüm kapanınca toparlanma, InterestLifetime 0,5 / 1 / 2 sn (10'ar arızanın ortancası) | 0,74 / 1,25 / 2,37 sn |

`olcumler/ilk_oturum/` aynı deneylerin bir bölümünün daha zayıf sinyalle alınmış ilk kayıtlarıdır (ortalama -43 dBm, son
oturumda -34 dBm): RTT yaklaşık aynı, karşılanma %91-95.

## Simülasyon sonuçları (donanım değil!)

Kayıp yok, tohum 1. Gerçek Wi-Fi'da sayılar farklı çıkacaktır.

| Ölçüm | 4 düğüm (bizim düzen) | 5 düğüm (belgedeki topoloji) |
|-------|-------|-------|
| RTT ortalama, 1 / 2 / 3 atlama | 14 / 55 / 91 ms (`hat`) | 14 / 55 / 95 ms |
| Karşılanma, 10 dk kesintisiz | 600 / 601 | 600 / 601 |
| Toplam iletim, 100 Interest (taşkın / öğrenme) | 500 / 401 | 700 / 601 |
| Toplam iletim, 10'luk tekrar penceresi (CS kapalı / yalnız ara düğümler / hepsi) | 401 / 221 / 41 | 601 / 241 / 61 |
| B kapanınca toparlanma (öğrenme, InterestLifetime 1 s) | 1,1 s, 4 zaman aşımı | 1,4 s, 5 zaman aşımı |
| B kapanınca toparlanma (taşkın) | kesinti yok | kesinti yok |

Taşkın kesintisiz sürer çünkü C yolu zaten kullanılmaktadır; karşılığında her Interest'te daha çok iletim yapar.
601. istek, deney bittiği anda gönderildiği için yanıtı kayda girmez.

## Bilinen sınırlar

- Erişim noktasının dağıttığı çok noktaya yayın onaylanmaz ve yeniden gönderilmez. Kaybolan paketi tüketici
  yeniden istemez; bu yüzden sinyal zayıfladıkça karşılanma oranı düşer.
- Ağ yaklaşık 0,3 saniyeden uzun sessiz kalınca ilk paket 35 ms kadar gecikir ("İstek aralığının etkisi" tablosu). Kartların güç
  tasarrufu kapalıdır; gecikme büyük olasılıkla telefonun erişim noktasındandır.
- `uzak` komutu şifresizdir: aynı Wi-Fi ağındaki biri kartlara komut gönderebilir. Yalnızca deney içindir.
- Kütüphanenin UDP alım kuyruğu yaklaşık dört paket tutar; ani yığılmada fazlası düşer.
- Yayın bastırma (komşu aynı Interest'i yaymışsa kendi yayınını iptal etme) yok; eklenirse taşkın maliyeti düşer.
- Gecikmeli gönderim kuyruğundaki bir Interest, beklerken Data gelse bile gönderilir (nadir, zararsız).
- Interest yeniden kodlanırken tanınmayan kritik olmayan öğeler atılır.

## Kullanılan hazır kod ve araçlar

- [arduino-pico](https://github.com/earlephilhower/arduino-pico) 6.5.0 (Earle Philhower): Wi-Fi, UDP/IP yığını, seri port,
  `analogReadTemp()`. Derleme: arduino-cli 1.6.1.
- Python: pyserial (seri port), matplotlib (grafikler).
- Hazır NDN kütüphanesi kullanılmadı; TLV ve SHA-256 (FIPS 180-4) bu depoda yazıldı.
- Kod ve belgeler bir yapay zekâ kodlama asistanıyla (Claude) birlikte hazırlandı.
