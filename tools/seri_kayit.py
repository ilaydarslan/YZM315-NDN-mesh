#!/usr/bin/env python3
"""seri_kayit.py - Tüm Pico'ların seri port kayıtlarını TEK bir CSV'de toplar.

Her satırın başına bilgisayarın saatini (pc_ms) ekler. Böylece farklı kartların
olayları aynı zaman ekseninde karşılaştırılabilir (RTT tüketicide ölçülür, ama
"düğüm kapatıldıktan sonra ilk Data" gibi ölçümler ortak saat ister).

Kurulum:   pip install pyserial
Kullanım:  python seri_kayit.py --port A=COM3 --port B=COM4 --port C=COM5 \
                                --port D=COM6 --port E=COM7 --cikti olcum.csv
           (Linux/macOS: --port A=/dev/ttyACM0 ...)

Çalışırken klavyeden komut gönderebilirsiniz:  <düğüm> <komut>
   B dugum kapat        -> B'ye "dugum kapat" gider (arıza benzetimi)
   E iste A ping 200 100 -> E 100 adet ping ister
   hepsi durum           -> tüm düğümlere "durum"
Gönderilen komutlar da CSV'ye "CMD" olayı olarak yazılır. Çıkış: Ctrl+C.
"""
import argparse
import sys
import threading
import time

try:
    import serial  # pyserial
except ImportError:
    sys.exit("pyserial gerekli: pip install pyserial")

HEADER = "pc_ms,t_ms,node,ev,pkt,name,nonce,face,val,info"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", action="append", required=True, help="DUGUM=PORT, ör. A=COM3")
    ap.add_argument("--cikti", default="olcum.csv")
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()

    ports = {}
    for spec in args.port:
        node, _, dev = spec.partition("=")
        ports[node.strip().upper()] = serial.Serial(dev.strip(), args.baud, timeout=0.2)

    t0 = time.monotonic()
    lock = threading.Lock()
    out = open(args.cikti, "w", encoding="utf-8", newline="")
    out.write(HEADER + "\n")
    stop = threading.Event()

    def now_ms():
        return int((time.monotonic() - t0) * 1000)

    def write(line):
        with lock:
            out.write(line + "\n")
            out.flush()

    def reader(node, ser):
        buf = b""
        while not stop.is_set():
            try:
                chunk = ser.read(512)
            except serial.SerialException as e:  # kart çekildi
                write(f"{now_ms()},-,{node},PORT,-,-,00000000,-,0,baglanti_koptu")
                print(f"[{node}] port hatasi: {e}")
                return
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").strip()
                if not line:
                    continue
                if line.startswith("#"):
                    write("# " + str(now_ms()) + " " + line.lstrip("# "))
                    print(line)
                else:
                    write(f"{now_ms()},{line}")

    threads = [threading.Thread(target=reader, args=(n, s), daemon=True) for n, s in ports.items()]
    for t in threads:
        t.start()
    print(f"kayit: {args.cikti}  (komut: '<dugum> <komut>', cikis: Ctrl+C)")
    try:
        for line in sys.stdin:
            parts = line.strip().split(" ", 1)
            if len(parts) != 2:
                continue
            target, command = parts[0].upper(), parts[1]
            targets = list(ports) if target == "HEPSI" else [target]
            for n in targets:
                if n in ports:
                    ports[n].write((command + "\n").encode())
                    write(f"{now_ms()},-,{n},CMD,-,-,00000000,-,0,{command.replace(',', ' ')}")
    except KeyboardInterrupt:
        pass
    stop.set()
    time.sleep(0.3)
    out.close()


if __name__ == "__main__":
    main()
