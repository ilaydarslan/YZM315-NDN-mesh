# NDN Mesh – Raspberry Pi Pico 2 W (başlangıç kodu)

"Raspberry Pi Pico 2 W ile NDN Tabanlı Mesh Ağ Tasarımı ve Gerçeklemesi" proje ödevi için
iletici (forwarder), paket katmanı, uygulama, kayıt, PC simülatörü ve ölçüm araçları.

> **Durum:** Çekirdek kod bilgisayarda derlendi ve sınandı (9 test grubunda 50 kontrol, 5 simülasyon
> senaryosu, 10 dakikalık kesintisiz çalışma). **Pico 2 W üzerinde henüz çalıştırılmadı.**
> Kartlar gelince ilk iş Aşama 1'i (aşağıda) yapıp Wi-Fi/UDP kısmını doğrulayın.

## Klasörler

```
firmware/ndn_mesh_node/        Arduino çizimi (Pico'ya yüklenen kod)
  ndn_mesh_node.ino            Wi-Fi, UDP, seri port yapıştırıcısı
  dugum_ayarlari.h             HER KART İÇİN DEĞİŞEN TEK DOSYA (DUGUM 'A'..'E', Wi-Fi)
  src/ndnmesh/                 Çekirdek: Pico'da ve PC'de AYNI kod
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
sim/sim_main.cpp               Çekirdeği PC'de 5 düğümle çalıştıran simülatör
tests/test_main.cpp            Birim testleri
tools/seri_kayit.py            Tüm kartların seri çıktısını tek CSV'de toplar
tools/analiz.py                Bölüm 7 ölçümlerini ve grafikleri çıkarır
docs/ornek_sim_sonuclari/      Simülatörle üretilmiş örnek kayıtlar ve grafikler
```

## Gereksinimler nerede karşılanıyor?

| No | Gereksinim | Nerede |
|----|-----------|--------|
| G1 | En az 4 düğüm, en az bir yol ≥2 atlama | `dugum_ayarlari.h` (`BES_DUGUM`), komşu tablosu `.ino` içinde |
| G2 | NDN v0.3 TLV (Ek A) | `tlv.cpp`, `packet.cpp`; tanınmayan kritik öğe reddi; test: `interest kodlama` |
| G3 | PIT, FIB, CS; boyutlar sabit | `tables.h`, `config.h` (`kPitSize`, `kFibSize`, `kCsSize`); hiç `new/malloc` yok |
| G4 | Aynı ad+Nonce düşürülür, HopLimit 0 iletilmez | `forwarder.cpp` `processInterest` (`tekrar_nonce`, `hoplimit_0`, `hoplimit_bitti`) + Dead Nonce List |
| G5 | PIT'te karşılığı olmayan Data düşürülür | `forwarder.cpp` `processData` (`istenmemis_data`), önbelleğe de alınmaz |
| G6 | Yeniden yayından önce 5–50 ms rastgele gecikme | `config.h` `kForwardDelayMinMs/MaxMs`, `Forwarder::sendInterest` |
| G7 | Ara düğüm düşünce elle müdahalesiz devam | `SelfLearningStrategy::onInterestTimeout` yolu siler → taşkınla yeni yol öğrenilir |
| G8 | Seri porttan zaman damgalı olay kaydı | `log.cpp` (TX, RX, DROP, CS_HIT, SAT, TIMEOUT, FIB_ADD/DEL, STATS...) |
| G9 | İletici grubun kendi kodu | `forwarder.*`, `tables.*`, `strategy.*` — hazır kütüphane kullanılmadı |

İş paketleri: Aşama 2 → `packet.*`, Aşama 3 → `forwarder.*`/`tables.*`, Aşama 4 → `strategy.*` + `link.*`,
Aşama 5 → `apps.*`, Aşama 6 → `tools/`.

## 1. Bilgisayarda deneme (donanım gerekmez)

```bash
cmake -S . -B build && cmake --build build
./build/ndn_testler                       # 50 kontrol, 0 hata beklenir
./build/ndn_sim rtt                       # sim_rtt.csv üretir
python tools/analiz.py sim_rtt.csv --grafik grafikler
```

Windows'ta en kolayı WSL (Ubuntu) ya da MSYS2; Visual Studio'da "C++ ile masaüstü geliştirme"
iş yüküyle CMake projesi olarak da açılır. CMake yoksa tek satır:
`g++ -std=c++17 -O2 -Ifirmware/ndn_mesh_node/src sim/sim_main.cpp firmware/ndn_mesh_node/src/ndnmesh/*.cpp -o ndn_sim`

Simülatör senaryoları: `rtt`, `cs`, `strateji`, `ariza`, `uzun` (10 dk). Seçenekler:
`--strateji taskin|ogrenme`, `--cs ac|kapat|ara`, `--kayip 0.02`, `--tohum 3`, `--dugum-sayisi 4`.
`--cs ara` önbelleği yalnızca ara düğümlerde açar; ağ içi önbelleğin etkisini tüketicinin kendi
önbelleğinden ayırmak için kullanın.

## 2. Pico 2 W'ye yükleme

1. Arduino IDE → Tercihler → Ek kart yöneticisi adresleri:
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. Kart Yöneticisi → "Raspberry Pi Pico/RP2040/RP2350" (Earle Philhower) kur → kart: **Raspberry Pi Pico 2W**.
3. `firmware/ndn_mesh_node/ndn_mesh_node.ino` dosyasını aç. `dugum_ayarlari.h` içinde Wi-Fi adını/şifresini yaz.
4. Her kart için yalnızca `#define DUGUM 'A'` satırını değiştirip yükle (A, B, C, D, E).
5. Seri Monitör 115200 baud: `yardim` yaz.

Erişim noktası: 2,4 GHz, **istemci yalıtımı (client isolation) kapalı**. Telefon hotspot'u olur.

**Önce Aşama 1'i doğrulayın:** İki kartı yükleyin (A ve B), B'de `iste A ping 1000 10` yazın.
B'nin çıktısında `APP_RX` satırları görünmeli. Görünmüyorsa:
- Derleme `beginMulticast`/`beginPacketMulticast` satırlarında hata veriyorsa ya da paket gelmiyorsa
  `dugum_ayarlari.h` içinde `YAYIN_KULLAN 1` yapın (UDP broadcast). Bu iki çağrı ESP8266 Arduino
  çekirdeğinin adlarıyla yazıldı; arduino-pico'daki tam imzaları doğrulayamadım.
- Hiçbir kayıt yoksa Wi-Fi bağlantı satırına (`# A baglandi ip=...`) bakın.

Dört kartla: `BES_DUGUM 0` yapın; E yoktur, D tüketicidir (en uzun yol 2 atlama).

## 3. Ölçümler (Bölüm 7)

Bütün kartları bilgisayara bağlayıp kayıt toplayıcıyı başlatın:

```bash
pip install pyserial matplotlib
python tools/seri_kayit.py --port A=COM3 --port B=COM4 --port C=COM5 --port D=COM6 --port E=COM7 --cikti rtt.csv
```

Toplayıcı açıkken klavyeden `<düğüm> <komut>` yazarak kartlara komut gönderilir:

| Ölçüm | Ne yazılır | Sonra |
|-------|-----------|-------|
| RTT 1/2/3 atlama | `E dur`, sonra sırayla `B iste A ping 200 100`, `D iste A ping 200 100`, `E iste A ping 200 100` | `python tools/analiz.py rtt.csv --grafik g` |
| Karşılanma oranı | (her kayıtta otomatik) | analiz çıktısındaki "Karşılanma" |
| Önbelleğin etkisi | `hepsi cs kapat` + `E iste A temp 200 100 10`; sonra yeni kayıtla `hepsi cs ac` ile tekrar | `analiz.py cs_kapali.csv cs_acik.csv --karsilastir` |
| Taşkın / öğrenme | `hepsi strateji taskin` + `E iste A temp 200 100`; sonra `hepsi strateji ogrenme` ile tekrar | `--karsilastir` → "iletim" sütunu |
| Toparlanma süresi | `E iste A temp 250 0 0 1000` çalışırken `hepsi fib` ile D'nin yolunu görün, o ara düğümde `B dugum kapat` (ya da B'nin USB'sini çekin) | "Toparlanma" satırı |
| Bellek | STATS satırları 10 sn'de bir gelir (boş yığın + tablo doluluğu) | "Bellek" satırları |

`iste` komutu: `iste <üretici> <temp|ping> <periyot_ms> [adet] [tekrar_penceresi] [InterestLifetime_ms]`.
`ping` adları hep yenidir (saf RTT), `temp` + pencere aynı adları yeniden ister (önbellek deneyi).

Ham kayıtlar CSV olarak teslim edilir (Bölüm 9). `--csv-disa rtt_ham.csv` yalnızca RTT verisini ayırır.

## Seri port komutları

```
yardim | durum | fib | cs ac|kapat | strateji taskin|ogrenme | dugum kapat|ac
komsu <BC>      çalışırken komşu listesini değiştir (topolojiyi kod değiştirmeden düzenle)
iste ...        tüketiciyi başlat          dur   tüketiciyi durdur
```

## Kayıt biçimi

```
t_ms,node,ev,pkt,name,nonce,face,val,info
1532,D,TX,I,/mesh/A/temp/7,5f2a91c3,B,36,
1610,E,APP_RX,D,/mesh/A/temp/7,5f2a91c3,APP,97,t=24.1;h=3
```

`face`: komşu harfi, `*` (tüm komşulara yayın) ya da `APP` (yerel uygulama).
`val`: olaya göre RTT (APP_RX), PIT'te kalma süresi (SAT), paket boyu (TX), boş yığın (STATS).
Olaylar: `TX RX DROP CS_HIT AGG SAT TIMEOUT FIB_ADD FIB_DEL APP_TX APP_RX APP_TO APP_DATA STATS NODE`.
Düşürme nedenleri (`info`): `komsu_degil tekrar_nonce hoplimit_0 hoplimit_bitti istenmemis_data imza_hatali pit_dolu bozuk_paket`.
Data içeriğindeki `h=3`, Interest'in üreticiye kaç atlamada ulaştığıdır (tüketici HopLimit'i 16 ile başlatır).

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
  class AppFace { <<interface>> +onInterest() +onData() }
  Node *-- LinkLayer
  Node *-- Forwarder
  Node *-- Producer
  Node *-- Consumer
  Node *-- CsvLog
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

Kullanılan desenler (dersin 09–12 notlarıyla bağlantılı):
- **Strategy:** `ForwardingStrategy` → `FloodingStrategy`, `SelfLearningStrategy`. Çalışırken değişir.
- **Facade:** `Node`, alt sistemleri tek arayüzde toplar; `.ino` ve simülatör yalnızca onu kullanır.
- **Adapter:** `UdpFrameSender` (Arduino `WiFiUDP` → `FrameSender`), simülatörde `SimRadio`.
- **Observer:** iletici olay yayar (`EventSink`), `CsvLog` dinler. Kayıt biçimi ileticiye dokunmadan değişir.
- **Bağımlılığı tersine çevirme (SOLID-D):** çekirdek yalnızca `Platform`, `PacketSender`, `AppFace` arayüzlerini bilir;
  bu sayede aynı kod Pico'da ve PC'de çalışır, LoRa yüzü (B1) eklemek için yalnızca yeni bir `FrameSender` yazılır.

**Bağlantı başlığı kararı:** Wi-Fi'da herkes herkesi duyduğundan, alıcının "bu paketi hangi komşu gönderdi?"
sorusunu IP adresine bakmadan yanıtlayabilmesi için her UDP yükünün başına 4 bayt eklenir:
`'N' | sürüm | gönderen | alıcı ('*' = tüm komşular)`. NDN paketi bunun arkasında olduğu gibi durur.
Böylece DHCP'nin verdiği adresler önemsizleşir ve "yalnızca o komşuya gönder" (öğrenme stratejisi) mümkün olur.
Rapordaki tasarım kararları bölümünde bu gerekçeyi yazın. B3 (NFD ile çalışma) için PC'de bu başlığı
ekleyip çıkaran küçük bir köprü gerekir.

**Tablo boyutları** (`config.h`): PIT 24, FIB 12, CS 12, DNL 64, gönderim kuyruğu 8, paket ≤ 320 bayt.
PC'de ölçülen boyutlar: PIT 3,5 KB, FIB 1 KB, CS 4,9 KB, DNL 1 KB; iletici nesnesi toplam ~14 KB,
düğümün tamamı ~17 KB. Hepsi statik bellektir (520 KB SRAM'in ~%3'ü; Wi-Fi yığını ayrıca ~40 KB kullanır).
Raporda bu sayıları değiştirip bellek/başarım ilişkisini gösterebilirsiniz.

## Simülasyon örnek sonuçları (donanım değil!)

`docs/ornek_sim_sonuclari/` — kayıp yok, tohum 1. Gerçek Wi-Fi'da sayılar farklı çıkacaktır.

| Ölçüm | Sonuç |
|-------|-------|
| RTT ortalama (1 / 2 / 3 atlama) | 14 / 55 / 95 ms (çoğu G6 gecikmesinden) |
| Karşılanma (10 dk kesintisiz) | 600 / 601 |
| Toplam iletim, 100 Interest (taşkın / öğrenme) | 700 / 601 |
| Toplam iletim, 10'luk tekrar penceresi (CS kapalı / yalnız ara düğümler / hepsi açık) | 601 / 241 / 61 |
| B kapanınca toparlanma (öğrenme, InterestLifetime 1 s) | ≈ 1,4 s, 5 zaman aşımı |
| B kapanınca toparlanma (taşkın) | kesinti yok (C yolu zaten kullanılıyor), ama her Interest'te daha çok iletim |

## Bilinen sınırlar / sıradaki işler

- Pico'da çalıştırılmadı; Wi-Fi/UDP kısmı (`.ino`) yalnızca sahte başlıklarla sözdizimi açısından denetlendi.
- Yayın bastırma (komşu aynı Interest'i yaymışsa kendi yayınını iptal etme) yok; eklenirse taşkın maliyeti düşer.
- Gecikmeli gönderim kuyruğundaki bir Interest, beklerken Data gelse bile gönderilir (nadir, zararsız ama gereksiz iletim).
- Interest yeniden kodlanırken tanınmayan kritik olmayan öğeler atılır.
- Ek puanlar: B1 için `FrameSender`'ı gerçekleyen bir LoRa sınıfı + `link_.setFilterEnabled(false)`;
  B2 için `Data::encode/decode`'a HMAC-SHA256 (imza tipi 4) eklenebilir (SHA-256 zaten var).

## Kullanılan hazır kod ve araçlar (raporda belirtilmeli)

- Arduino-Pico çekirdeği (Earle Philhower) — Wi-Fi, UDP, `analogReadTemp()`.
- Hazır NDN kütüphanesi kullanılmadı; TLV ve SHA-256 (FIPS 180-4) bu depoda yazıldı.
- Kod, bir yapay zekâ kodlama asistanıyla (Claude) birlikte hazırlandı; ödevin "LLM kullanmak şarttır"
  koşuluna dair bunu raporda belirtmeniz gerekir.
