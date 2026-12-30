#!/usr/bin/env python3
"""demo.py - Ağı tarayıcıda canlı gösterir (demo videosu ve sınıfta gösterim için).

  python tools/demo.py        kartları bulur, http://127.0.0.1:8315 sayfasını açar
  demo_baslat.bat             aynısı, çift tıklayarak (pencere açmadan çalışır)

Son sayfa kapatıldıktan yarım dakika sonra program da kapanır.

B, C ve D bu bilgisayara takılı olmalıdır; A herhangi bir USB gücünde durabilir. Ekranda kartların ağa bağlanması,
D'nin istekleri, verinin hangi ara düğümden geçtiği, kapanan kart ve ağın kaç saniyede toparlandığı görünür. Kartlar
program açıkken takılıp çıkarılabilir. B'nin ya da C'nin üstüne tıklamak o kartı susturur ya da yeniden açar.
Bütün olaylar build/demo.csv dosyasına da yazılır.
"""
import argparse
import http.server
import json
import pathlib
import queue
import re
import sys
import threading
import time
import webbrowser

import seri_kayit as sk

WIFI_LI_PICO = {(sk.RASPBERRY_PI, 0xF00A), (sk.RASPBERRY_PI, 0xF00F)}  # Pico W/WH ve Pico 2 W
SAYFA = pathlib.Path(__file__).with_name("demo.html")
SAYFASIZ_SURE = 30  # saniye: açık sayfa kalmayınca program ne kadar bekleyip kapansın


class Ag:
    """Kartların satırlarından ağın o anki durumunu çıkarır, her değişikliği dinleyen sayfalara yollar (Observer)."""

    def __init__(self):
        self.kilit = threading.RLock()
        self.dinleyenler = []  # açık sayfa başına bir kuyruk
        self.sayfasiz = None   # son sayfanın kapandığı an; hiç sayfa açılmadıysa ya da açık sayfa varsa None
        self.kartlar = []      # şu an takılı kartlar
        self.dugumler = {d: "bilinmiyor" for d in sk.DUGUMLER}  # acik, kapali, kablo (çekildi), baglaniyor
        self.yol = None        # D'nin öğrendiği ara düğüm
        self.istenen = self.gelen = 0
        self.getiren = None    # son Data'yı D'ye getiren komşu
        self.ariza = None      # (kapanan ara düğüm, kapandığı an)
        self.son_veri = 0.0    # D'ye son verinin geldiği an

    def dinle(self):
        kuyruk = queue.Queue()
        with self.kilit:
            kuyruk.put({"tur": "durum", "dugumler": dict(self.dugumler), "yol": self.yol, "istenen": self.istenen,
                        "gelen": self.gelen})
            self.dinleyenler.append(kuyruk)
            self.sayfasiz = None
        return kuyruk

    def birak(self, kuyruk):
        with self.kilit:
            self.dinleyenler.remove(kuyruk)
            if not self.dinleyenler:
                self.sayfasiz = time.monotonic()

    def yolla(self, tur, **bilgi):
        for kuyruk in self.dinleyenler:
            kuyruk.put({"tur": tur, "istenen": self.istenen, "gelen": self.gelen, **bilgi})

    def dugum(self, d, durum, ms):
        if self.dugumler.get(d) == durum:
            return
        self.dugumler[d] = durum
        if durum in ("kapali", "kablo") and d == self.yol:
            self.ariza = (d, ms)
        self.yolla("dugum", dugum=d, durum=durum)

    def a_sustu_mu(self, ms):
        """A bu bilgisayara takılı değildir, yalnızca verisinden tanınır: 5 saniye veri gelmezse durumu bilinmez."""
        with self.kilit:
            if self.dugumler["A"] == "acik" and time.monotonic() - self.son_veri > 5:
                self.dugum("A", "bilinmiyor", ms)

    def yol_degisti(self, ara):
        if ara != self.yol:
            self.yol = ara
            self.yolla("yol", ara=ara)

    def isle(self, satir):
        """Kayda yazılan her satır buradan geçer: "# ms D metin" ya da "ms,t_ms,D,olay,..."."""
        with self.kilit:
            if satir.startswith("#"):
                if m := re.match(r"# (\d+) ([A-D]) (.*)", satir):
                    self.not_satiri(int(m.group(1)), m.group(2), m.group(3))
                return
            p = satir.split(",")
            if len(p) == 10 and p[0].isdigit():
                self.olay(int(p[0]), *p[2:])

    def not_satiri(self, ms, d, metin):
        if metin.startswith("dugum="):
            self.dugum(d, "acik", ms)
        elif "baglaniyor" in metin:
            self.dugum(d, "baglaniyor", ms)

    def olay(self, ms, d, olay, pkt, ad, nonce, yuz, deger, bilgi):
        if olay == "PORT":
            self.dugum(d, "kablo", ms)
        elif olay == "NODE":
            self.dugum(d, "kapali" if bilgi == "kapandi" else "acik", ms)
        elif olay in ("STATS", "RX", "TX") and self.dugumler.get(d) not in ("acik", "kapali"):
            self.dugum(d, "acik", ms)
        if d != "D":
            return
        if olay == "APP_TX":
            self.istenen += 1
        elif olay == "TX" and pkt == "I":
            self.yolla("istek", ara=yuz)  # B, C ya da * (ikisine birden)
        elif olay == "SAT":
            self.getiren = yuz
        elif olay == "APP_RX":
            self.veri_geldi(ms, ad, deger, bilgi)
        elif olay == "APP_TO":
            self.yolla("gelmedi", ad=ad)
        elif olay == "FIB_DEL":
            self.yol_degisti(None)
        elif olay == "FIB_ADD" and bilgi == "ogrenildi":
            self.yol_degisti(yuz)

    def veri_geldi(self, ms, ad, deger, bilgi):
        self.gelen += 1
        self.son_veri = time.monotonic()
        ara, self.getiren = self.getiren, None  # None: D'nin kendi önbelleğinden
        if ara:
            self.dugum("A", "acik", ms)
        if self.ariza and ara and ara != self.ariza[0]:
            self.yolla("toparlandi", kapanan=self.ariza[0], ara=ara, saniye=(ms - self.ariza[1]) / 1000)
            self.ariza = None
        t, h = re.search(r"t=(-?[\d.]+)", bilgi), re.search(r"h=(\d+)", bilgi)
        self.yolla("veri", ad=ad, ms=int(deger), ara=ara, sicaklik=float(t.group(1)) if t else None,
                   atlama=int(h.group(1)) if h else None)


class CanliKayit(sk.Kayit):
    """CSV'ye yazılan her satırı ağ durumuna da iletir."""

    def __init__(self, yol, ag):
        self.ag = ag
        super().__init__(yol)

    def yaz(self, satir):
        super().yaz(satir)
        self.ag.isle(satir)


def kartlari_izle(ag, kayit, dur):
    """Takılan her kartı okumaya başlar, çekileni bırakır; yeniden takılırsa yeniden tanır."""
    acik = {}    # port -> (kart, okuyan iş parçacığı)
    harfler = {}  # port -> çekilen kartın harfi; aynı kart aynı porta geri gelir
    while not dur.is_set():
        for port, (kart, okuyan) in list(acik.items()):
            if not okuyan.is_alive():
                kart.seri.close()
                harfler[port] = kart.dugum
                del acik[port]
        for p in sk.list_ports.comports():
            if p.device in acik or (p.vid, p.pid) not in WIFI_LI_PICO:
                continue
            try:
                kart = sk.Kart(p.device)
                kart.gonder("sifirla")  # önceki denemeden kalan bir ayar (susturulmuş kart gibi) kalmasın
            except (sk.serial.SerialException, OSError):
                continue  # kart daha hazır değil, yarım saniye sonra yeniden denenir
            if harfler.get(p.device):
                with ag.kilit:
                    ag.dugum(harfler[p.device], "baglaniyor", kayit.ms())
            okuyan = threading.Thread(target=sk.oku, args=(kart, kayit, dur, lambda *_: None), daemon=True)
            okuyan.start()
            acik[p.device] = (kart, okuyan)
        ag.kartlar = [kart for kart, _ in acik.values()]
        ag.a_sustu_mu(kayit.ms())
        dur.wait(0.5)


class Sunucu(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = False  # Windows'ta True ise ikinci bir kopya aynı porta bağlanabilir


def sayfa_kapaninca_dur(ag, sunucu, dur):
    while not dur.wait(1):
        with ag.kilit:
            bitti = ag.sayfasiz is not None and time.monotonic() - ag.sayfasiz > SAYFASIZ_SURE
        if bitti:
            sunucu.shutdown()
            return


class Istek(http.server.BaseHTTPRequestHandler):
    ag = kayit = None  # main() doldurur

    def do_GET(self):
        if self.path == "/":
            govde = SAYFA.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(govde)))
            self.end_headers()
            self.wfile.write(govde)
        elif self.path == "/olaylar":
            self.olaylari_akit()
        else:
            self.send_error(404)

    def olaylari_akit(self):
        """Sunucudan gelen olaylar (Server-Sent Events): bağlantı açık kalır, her olay bir satır JSON."""
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        kuyruk = self.ag.dinle()
        try:
            while True:
                try:
                    satir = "data: " + json.dumps(kuyruk.get(timeout=5), ensure_ascii=False)
                except queue.Empty:
                    satir = ": bekle"  # sayfa kapandıysa bu yazma hata verir ve döngü biter
                self.wfile.write((satir + "\n\n").encode())
                self.wfile.flush()
        except OSError:
            pass
        finally:
            self.ag.birak(kuyruk)

    def do_POST(self):
        """/dugum/B: B açıksa susturur, kapalıysa açar."""
        m = re.fullmatch(r"/dugum/([BC])", self.path)
        if not m:
            self.send_error(404)
            return
        komut = "dugum ac" if self.ag.dugumler[m.group(1)] == "kapali" else "dugum kapat"
        sk.komut_yolla(m.group(1), komut, self.ag.kartlar, self.kayit)
        self.send_response(204)
        self.end_headers()

    def log_message(self, *_):
        pass


def main():
    for akis in (sys.stdout, sys.stderr):
        if akis:  # pythonw ile penceresiz çalışırken ekran yoktur
            akis.reconfigure(encoding="utf-8")  # yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8315)
    ap.add_argument("--cikti", default="build/demo.csv", help="kayıt dosyası (varsa üzerine yazılmaz)")
    ap.add_argument("--sayfa-acma", action="store_true", help="tarayıcıyı kendiliğinden açma")
    a = ap.parse_args()

    adres = f"http://127.0.0.1:{a.port}"
    try:
        sunucu = Sunucu(("127.0.0.1", a.port), Istek)
    except OSError:
        print(f"Canlı ekran zaten açık: {adres}")
        if not a.sayfa_acma:
            webbrowser.open(adres)
        return
    Istek.ag = Ag()
    Istek.kayit = CanliKayit(sk.bos_ad(a.cikti), Istek.ag)
    dur = threading.Event()
    threading.Thread(target=kartlari_izle, args=(Istek.ag, Istek.kayit, dur), daemon=True).start()
    threading.Thread(target=sayfa_kapaninca_dur, args=(Istek.ag, sunucu, dur), daemon=True).start()
    print(f"Canlı ağ ekranı: {adres}   (tam ekran: F11, çıkış: sayfayı kapatın ya da Ctrl+C)", flush=True)
    if not a.sayfa_acma:
        webbrowser.open(adres)
    try:
        sunucu.serve_forever()
    except KeyboardInterrupt:
        pass
    dur.set()
    print("Kapandı.")


if __name__ == "__main__":
    main()
