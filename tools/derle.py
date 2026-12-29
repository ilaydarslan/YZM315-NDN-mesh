#!/usr/bin/env python3
"""derle.py - Her düğüm için ayrı bir .uf2 dosyası (karta sürüklenen program) üretir.

Gerekenler: arduino-cli ve "rp2040:rp2040" kart paketi (kurulum README'de), wifi_ayarlari.h.

  python tools/derle.py            dört düğüm         -> dist/A_Pico2W.uf2, dist/B_PicoWH.uf2 ...
  python tools/derle.py B D        yalnızca B ve D
  python tools/derle.py --yayin    çok noktaya yayın yerine broadcast -> dist/yayin/...

Bir kart tipi için üretilen dosya öbür tipte çalışmaz. Kartların harfleri değişirse
aşağıdaki KARTLAR tablosunu düzenleyin.
"""
import argparse
import pathlib
import shutil
import subprocess
import sys

PICO_WH = ("PicoWH", "rp2040:rp2040:rpipicow")   # RP2040
PICO_2W = ("Pico2W", "rp2040:rp2040:rpipico2w")  # RP2350
KARTLAR = {"A": PICO_2W, "B": PICO_WH, "C": PICO_WH, "D": PICO_WH}

KOK = pathlib.Path(__file__).resolve().parent.parent
CIZIM = KOK / "firmware" / "ndn_mesh_node"


def arduino_cli():
    adaylar = [shutil.which("arduino-cli"), pathlib.Path.home() / "arduino-cli" / "arduino-cli.exe",
               r"C:\Program Files\Arduino CLI\arduino-cli.exe"]
    for a in adaylar:
        if a and pathlib.Path(a).is_file():
            return str(a)
    sys.exit("arduino-cli bulunamadı. Kurulum adımları README'de (Bölüm 2).")


def derle(cli, dugum, yayin):
    kart, fqbn = KARTLAR[dugum]
    ad = f"{dugum}_{kart}"
    ara = KOK / "build" / (ad + ("_yayin" if yayin else ""))
    # Harf sayı olarak verilir (65 = 'A'); böylece Windows'ta tırnak derdi olmaz.
    bayraklar = f"-DDUGUM={ord(dugum)} -DYAYIN_KULLAN={int(yayin)}"
    print(f"{ad} derleniyor...", flush=True)
    s = subprocess.run([cli, "compile", "--fqbn", fqbn, "--build-path", str(ara), "--warnings", "more",
                        "--build-property", f"compiler.cpp.extra_flags={bayraklar}", str(CIZIM)],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    if s.returncode != 0:
        sys.exit(f"{s.stdout}\n{s.stderr}\n{ad} DERLENEMEDİ.")
    if "ndn_mesh_node" in s.stderr:  # kendi kodumuzdaki uyarılar (kütüphanelerinki değil)
        print(s.stderr)
    hedef = KOK / "dist" / ("yayin" if yayin else "") / f"{ad}.uf2"
    hedef.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ara / "ndn_mesh_node.ino.uf2", hedef)
    for satir in s.stdout.splitlines():
        if satir.startswith(("Sketch uses", "Global variables")):  # flash ve RAM kullanımı
            print("  " + satir)
    print(f"  -> {hedef.relative_to(KOK)}", flush=True)


def main():
    for akis in (sys.stdout, sys.stderr):
        akis.reconfigure(encoding="utf-8")  # yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dugumler", nargs="*", metavar="DUGUM", help="A B C D (boşsa hepsi)")
    ap.add_argument("--yayin", action="store_true", help="çok noktaya yayın yerine UDP broadcast kullan")
    a = ap.parse_args()
    dugumler = [d.upper() for d in a.dugumler] or list(KARTLAR)
    for d in dugumler:
        if d not in KARTLAR:
            sys.exit(f"Bilinmeyen düğüm: {d}. Olanlar: {' '.join(KARTLAR)}")
    if not (CIZIM / "wifi_ayarlari.h").is_file():
        sys.exit("firmware/ndn_mesh_node/wifi_ayarlari.h yok: wifi_ayarlari.ornek.h dosyasını bu adla "
                 "kopyalayıp Wi-Fi adını ve şifresini yazın.")
    cli = arduino_cli()
    for d in dugumler:
        derle(cli, d, a.yayin)


if __name__ == "__main__":
    main()
