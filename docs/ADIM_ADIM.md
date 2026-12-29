# Adım adım: yükleme, ilk deneme, ölçümler

Bu sayfa için kod bilmek gerekmez. Kartların arasında kablo yoktur; her kart yalnızca USB ile bir
laptopa takılır ve telefonun Wi-Fi'ı üzerinden konuşur.

![Kurulum şeması](kurulum_semasi.svg)

| Etiket | Kart | Yüklenecek dosya | Görevi | Ölçümde |
|---|---|---|---|---|
| **A** | Pico 2 W | `dist/A_Pico2W.uf2` | Üretici: sıcaklığını verir | 2. laptop |
| **B** | Pico WH | `dist/B_PicoWH.uf2` | Ara düğüm; arıza deneyinde kapatılan | 1. laptop |
| **C** | Pico WH | `dist/C_PicoWH.uf2` | Ara düğüm, yedek yol | 2. laptop |
| **D** | Pico WH | `dist/D_PicoWH.uf2` | Tüketici: A'nın verisini ister | 1. laptop |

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

Dört kart da açıkken D'nin takılı olduğu laptopta `D iste A ping 1000 10` yazın. Satırların sonunda
**2 atlama** yazmalı. Sonra `D iste A temp 1000` ile sıcaklık gelir; `B dugum kapat` yazınca (B'nin ışığı
söner) birkaç `GELMEDİ` satırından sonra veri C üzerinden gelmeye devam etmelidir. Demoda B'nin kablosunu
çekmek de aynı işi görür. Hiç `GELMEDİ` çıkmazsa D zaten C yolunu kullanıyordur; `C dugum kapat` deneyin.

## 5. Ölçümler (iki laptop)

2. laptopa Python kurun, `python -m pip install pyserial` yazın ve `tools/seri_kayit.py` dosyasını kopyalayın.
Neden D ve B aynı laptopta? Toparlanma süresi B'nin kapandığı an ile D'ye veri geldiği an arasıdır ve iki
laptopun saati farklıdır.

**Her deneyden önce:** dört kartın kablosunu çıkarıp yeniden takın (bütün ayarlar sıfırlanır) ve ışıkları
bekleyin. Kaydı önce 2. laptop başlatır, en son o bitirir:

```
2. laptop:  python tools/seri_kayit.py --cikti olcumler/rtt_AC.csv
1. laptop:  python tools/seri_kayit.py --cikti olcumler/rtt_BD.csv
```

Sonra tablodaki komutları sırayla yazın. `istekler bitti` yazısını görmeden sıradakine geçmeyin.

| Deney (dosya adı) | 2. laptop (A ve C) | 1. laptop (B ve D) |
|---|---|---|
| `rtt`: 1 ve 2 atlama | `hepsi cs kapat` | `D dur`<br>`hepsi cs kapat`<br>`B iste A ping 200 100`<br>`D iste A ping 200 100` |
| `hat`: 3 atlama (A-B-C-D hattı) | `hepsi cs kapat`<br>`A komsu B`<br>`C komsu BD`<br>`hepsi dugum kapat`<br>`hepsi dugum ac` | `D dur`<br>`hepsi cs kapat`<br>`B komsu AC`<br>`D komsu C`<br>`hepsi dugum kapat`<br>`hepsi dugum ac`<br>`D iste A ping 200 100` |
| `cs_kapali`: önbellek yok | `hepsi cs kapat` | `D dur`<br>`hepsi cs kapat`<br>`D iste A temp 200 100 10` |
| `cs_ara`: yalnız ara düğümlerde | | `D dur`<br>`D cs kapat`<br>`D iste A temp 200 100 10` |
| `cs_acik`: hepsinde | | `D dur`<br>`D iste A temp 200 100 10` |
| `taskin` | `hepsi cs kapat`<br>`hepsi strateji taskin` | `D dur`<br>`hepsi cs kapat`<br>`hepsi strateji taskin`<br>`D iste A temp 200 100` |
| `ogrenme` | `hepsi cs kapat` | `D dur`<br>`hepsi cs kapat`<br>`D iste A temp 200 100` |
| `ariza`: toparlanma | aşağıdaki tur | `D iste A temp 250 0 0 1000`, sonra aşağıdaki tur |
| `uzun`: 10 dakika | | `D iste A temp 1000 600` |

**`ariza` deneyinde bir tur** (beş kez yineleyin):

1. 2. laptop: `C dugum kapat`, üç saniye bekleyin, `C dugum ac`. Böylece D'nin yolu B olur.
2. 1. laptop: `B dugum kapat`. Birkaç `GELMEDİ` satırından sonra veri yeniden akmalı.
3. Beş saniye sonra 1. laptop: `B dugum ac`.

Bütün CSV dosyalarını 1. laptopun `olcumler` klasöründe toplayın. Analiz:

```
python tools/analiz.py olcumler/rtt_BD.csv+olcumler/rtt_AC.csv --grafik grafikler/rtt
python tools/analiz.py --karsilastir olcumler/taskin_BD.csv+olcumler/taskin_AC.csv olcumler/ogrenme_BD.csv+olcumler/ogrenme_AC.csv
```
