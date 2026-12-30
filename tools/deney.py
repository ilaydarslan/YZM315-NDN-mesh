#!/usr/bin/env python3
"""deney.py - Ödevin 7. bölümündeki ölçümleri tek bilgisayardan sırayla yapar.

  python tools/deney.py                   uzun dışındaki bütün deneyler (yaklaşık 15 dakika)
  python tools/deney.py rtt ariza         yalnızca seçilenler
  python tools/deney.py uzun              10 dakikalık kesintisiz çalışma
  python tools/deney.py --adet 20         kısa deneme (her deneyde 200 yerine 20 istek)

B, C ve D bu bilgisayara takılı olmalıdır. A başka bir USB güç kaynağında (powerbank, ikinci bilgisayar)
durabilir: kablosuz yönetilir, sayaçları her deneyin başında ve sonunda okunur.

Her deney aynı adımları izler: kartları açılış hâline döndür ("sifirla") -> ayarları ver -> sayaçları oku
-> istekleri gönder -> sayaçları yeniden oku. Komutların yanıtı beklenir, gelmezse komut yinelenir.
Kayıtlar olcumler/<deney>.csv dosyalarına yazılır; eski bir kaydın üzerine yazılmaz.
"""
import argparse
import datetime
import pathlib
import re
import statistics
import sys
import threading
import time

import analiz
import seri_kayit as sk

HEPSI = "hepsi"

# deney: (açıklama, ayarlar, istekler). Ayar vermeyen deney açılış ayarlarıyla yapılır:
# öğrenme stratejisi, önbellek (CS) açık, komşular A-B, A-C, B-D, C-D.
DENEYLER = {
    "rtt": ("1 ve 2 atlamada gidiş-dönüş süresi",
            [(HEPSI, "cs kapat")],
            ["B iste A ping 200 {n}", "D iste A ping 200 {n}"]),
    "hat": ("3 atlama: kartlar A-B-C-D diye tek hatta dizilir",
            [(HEPSI, "cs kapat"), ("A", "komsu B"), ("B", "komsu AC"), ("C", "komsu BD"), ("D", "komsu C")],
            ["D iste A ping 200 {n}"]),
    "cs_kapali": ("aynı 10 ad yinelenir, hiçbir kartta önbellek yok",
                  [(HEPSI, "cs kapat")],
                  ["D iste A temp 200 {n} 10"]),
    "cs_ara": ("aynı 10 ad, önbellek yalnızca ara düğümlerde",
               [("D", "cs kapat")],
               ["D iste A temp 200 {n} 10"]),
    "cs_acik": ("aynı 10 ad, önbellek bütün kartlarda",
                [],
                ["D iste A temp 200 {n} 10"]),
    "taskin": ("taşkın stratejisi: her istek herkese",
               [(HEPSI, "cs kapat"), (HEPSI, "strateji taskin")],
               ["D iste A temp 200 {n}"]),
    "ogrenme": ("öğrenme stratejisi: istek öğrenilen yoldan",
                [(HEPSI, "cs kapat")],
                ["D iste A temp 200 {n}"]),
    "aralik": ("istek aralığının etkisi: ağ sessiz kalınca ilk paket gecikiyor mu?",
               [(HEPSI, "cs kapat")],
               [f"D iste A ping {ms} 100" for ms in (100, 200, 400, 700, 1000)]),
    # Arıza deneylerinde yalnızca Interest'in ömrü (son sayı, ms) değişir: yol, ömür dolunca silinir.
    "ariza": ("D'nin kullandığı ara düğüm kapanır, trafik öbürüne geçer; Interest ömrü 1 sn",
              [], ["D iste A temp 250 0 0 1000"]),
    "ariza_500": ("aynı arıza, Interest ömrü 0,5 sn", [], ["D iste A temp 250 0 0 500"]),
    "ariza_2000": ("aynı arıza, Interest ömrü 2 sn", [], ["D iste A temp 250 0 0 2000"]),
    "uzun": ("10 dakika kesintisiz çalışma", [], ["D iste A temp 1000 600"]),
}

# Komut -> kartın verdiği yanıt (kayıttaki satırda aranır). {d}: düğümün harfi, {0}: komuttaki parantezli kısım
YANITLAR = [
    (r"sifirla", r"^# \d+ {d} dugum={d} "),
    (r"durum", r"^\d+,\d+,{d},STATS,"),
    (r"cs ac", r"^# \d+ {d} cs acik"),
    (r"cs kapat", r"^# \d+ {d} cs kapali"),
    (r"strateji (\w+)", r"^# \d+ {d} strateji={0}$"),
    (r"komsu (\w+)", r"^# \d+ {d} komsular={0}$"),
    (r"dugum kapat", r",{d},NODE,.*,kapandi$"),
    (r"dugum ac", r",{d},NODE,.*,acildi$"),
    (r"dur", r"^# \d+ {d} tuketici durdu"),
    (r"iste .*", r"^# \d+ {d} tuketici basladi"),
]


class DeneyHatasi(Exception):
    pass


class IzlenenKayit(sk.Kayit):
    """Kayıt dosyası + "şu satır gelene kadar bekle". Her deney için yeni bir dosyaya geçer."""

    def __init__(self, yol):
        self.satirlar = []
        self.yeni_satir = threading.Condition()
        super().__init__(yol)

    def yaz(self, satir):
        super().yaz(satir)
        with self.yeni_satir:
            self.satirlar.append(satir)
            self.yeni_satir.notify_all()

    def yeni_dosya(self, yol):
        with self.kilit:
            self.dosya.close()
            self.dosya = open(yol, "w", encoding="utf-8", newline="")
            self.t0 = time.monotonic()
        with self.yeni_satir:
            self.satirlar.clear()
        self.yaz(sk.HEADER)
        self.yaz(f"# kayit basladi: {datetime.datetime.now():%Y-%m-%d %H:%M:%S}")

    def bekle(self, desen, sure, ilk=0, adet=1):
        """ilk. satırdan sonra desene uyan 'adet' satır gelirse True, süre dolarsa False."""
        son = time.monotonic() + sure
        with self.yeni_satir:
            while True:
                sayi, ilk = sum(1 for s in self.satirlar[ilk:] if re.search(desen, s)), len(self.satirlar)
                adet -= sayi
                if adet <= 0:
                    return True
                kalan = son - time.monotonic()
                if kalan <= 0:
                    return False
                self.yeni_satir.wait(kalan)

    def son_eslesme(self, desen):
        with self.yeni_satir:
            return next((m for m in (re.search(desen, s) for s in reversed(self.satirlar)) if m), None)


class Laboratuvar:
    def __init__(self, kartlar, kayit, klasor, ara, adet):
        self.kartlar, self.kayit, self.klasor, self.ara, self.adet = kartlar, kayit, klasor, ara, adet
        self.yarim = None  # süren deneyin dosyası

    def komut(self, dugum, komut, deneme=5):
        """Komutu yollar ve kartın yanıtını bekler. Kablosuz giden komut kaybolabilir; o zaman yinelenir."""
        parca, yanit = next((m.groups(), y) for k, y in YANITLAR if (m := re.fullmatch(k, komut)))
        for d in sk.DUGUMLER if dugum == HEPSI else dugum:
            desen = yanit.format(*parca, d=d)
            for _ in range(deneme):
                ilk = len(self.kayit.satirlar)
                sk.komut_yolla(d, komut, self.kartlar, self.kayit)
                if self.kayit.bekle(desen, 1.0, ilk):
                    break
            else:
                raise DeneyHatasi(f"{d} kartı '{komut}' komutuna yanıt vermiyor. Işığı yanıyor mu, hotspot açık mı?")

    def hazirla(self, ayarlar):
        self.komut("D", "dur")
        self.komut(HEPSI, "sifirla")
        self.komut("D", "dur")  # sifirla, D'nin açılıştaki kendiliğinden isteklerini de başlatır
        for dugum, komut in ayarlar:
            self.komut(dugum, komut)
        time.sleep(2.5)  # yolda kalan eski istek varsa süresi (2 sn) dolsun

    def iste(self, satir):
        dugum, komut = satir.split(maxsplit=1)
        periyot, adet = (int(x) for x in komut.split()[3:5])
        ilk = len(self.kayit.satirlar)
        self.komut(dugum, komut)
        if not self.kayit.bekle(rf",{dugum},APP_DONE,", periyot * adet / 1000 + 10, ilk):
            raise DeneyHatasi(f"{dugum} isteklerini bitiremedi.")

    def ariza(self, istek, tur):
        self.komut(*istek.split(maxsplit=1))
        for n in range(1, tur + 1):
            time.sleep(4)
            yol = self.kayit.son_eslesme(r",D,TX,I,[^,]+,\w+,([BC]),")
            if yol is None:
                raise DeneyHatasi("D henüz bir yol öğrenmedi.")
            ara = yol.group(1)
            self.komut(ara, "dugum kapat")
            ilk = len(self.kayit.satirlar)
            print(f"   {n}. tur: {ara} kapandı", flush=True)
            if not self.kayit.bekle(r",D,APP_RX,", 20, ilk, adet=8):
                raise DeneyHatasi(f"{ara} kapandıktan sonra veri geri gelmedi.")
            self.komut(ara, "dugum ac")
        self.komut("D", "dur")
        time.sleep(2.5)  # bekleyen son isteklerin ömrü dolsun

    def yap(self, ad):
        aciklama, ayarlar, istekler = DENEYLER[ad]
        yol = sk.bos_ad(self.klasor / f"{ad}.csv")
        print(f"\n== {ad}: {aciklama}", flush=True)
        self.hazirla(ayarlar)
        self.kayit.yeni_dosya(yol)  # hazırlık trafiği ölçümün kaydına girmez
        self.yarim = yol
        self.kayit.yaz(f"# deney: {ad} ({aciklama})")
        self.kayit.yaz("# ayarlar: " + ("; ".join(f"{d} {k}" for d, k in ayarlar) or "açılış ayarları"))
        self.komut(HEPSI, "durum")
        for satir in istekler:
            satir = satir.format(n=self.adet)
            print(f"   {satir}", flush=True)
            if ad.startswith("ariza"):
                self.ariza(satir, tur=max(2, self.adet // 20))
            else:
                self.iste(satir)
        self.komut(HEPSI, "durum")
        time.sleep(0.3)
        self.kayit.yeni_dosya(self.ara)  # sonraki deneyin hazırlığı bu kayda karışmasın
        self.yarim = None
        ozetle(yol)


def ozetle(yol):
    kayit = analiz.load(str(yol))
    s = analiz.summarize(kayit)
    for (dugum, atlama), sureler in sorted(analiz.rtt_table(kayit).items(), key=str):
        print(f"   {dugum}, {atlama} atlama: {len(sureler)} yanıt, ortanca {statistics.median(sureler):.0f} ms")
    for dugum, t in s["tuketiciler"].items():
        print(f"   {dugum}: {t['alinan']}/{t['gonderilen']} istek karşılandı")
    print(f"   toplam iletim {s['iletim_toplam']} {s['iletim_dugum']}, önbellek isabeti {s['cs_isabet']}")
    sureler = [t["ilk_yeni_data_ms"] for t in s["toparlanma"] if t["ilk_yeni_data_ms"] is not None]
    if sureler:
        print(f"   toparlanma: {len(sureler)} arıza, ortanca {statistics.median(sureler):.0f} ms, "
              f"en uzun {max(sureler)} ms")
    print(f"   -> {yol}", flush=True)


def main():
    for akis in (sys.stdout, sys.stderr):
        akis.reconfigure(encoding="utf-8")  # yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("deneyler", nargs="*", metavar="DENEY", help=" ".join(DENEYLER) + " (boşsa uzun dışında hepsi)")
    ap.add_argument("--adet", type=int, default=200, help="her deneyde istek sayısı (varsayılan 200)")
    ap.add_argument("--klasor", default="olcumler", help="kayıtların yazılacağı klasör")
    a = ap.parse_args()
    secilen = a.deneyler or [d for d in DENEYLER if d != "uzun"]
    for d in secilen:
        if d not in DENEYLER:
            sys.exit(f"Bilinmeyen deney: {d}. Olanlar: {' '.join(DENEYLER)}")

    portlar = [p.device for p in sk.list_ports.comports() if p.vid == sk.RASPBERRY_PI]
    kartlar = sk.kartlari_ac(portlar)
    if not kartlar:
        sys.exit("Takılı kart bulunamadı.")
    klasor = pathlib.Path(a.klasor)
    klasor.mkdir(parents=True, exist_ok=True)
    ara = klasor / "_ara.tmp"  # deneyler arasındaki trafik; sonunda silinir
    kayit, dur = IzlenenKayit(ara), threading.Event()
    lab = Laboratuvar(kartlar, kayit, klasor, ara, a.adet)
    for k in kartlar:  # son değişken: tek tek paketler ekrana yazılmasın, yalnızca dosyaya
        threading.Thread(target=sk.oku, args=(k, kayit, dur, lambda *_: None), daemon=True).start()
    try:
        sk.kartlari_tani(kartlar)
        takili = {k.dugum for k in kartlar}
        eksik = [d for d in "BCD" if d not in takili]
        if eksik:
            sys.exit(f"{', '.join(eksik)} bu bilgisayara takılı değil. Paket kaydı için B, C ve D takılı olmalı.")
        lab.komut(HEPSI, "durum")
        print("Dört kart da yanıt veriyor.")
        for ad in secilen:
            lab.yap(ad)
        lab.komut(HEPSI, "sifirla")  # kartlar açılış ayarlarıyla kalsın
        print("\nBitti. Kartlar açılış ayarlarına döndü.")
    except DeneyHatasi as e:
        sys.exit(f"DENEY DURDU: {e}")
    finally:
        dur.set()
        time.sleep(0.3)
        kayit.dosya.close()
        ara.unlink(missing_ok=True)
        if lab.yarim:  # yarıda kalan kayıt tam bir ölçümle karışmasın
            lab.yarim.replace(lab.yarim.with_name(f"{lab.yarim.stem}_yarim.csv"))


if __name__ == "__main__":
    main()
