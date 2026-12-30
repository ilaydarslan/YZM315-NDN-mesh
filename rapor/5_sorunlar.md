# 5. Karşılaşılan sorunlar

Kod bilgisayardaki simülatörde çalışıyordu; aşağıdaki sorunların çoğu ancak gerçek kartlarda ortaya çıktı.

**Paketlerin üçte biri kayboluyordu.** Kart ağa yeni bağlandığında ilk onlarca paketin çoğu yerine ulaşmıyordu, bir
süre sonra sorun kendiliğinden geçiyordu. İlk tahminimiz zayıf sinyaldi ve yanlış çıktı. Wi-Fi çipinin kendi
sayaçlarını okuyunca nedeni bulduk: çip ağa her girişte en yüksek hızdan (65-72 Mbps) başlıyor, telefon bu paketleri
alamıyor, çip de uygun hıza ancak yavaş yavaş iniyordu. 102 paketin 36'sı kaybolmuş, 243 kez yeniden gönderilmişti.
Gönderim hızını 11 Mbps'e sabitledik; aynı denemede kayıp 0, yeniden gönderme 3 oldu. Paketlerimiz küçük olduğu için
düşük hız gecikmeyi artırmadı.

**Kart hotspot'u beklemiyordu.** Kütüphane ağı yaklaşık 15 saniye arayıp vazgeçiyor. Telefonun erişim noktası karttan
sonra açılırsa kart hiç bağlanmıyordu. Artık bağlanana kadar yeniden deniyor.

**Bağlantının koptuğu anlaşılmıyordu.** `WiFi.status()` yalnızca kartın bir IP adresi olup olmadığına bakıyor. Hotspot
kapandığında adres silinmediği için kart kendini bağlı sanıyordu. Durumu doğrudan Wi-Fi çipine sorarak çözdük.

**Çok noktaya yayın süzgeci.** Çip, kendisine bildirilmeyen çok noktaya yayın adreslerini süzebiliyor ve kütüphane NDN
adresini bildirmiyor. NDN grubunun MAC adresini (01:00:5E:00:17:AA) süzgece kendimiz ekledik.

**İmza türü denetimi.** Data paketinin her bitini tek tek bozan bir test yazınca bir açık bulduk: yalnızca imza türü
baytı bozulursa imza hiç denetlenmiyor, paket geçerli sayılıyordu. Artık DigestSha256 dışındaki türler reddediliyor.

**USB girişi yetmedi.** Bilgisayarda üç USB girişi vardı, dördüncü kart takılamadı. A'yı taşınabilir şarj cihazına bağlayıp
kablosuz yönettik: `uzak A <komut>` bir komutu başka bir kart üzerinden A'ya iletir. A'nın iletim sayısını her deneyin
başında ve sonunda okuduğu sayaçlardan hesapladık. Bu komutlar NDN trafiğine ve sayaçlara karışmaz.

**Bilinen sınırlar.** Erişim noktasının dağıttığı çok noktaya yayın paketleri Wi-Fi katmanında onaylanmaz ve yeniden
gönderilmez; tüketici de kaybolan paketi yeniden istemez. Bu yüzden karşılanma oranı sinyal zayıfladıkça düşer.
`uzak` komutu şifresizdir, yalnızca deney içindir.
