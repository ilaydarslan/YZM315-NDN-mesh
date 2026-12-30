# Adım adım: yükleme, ilk deneme, ölçümler

Bu sayfa için kod bilmek gerekmez. Kartların arasında kablo yoktur, telefonun Wi-Fi'ı üzerinden konuşurlar.
B, C ve D laptopa takılır; A'ya yalnızca elektrik yeter (powerbank, şarj aleti, başka bir laptop).

![Kurulum şeması](kurulum_semasi.svg)

| Etiket | Kart | Yüklenecek dosya | Görevi | Takılacağı yer |
|---|---|---|---|---|
| **A** | Pico 2 W | `dist/A_Pico2W.uf2` | Üretici: sıcaklığını verir | Powerbank ya da başka USB gücü |
| **B** | Pico WH | `dist/B_PicoWH.uf2` | Ara düğüm | Laptop |
| **C** | Pico WH | `dist/C_PicoWH.uf2` | Ara düğüm | Laptop |
| **D** | Pico WH | `dist/D_PicoWH.uf2` | Tüketici: A'nın verisini ister | Laptop |

## 1. Telefonda Wi-Fi ağını açın

Ağın adı ve şifresi `firmware/ndn_mesh_node/wifi_ayarlari.h` dosyasında yazar. Telefondaki ad ve şifre
bununla harfi harfine aynı olmalı.

- **Android:** Ayarlar → Mobil erişim noktası. Adı ve şifreyi yazın; güvenlik **WPA2**, bant **2,4 GHz**.
- **iPhone:** Ağın adı telefonun adıdır. Ayarlar → Genel → Hakkında → Ad kısmına ağ adını yazın. Sonra
  Ayarlar → Kişisel Erişim Noktası'nda şifreyi yazın ve en alttaki uyumluluk seçeneğini açın (İngilizcesi
  "Maximize Compatibility"; bandı 2,4 GHz yapar). Kartlar bağlanana kadar bu ekranda kalın.

Ölçüm sırasında bu ağa laptop ya da başka telefon bağlamayın; süreleri bozabilir.

## 2. Programı kartlara yükleyin (her kart için bir kez)

1. Kart takılı değilken üstündeki **tek düğmeyi** (BOOTSEL) basılı tutun.
2. Düğmeyi bırakmadan kartı USB ile laptopa takın. İki saniye sonra bırakın.
3. Dosya Gezgini'nde yeni bir sürücü açılır: Pico WH'de **RPI-RP2**, Pico 2 W'de **RP2350**.
4. `dist` klasöründen **o kartın** dosyasını bu sürücünün içine sürükleyin.
5. Sürücü birkaç saniyede kendiliğinden kaybolur. Bu normaldir, program çalışmaya başlamıştır.
6. Karta harfini yapıştırın ve sıradaki karta geçin.

Hotspot açıksa kartın üstündeki küçük ışık kısa süre içinde yanar: **ışık yanıyorsa kart ağda demektir.**
Yanlış dosya sürüklerseniz kart bozulmaz; baştan başlayıp doğrusunu yükleyin.

## 3. İlk deneme: A ve B

1. A'yı ve B'yi aynı laptopa takın, ışıklarının yanmasını bekleyin.
2. Proje klasöründe terminal açıp şunu yazın:
   ```
   python tools/seri_kayit.py --cikti olcumler/deneme.csv
   ```
3. Program kartları kendisi bulur ve `A = COM5`, `B = COM6` gibi iki satır yazar. Sonra şunu yazın:
   ```
   B iste A ping 1000 10
   ```
4. On satır görmelisiniz (süreler farklı olur):
   ```
   [B] /mesh/A/ping/0 geldi: 15 ms, 1 atlama
   ```
5. Çıkmak için `cikis` yazın.

| Görünen | Ne yapmalı |
|---|---|
| `Takılı Pico bulunamadı` | Kablo yalnızca şarj kablosu olabilir, başka kablo deneyin. Program yüklü mü bakın (2. bölüm). |
| `baglanamadi: hotspot acik mi...` | Hotspot'un adını, şifresini, 2,4 GHz ayarını kontrol edin. Kart kendisi yeniden dener. |
| Kartlar bağlı ama her satırda `GELMEDİ` | Telefon çok noktaya yayını iletmiyordur. İki karta da `dist/yayin` klasöründeki dosyaları yükleyin. |
| `iki kart da B olduğunu söylüyor` | Birine yanlış dosya yüklenmiştir; 2. bölümü o kart için yineleyin. |

## 4. Dört kart birlikte

B, C ve D laptopa, A powerbank'e takılı ve ışıkları yanıyorken `python tools/seri_kayit.py` ile başlayıp
`D iste A ping 1000 10` yazın. Satırlarda iki atlama ve verinin hangi ara düğümden geldiği yazmalı:

```
[D] /mesh/A/ping/0 geldi: 62 ms, 2 atlama, B üzerinden
```

Sonra `D iste A temp 1000` ile sıcaklık gelir. Veri B üzerinden geliyorsa `B dugum kapat` yazın (B'nin ışığı söner):
birkaç `GELMEDİ` satırından sonra veri C üzerinden gelmeye devam etmelidir. Veri C üzerinden geliyorsa C'yi kapatın.
Demoda o kartın kablosunu çekmek de aynı işi görür.

Laptopa takılı olmayan karta da komut yazılabilir (`A durum`): komut kablosuz gider.

## 5. Ölçümler

Kartlar yukarıdaki gibi takılıyken:

```
python tools/deney.py
python tools/deney.py uzun
```

İlk komut bütün deneyleri sırayla yapar (yaklaşık 15 dakika), ikincisi 10 dakikalık kesintisiz çalışmadır. Bu
sırada kartlara dokunmayın, laptopun kapağını kapatmayın, telefonu kartların yakınında tutun ve hotspot'a başka
cihaz bağlamayın. Tek bir deneyi yinelemek için adını yazın: `python tools/deney.py rtt`.

| Deney | Ne ölçülüyor? |
|---|---|
| `rtt` | 1 atlama (B, A'dan ister) ve 2 atlama (D, A'dan ister) gidiş-dönüş süresi |
| `hat` | 3 atlama: komşu listeleri değiştirilip kartlar A-B-C-D diye dizilir |
| `cs_kapali`, `cs_ara`, `cs_acik` | Aynı 10 ad yinelenir: önbellek hiçbir kartta yok / yalnız ara düğümlerde / hepsinde |
| `taskin`, `ogrenme` | Aynı istekler iki stratejiyle; ağdaki toplam iletim sayısı karşılaştırılır |
| `ariza` | D'nin kullandığı ara düğüm 10 kez kapatılır, verinin öbür yoldan gelme süresi ölçülür |
| `ariza_500`, `ariza_2000` | Aynı arıza, Interest'in ömrü 0,5 sn ve 2 sn iken |
| `aralik` | İstekler 0,1 saniyeden 1 saniyeye kadar seyrekleşince gecikme nasıl değişiyor? |
| `uzun` | 10 dakika boyunca saniyede bir istek |

Her deneyden önce kartlar `sifirla` komutuyla açılıştaki hâline döner, kabloları çıkarıp takmak gerekmez.
Kayıtlar `olcumler/<deney>.csv` olur; aynı deney yinelenirse eskisi silinmez, `rtt_2.csv` diye numara eklenir.
`DENEY DURDU: A kartı ... yanıt vermiyor` yazarsa A'nın ışığına ve hotspot'a bakın, komutu yeniden çalıştırın.

Analiz ve grafikler:

```
python tools/ozet.py
python tools/analiz.py olcumler/rtt.csv --grafik grafikler/rtt
python tools/analiz.py --karsilastir olcumler/taskin.csv olcumler/ogrenme.csv
```

`ozet.py` bütün kayıtlardan raporun tablolarını üretir: `olcumler/ozet/SONUCLAR.md`. Deneyleri yineledikten sonra
çalıştırın. Aynı ada numara eklenmiş kayıtlar (`rtt_2.csv`) özete girmez; yeni ölçüm kullanılacaksa eskisini
başka bir klasöre taşıyın.

## 6. Demo

1. B, C ve D'yi laptopa, A'yı powerbank'e takın. Telefonun hotspot'u daha kapalı olsun.
2. Proje klasöründeki `demo_baslat.bat` dosyasına çift tıklayın. Tarayıcıda ağın çizimi açılır; F11 tam ekran yapar.
   Kartlar turuncudur ve "ağa bağlanıyor" yazar.
3. Hotspot'u açın. Yarım dakika içinde kartların ışığı yanar, ekranda yeşil olurlar ve sıcaklık akmaya başlar.
4. Yeşil ve kalın çizgi, verinin şu an geçtiği yoldur. O yoldaki ara kartın (B ya da C) USB kablosunu çekin. Kart
   kırmızı olur, 2-4 saniye sonra yol öbür karta geçer ve "saniyede toparlandı" yazar.
5. Kabloyu geri takın ve kart yeniden yeşil olana kadar bekleyin. İki ara kart aynı anda kapalıysa veri gelmez.

Kablo çekmeden göstermek için ekrandaki B'nin ya da C'nin üstüne tıklayın: kart susar, bir daha tıklayınca açılır.
Program arka planda çalışır; sayfa kapatıldıktan yarım dakika sonra kendiliğinden kapanır.
