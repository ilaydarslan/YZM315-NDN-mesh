# 1. Giriş, donanım ve ağ düzeni

## 1.1 Amaç

Bu projede Raspberry Pi Pico kartlarında çalışan küçük bir NDN (Named Data Networking) iletici yazdık ve onunla
dört düğümlü, çok atlamalı bir ağ kurduk. NDN'de paketler bir makinenin adresine değil, verinin adına gönderilir.
Tüketici `/mesh/A/temp/42` adını taşıyan bir **Interest** yollar; bu veriye sahip olan herhangi bir düğüm aynı adla
bir **Data** paketi döndürür. Ağımızda A düğümü sıcaklığını yayınlar, D düğümü onu ister, B ve C düğümleri aradaki
yolu kurar. B ya da C kapanırsa ağ kimse dokunmadan öbür yoldan çalışmayı sürdürür.

## 1.2 Donanım

| Düğüm | Kart | İşlemci, RAM | Görev |
|---|---|---|---|
| A | Raspberry Pi Pico 2 W | RP2350, 520 KB | Üretici: dahili sıcaklık sensörünü yayınlar |
| B, C | Raspberry Pi Pico WH | RP2040, 264 KB | Ara düğüm |
| D | Raspberry Pi Pico WH | RP2040, 264 KB | Tüketici |

Ödev belgesi (G1) dört Pico 2 W ister. Elimizde bir Pico 2 W ve üç Pico WH vardı; ağı bu kartlarla kurduk. İki
kartın Wi-Fi çipi aynıdır (CYW43439), gönderdikleri paketler de aynıdır. Fark işlemci ve RAM'dedir: bizim program
Pico WH'nin 264 KB RAM'inin %34'ünü kullanır, yani daha küçük kart da yeter. Aynı kod iki kart için ayrı ayrı
derlenir. Hangi ölçümün hangi kartta alındığı kayıtlarda yazar (`STATS` satırındaki `kart=`).

B, C ve D bilgisayara, A bir taşınabilir şarj cihazına bağlıydı. A'nın sayaçları kablosuz okundu.

## 1.3 Ağ düzeni

Kartlar aynı telefonun 2,4 GHz erişim noktasına bağlanır. NDN paketleri UDP içinde, NDN'e ayrılmış çok noktaya
yayın adresine (224.0.23.170, port 56363) gider. Bu ortamda herkes herkesi duyar; çok atlamalı yapıyı **komşu
filtresi** kurar: her düğüm yalnızca komşu listesindeki düğümlerin paketlerini kabul eder, gerisini düşürür.

```
    A --- B        A: B, C          D, A'nın verisine iki atlamada ulaşır.
    |     |        B: A, D          A ile D arasında iki ayrı yol vardır:
    C --- D        C: A, D          A-B-D ve A-C-D
                   D: B, C
```

Bu, ödevdeki referans topolojinin E düğümü çıkarılmış hâlidir (Bölüm 4.2). Üç atlamayı da ölçebilmek için komşu
listelerini çalışırken `komsu` komutuyla değiştirip kartları A-B-C-D diye tek hatta dizdik; kod değişmedi, kartlar
yeniden yüklenmedi.

Alıcının "bu paketi hangi komşu gönderdi?" sorusunu yanıtlayabilmesi için her UDP paketinin başına 4 baytlık bir
bağlantı başlığı ekledik: `'N' | sürüm | gönderen | alıcı`. NDN paketi bunun arkasında değişmeden durur. Alıcı `*`
ise paket bütün komşulara, bir harfse yalnızca o komşuya yöneliktir. Böylece DHCP'nin verdiği IP adresleri
önemsizleşir ve öğrenme stratejisi paketi tek bir komşuya yollayabilir.

## 1.4 Yazılımın parçaları

| Ödev Bölüm 4.3 | Dosya (`src/ndnmesh/`) |
|---|---|
| Yüz: UDP soketi, komşu filtresi | `link`, `ndn_mesh_node.ino` |
| Paket katmanı | `tlv`, `name`, `packet`, `sha256` |
| İletici | `forwarder`, `tables`, `strategy` |
| Uygulama: üretici ve tüketici | `apps` |
| Kayıt | `log` |

Karta özgü olan yalnızca `ndn_mesh_node.ino` dosyasıdır. Geri kalan kod kartta ve bilgisayarda aynıdır; bu sayede
birim testlerini ve simülatörü kart olmadan çalıştırabildik.
