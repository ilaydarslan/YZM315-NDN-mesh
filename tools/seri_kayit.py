#!/usr/bin/env python3
"""seri_kayit.py - Bu bilgisayara takılı kartların kayıtlarını TEK bir CSV'de toplar.

Kurulum:   python -m pip install pyserial
Kullanım:  python tools/seri_kayit.py --cikti rtt_BD.csv    kartları ve harflerini kendisi bulur
           python tools/seri_kayit.py --listele             seri portları gösterir
           python tools/seri_kayit.py --port COM5 --port COM7 --cikti x.csv    portları elle seçer

CSV'ye her olay yazılır; ekranda yalnızca önemli olanlar görünür (gelen Data, zaman aşımı,
yol değişimi, düğüm arızası). Her satırın başına bilgisayarın saati (pc_ms) eklenir. Böylece
aynı bilgisayardaki kartların olayları tek bir zaman ekseninde karşılaştırılabilir.

Çalışırken klavyeden komut gönderilir:  <düğüm> <komut>
   B iste A ping 200 100   -> B, A'dan 100 ping ister
   B dugum kapat           -> B arızalanmış gibi susar
   A komsu B               -> A bu bilgisayara takılı değilse komut kablosuz gider
   hepsi durum             -> dört karta da "durum"
Komutlar CSV'ye "CMD" olayı olarak yazılır. Çıkış: "cikis" yazın ya da Ctrl+C.
Takılı olmayan kartın yalnızca komut yanıtları gelir; paket paket kaydı yalnızca takılı kartlardan alınır.
"""
import argparse
import datetime
import pathlib
import re
import sys
import threading
import time

try:
    import serial  # pyserial
    from serial.tools import list_ports
except ImportError:
    sys.exit("pyserial gerekli: python -m pip install pyserial")

HEADER = "pc_ms,t_ms,node,ev,pkt,name,nonce,face,val,info"
RASPBERRY_PI = 0x2E8A  # Pico'ların USB üretici kimliği (Bluetooth vb. portlardan ayırmak için)
HARF = re.compile(r"^(?:# ([A-Z]) |\d+,([A-Z]),)")  # kartın her satırında kendi harfi yazar
DUGUMLER = "ABCD"  # dört kartlı düzen
TURKCE = str.maketrans("ığüşöçİĞÜŞÖÇ", "igusocIGUSOC")  # "düğüm kapat" yazılırsa da çalışsın


def bos_ad(yol):
    """Eski bir ölçümün üzerine yazmamak için: rtt.csv varsa rtt_2.csv, o da varsa rtt_3.csv ..."""
    yol = pathlib.Path(yol)
    yol.parent.mkdir(parents=True, exist_ok=True)
    aday, n = yol, 2
    while aday.exists():
        aday, n = yol.with_name(f"{yol.stem}_{n}{yol.suffix}"), n + 1
    return aday


class Kayit:
    """CSV dosyası ve ortak saat. Her kartın kendi iş parçacığı buraya yazar."""

    def __init__(self, yol):
        self.t0 = time.monotonic()
        self.kilit = threading.Lock()
        self.dosya = open(yol, "w", encoding="utf-8", newline="")
        self.yaz(HEADER)
        self.yaz(f"# kayit basladi: {datetime.datetime.now():%Y-%m-%d %H:%M:%S}")

    def ms(self):
        return int((time.monotonic() - self.t0) * 1000)

    def yaz(self, satir):
        with self.kilit:
            self.dosya.write(satir + "\n")
            self.dosya.flush()


class Kart:
    def __init__(self, port):
        self.port = port
        self.dugum = None  # harfini kartın ilk satırından öğreniriz
        self.seri = serial.Serial(port, 115200, timeout=0.2, write_timeout=2)

    def gonder(self, komut):
        self.seri.write((komut + "\n").encode())


GETIREN = {}  # düğüm -> son Data'yı getiren komşu; ekranda "B üzerinden" yazmak için


def ozet(satir):
    """Önemli bir olayı insan diliyle yazar; önemsizse None döner."""
    p = satir.split(",")
    if len(p) != 9:
        return None
    _, dugum, olay, _, ad, _, yuz, deger, bilgi = p
    if olay == "SAT":
        GETIREN[dugum] = yuz
    if olay == "APP_RX":  # Data ağdan geldiyse hemen öncesinde SAT vardır, yoksa kartın kendi önbelleğindendir
        atlama = re.search(r"h=(\d+)", bilgi)
        sicaklik = re.search(r"t=(-?[\d.]+)", bilgi)
        komsu = GETIREN.pop(dugum, None)
        if komsu is None:
            yol = ", kendi önbelleğinden"
        elif atlama:
            yol = f", {atlama.group(1)} atlama" + (f", {komsu} üzerinden" if atlama.group(1) != "1" else "")
        else:
            yol = ""
        return f"[{dugum}] {ad} geldi: {deger} ms{yol}" + (f", {sicaklik.group(1)} °C" if sicaklik else "")
    if olay == "APP_TO":
        return f"[{dugum}] {ad} GELMEDİ ({deger} ms beklendi)"
    if olay == "APP_DONE":
        return f"[{dugum}] istekler bitti, gelen Data: {deger}"
    if olay == "FIB_ADD" and bilgi == "ogrenildi":
        return f"[{dugum}] yol öğrenildi: {ad} -> {yuz}"
    if olay == "FIB_DEL":
        return f"[{dugum}] yol silindi: {ad} -> {yuz} (yanıt gelmedi)"
    if olay == "NODE":
        return f"[{dugum}] DÜĞÜM {'KAPANDI' if bilgi == 'kapandi' else 'AÇILDI'}"
    return None


def oku(kart, kayit, dur, ekran=print):
    """Bir kartın satırlarını okur (kart başına bir iş parçacığı). ekran: önemli olayları gösteren işlev."""
    tampon = b""
    while not dur.is_set():
        try:
            # Gelen baytları beklemeden al: beklersek zaman damgası gecikir ve toparlanma süresi bozulur.
            tampon += kart.seri.read(kart.seri.in_waiting or 1)
        except (serial.SerialException, OSError):  # kart çekildi
            kayit.yaz(f"{kayit.ms()},-,{kart.dugum or '?'},PORT,-,-,00000000,-,0,baglanti_koptu")
            ekran(f"[{kart.dugum or kart.port}] KARTIN BAĞLANTISI KOPTU ({kart.port})")
            return
        while b"\n" in tampon:
            ham, tampon = tampon.split(b"\n", 1)
            satir = ham.decode("utf-8", "replace").strip()
            if not satir:
                continue
            harf = HARF.match(satir)
            if harf and kart.dugum is None:
                kart.dugum = harf.group(1) or harf.group(2)
            if satir.startswith("#"):
                kayit.yaz(f"# {kayit.ms()} {satir.lstrip('# ')}")
                ekran(satir)
            else:
                kayit.yaz(f"{kayit.ms()},{satir}")
                gosterilecek = ozet(satir)
                if gosterilecek:
                    ekran(gosterilecek)


def portlari_listele():
    for p in list_ports.comports():
        print(f"{p.device:8} {'PICO' if p.vid == RASPBERRY_PI else '    '}  {p.description}")


def kartlari_ac(portlar):
    kartlar = []
    for port in portlar:
        try:
            kartlar.append(Kart(port))
        except serial.SerialException as e:
            print(f"{port} açılamadı (başka bir program kullanıyor olabilir): {e}")
    return kartlar


def kartlari_tani(kartlar, sure=20.0):
    """Kartlara "durum" sorar ve harflerini bekler. Kart Wi-Fi ararken de harfini yazar."""
    for k in kartlar:
        k.gonder("durum")
    son = time.monotonic() + sure
    while time.monotonic() < son and any(k.dugum is None for k in kartlar):
        time.sleep(0.05)
    harfler = [k.dugum for k in kartlar if k.dugum]
    for k in kartlar:
        print(f"  {k.dugum or '?'} = {k.port}" + ("" if k.dugum else "   (yanıt yok: karta program yüklendi mi?)"))
    for h in sorted({h for h in harfler if harfler.count(h) > 1}):
        print(f"UYARI: iki kart da {h} olduğunu söylüyor. Birine yanlış .uf2 yüklenmiş.")


def komut_yolla(dugum, komut, kartlar, kayit):
    """Komutu karta yazar. Kart bu bilgisayarda değilse takılı bir kart onu kablosuz iletir ("uzak A ...")."""
    takili = [k for k in kartlar if k.dugum]
    kart = next((k for k in takili if k.dugum == dugum), None)
    if kart is None and not takili:
        print("Komutu iletecek kart yok.")
        return
    kayit.yaz(f"{kayit.ms()},-,{dugum},CMD,-,-,00000000,-,0,{komut.replace(',', ' ')}")
    try:
        if kart:
            kart.gonder(komut)
        else:
            takili[0].gonder(f"uzak {dugum} {komut}")
    except (serial.SerialException, OSError) as e:
        print(f"[{dugum}] komut gönderilemedi: {e}")


def komut_isle(satir, kartlar, kayit):
    parca = satir.translate(TURKCE).split(maxsplit=1)
    if len(parca) != 2:
        print("Biçim: <düğüm> <komut>   ör. B iste A ping 200 100   |   hepsi durum   |   cikis")
        return
    hedef, komut = parca[0].upper(), parca[1].strip()
    if hedef != "HEPSI" and hedef not in DUGUMLER:
        print(f"Düğüm adı {', '.join(DUGUMLER)} ya da hepsi olmalı.")
        return
    for dugum in DUGUMLER if hedef == "HEPSI" else hedef:
        if not any(k.dugum == dugum for k in kartlar):
            print(f"[{dugum}] bu bilgisayarda değil, komut kablosuz gönderiliyor")
        komut_yolla(dugum, komut, kartlar, kayit)


def main():
    for akis in (sys.stdout, sys.stderr):
        akis.reconfigure(encoding="utf-8")  # yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", action="append", help="yalnızca bu portu kullan (ör. COM5); yinelenebilir")
    ap.add_argument("--cikti", default="olcum.csv", help="yazılacak CSV dosyası (varsa üzerine yazılmaz, numara eklenir)")
    ap.add_argument("--listele", action="store_true", help="seri portları göster ve çık")
    a = ap.parse_args()
    if a.listele:
        portlari_listele()
        return
    portlar = [p.rpartition("=")[2] for p in a.port or []]  # "COM5" ya da eski yazımla "A=COM5"
    portlar = portlar or [p.device for p in list_ports.comports() if p.vid == RASPBERRY_PI]
    if not portlar:
        sys.exit("Takılı Pico bulunamadı. USB kablosu veri kablosu mu, karta program yüklendi mi? "
                 "Portları görmek için: python tools/seri_kayit.py --listele")
    kartlar = kartlari_ac(portlar)
    if not kartlar:
        sys.exit("Hiçbir kart açılamadı.")

    cikti = bos_ad(a.cikti)
    kayit, dur = Kayit(cikti), threading.Event()
    isler = [threading.Thread(target=oku, args=(k, kayit, dur), daemon=True) for k in kartlar]
    for i in isler:
        i.start()
    print("Kartlar tanınıyor...")
    kartlari_tani(kartlar)
    print(f"Kayıt: {cikti}   Komut: <düğüm> <komut>   Çıkış: cikis")
    try:
        for satir in sys.stdin:
            satir = satir.strip()
            if satir.translate(TURKCE).lower() == "cikis":
                break
            if satir:
                komut_isle(satir, kartlar, kayit)
    except KeyboardInterrupt:
        pass
    dur.set()
    for i in isler:
        i.join(timeout=1)
    kayit.dosya.close()
    print(f"Kayıt bitti: {cikti}")


if __name__ == "__main__":
    main()
