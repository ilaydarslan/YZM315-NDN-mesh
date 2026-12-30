#!/usr/bin/env python3
"""analiz.py - Düğüm kayıtlarından Bölüm 7'deki ölçümleri hesaplar.

Girdi: seri_kayit.py'nin ürettiği CSV ya da simülatörün kaydı (ikisi de olur).
Yalnızca Python standart kütüphanesi gerekir; grafik için matplotlib (isteğe bağlı).

  python analiz.py olcum.csv                       # tek kayıt özeti
  python analiz.py olcum.csv --grafik grafikler    # + PNG grafikler
  python analiz.py taskin.csv ogrenme.csv --karsilastir   # deneyleri yan yana koy
  python analiz.py rtt_BD.csv+rtt_AC.csv           # iki laptopun kaydı, tek deney ('+' ile)
  python analiz.py olcum.csv --csv-disa rtt.csv    # RTT ham verisini CSV'ye yaz (teslim için)

Hesaplananlar:
  RTT (atlama sayısına göre ortalama / ortanca / %95), Interest karşılanma oranı,
  toplam iletim sayısı (taşkın-öğrenme karşılaştırması), CS isabetleri,
  toparlanma süresi (düğüm kapatıldıktan sonra ilk başarılı Data), bellek ve tablo doluluğu.
"""
import argparse
import collections
import csv
import os
import re
import statistics
import sys

FIELDS = ["t_ms", "node", "ev", "pkt", "name", "nonce", "face", "val", "info"]


def load(paths):
    """Kaydı okur; her satır bir sözlük. 'time' bilgisayarın saatidir (pc_ms varsa o).

    "rtt_BD.csv+rtt_AC.csv" iki laptopun aynı deneye ait kayıtlarını birleştirir. İletimler ve
    önbellek isabetleri toplanabilir, ama iki laptopun saatleri farklıdır: zaman farkı yalnızca
    'kaynak' değeri aynı olan (aynı laptoptaki) satırlar arasında alınır.
    """
    rows = []
    for kaynak, path in enumerate(paths.split("+")):
        for raw in open(path, encoding="utf-8", errors="replace"):
            line = raw.strip()
            if not line or line.startswith("#") or line.startswith("pc_ms") or line.startswith("t_ms"):
                continue
            parts = next(csv.reader([line]))
            if len(parts) == len(FIELDS) + 1:  # seri_kayit.py: başta pc_ms var
                rec = dict(zip(["pc_ms"] + FIELDS, parts))
                rec["time"] = int(rec["pc_ms"])
            elif len(parts) == len(FIELDS):
                rec = dict(zip(FIELDS, parts))
                rec["time"] = int(rec["t_ms"])
            else:
                continue
            try:
                rec["val"] = int(rec["val"])
            except ValueError:
                rec["val"] = 0
            rec["kaynak"] = kaynak
            rows.append(rec)
    return rows


def label(paths):
    """Tabloda ve grafikte görünen kısa ad: a/rtt_BD.csv+a/rtt_AC.csv için rtt_BD+rtt_AC"""
    return "+".join(os.path.splitext(os.path.basename(p))[0] for p in paths.split("+"))


def pct(values, p):
    s = sorted(values)
    if not s:
        return float("nan")
    k = (len(s) - 1) * p / 100.0
    lo, hi = int(k), min(int(k) + 1, len(s) - 1)
    return s[lo] + (s[hi] - s[lo]) * (k - lo)


def hops_of(info):
    m = re.search(r"h=(\d+)", info or "")
    return int(m.group(1)) if m else None


def rtt_table(rows):
    """(tüketici, atlama) -> RTT listesi"""
    groups = collections.defaultdict(list)
    for r in rows:
        if r["ev"] == "APP_RX":
            groups[(r["node"], hops_of(r["info"]))].append(r["val"])
    return groups


def failures(rows):
    """Düğüm arızaları: [kaynak, kapanma zamanı, düğüm, yeniden açılma zamanı (açılmadıysa sonsuz)]"""
    out, closed = [], {}
    for r in rows:
        key = (r["kaynak"], r["node"])
        if (r["ev"] == "NODE" and r["info"] == "kapandi") or (r["ev"] == "CMD" and "dugum kapat" in r["info"]) or (
            r["ev"] == "PORT" and r["info"] == "baglanti_koptu"
        ):
            if key not in closed:  # komut (CMD) ve kartın yanıtı (NODE) aynı arızadır
                closed[key] = [r["kaynak"], r["time"], r["node"], float("inf")]
                out.append(closed[key])
        elif r["ev"] == "NODE" and r["info"] == "acildi" and key in closed:
            closed.pop(key)[3] = r["time"]
    return out


def recoveries(rows):
    """Her arıza için: kapanmadan sonra tüketiciye ilk Data ne kadar sürede geldi?

    Yalnızca kapanan düğümle aynı laptopta kaydedilen tüketicilere bakar (tek saat). Tüketicinin
    kendisi de kapatıldıysa (topolojiyi sıfırlarken "hepsi dugum kapat") bu bir arıza deneyi değildir.
    """
    out = []
    fails = failures(rows)
    for kaynak, t_fail, node, t_open in fails:
        down = {n for k, t, n, o in fails if k == kaynak and t < t_open and o > t_fail}
        same = [r for r in rows if r["kaynak"] == kaynak and r["time"] < t_open]
        consumers = {r["node"] for r in same if r["ev"] == "APP_RX" and r["time"] < t_fail} - down
        if not consumers:
            continue
        sent_at = {}
        first_any = first_new = None
        timeouts = 0
        used = set()  # kapanmadan önceki 3 saniyede Interest'ler hangi komşulara gitti?
        for r in same:
            if r["ev"] == "TX" and r["pkt"] == "I" and t_fail - 3000 <= r["time"] < t_fail:
                used.add(r["face"])
            if r["node"] not in consumers:
                continue
            if r["ev"] == "APP_TX":
                sent_at[(r["node"], r["name"])] = r["time"]
            elif r["ev"] == "APP_TO" and r["time"] >= t_fail:
                timeouts += 1
            elif r["ev"] == "APP_RX" and r["time"] >= t_fail:
                if first_any is None:
                    first_any = r["time"]
                if first_new is None and sent_at.get((r["node"], r["name"]), -1) >= t_fail:
                    first_new = r["time"]
        out.append({
            "kapatilan": node,
            "kapanma_ms": t_fail,
            "ilk_data_ms": None if first_any is None else first_any - t_fail,
            "ilk_yeni_data_ms": None if first_new is None else first_new - t_fail,
            "ariza_sonrasi_zaman_asimi": timeouts,
            "yol_ustundeydi": node in used or "*" in used,  # "*": taşkın, bütün komşular
        })
    return out


def remote_counts(rows):
    """Bilgisayara takılı olmayan düğümün paket kaydı yoktur, yalnızca "durum" yanıtları vardır.

    Deneyin başındaki ve sonundaki yanıtın sayaç farkı, o düğümün deney boyunca yaptığı iletimi verir.
    """
    logged = {r["node"] for r in rows if r["ev"] in ("TX", "RX", "DROP")}
    replies = collections.defaultdict(list)
    for r in rows:
        if r["ev"] == "STATS" and r["node"] not in logged:
            replies[r["node"]].append({k: int(v) for k, v in re.findall(r"(txI|txD|cs_hit)=(\d+)", r["info"])})
    return {n: {k: max(0, v[-1].get(k, 0) - v[0].get(k, 0)) for k in ("txI", "txD", "cs_hit")}
            for n, v in replies.items()}


def summarize(rows):
    s = {}
    # Yalnızca kayıttaki tüketicilerin istediği adların iletimleri sayılır; öbür laptopun kaydı daha
    # erken başladıysa deneyden önceki trafik toplama karışmasın.
    asked = {(r["node"], r["name"]) for r in rows if r["ev"] == "APP_TX"}
    names = {name for _, name in asked}
    tx = [r for r in rows if r["ev"] == "TX" and (not names or r["name"] in names)]
    remote = remote_counts(rows)
    per_node = collections.Counter(r["node"] for r in tx)
    per_node.update({n: c["txI"] + c["txD"] for n, c in remote.items()})
    s["istek"] = sum(1 for r in rows if r["ev"] == "APP_TX")
    s["iletim_interest"] = sum(1 for r in tx if r["pkt"] == "I") + sum(c["txI"] for c in remote.values())
    s["iletim_data"] = sum(1 for r in tx if r["pkt"] == "D") + sum(c["txD"] for c in remote.values())
    s["iletim_toplam"] = s["iletim_interest"] + s["iletim_data"]
    s["iletim_dugum"] = dict(sorted(per_node.items()))
    s["cs_isabet"] = sum(1 for r in rows if r["ev"] == "CS_HIT") + sum(c["cs_hit"] for c in remote.values())
    s["dusurme"] = dict(collections.Counter(r["info"] for r in rows if r["ev"] == "DROP").most_common())
    cons = collections.defaultdict(lambda: [0, 0, 0])
    for r in rows:
        if r["ev"] in ("APP_TX", "APP_RX", "APP_TO") and (r["node"], r["name"]) in asked:
            cons[r["node"]][("APP_TX", "APP_RX", "APP_TO").index(r["ev"])] += 1
    s["tuketiciler"] = {n: {"gonderilen": v[0], "alinan": v[1], "zaman_asimi": v[2],
                            "karsilanma": (v[1] / v[0]) if v[0] else float("nan")} for n, v in cons.items()}
    rtts = [r["val"] for r in rows if r["ev"] == "APP_RX"]
    s["rtt_ortalama"] = statistics.mean(rtts) if rtts else float("nan")
    mem = {}
    for r in rows:
        if r["ev"] != "STATS":
            continue
        m = mem.setdefault(r["node"], {"bos_bellek_min": None})
        if r["val"] >= 0:
            m["bos_bellek_min"] = r["val"] if m["bos_bellek_min"] is None else min(m["bos_bellek_min"], r["val"])
        for key, used, cap in re.findall(r"(pit|fib|cs)=(\d+)/(\d+)", r["info"]):
            m[key + "_en_cok"] = max(m.get(key + "_en_cok", 0), int(used))
            m[key + "_kapasite"] = int(cap)
        board = re.search(r"kart=([^;]+)", r["info"])
        if board:
            m["kart"] = board.group(1)
        signal = re.search(r"rssi=(-\d+)", r["info"])  # simülatörde 0 yazar, atlanır
        if signal:
            m["sinyal_dbm_en_zayif"] = min(m.get("sinyal_dbm_en_zayif", 0), int(signal.group(1)))
    s["bellek"] = mem
    s["toparlanma"] = recoveries(rows)
    return s


def print_report(path, rows):
    s = summarize(rows)
    print(f"=== {label(path)} ({len(rows)} olay)")
    print("RTT (ms) - tüketici / atlama:   n   ortalama  ortanca   %95   en-az  en-çok")
    for (node, h), v in sorted(rtt_table(rows).items(), key=lambda kv: (kv[0][0], kv[0][1] or 0)):
        print(f"  {node} / {h if h is not None else '?'} atlama      {len(v):4d}  {statistics.mean(v):8.1f}  "
              f"{statistics.median(v):7.1f}  {pct(v, 95):6.1f}  {min(v):5d}  {max(v):6d}")
    for n, c in sorted(s["tuketiciler"].items()):
        print(f"Karşılanma {n}: {c['alinan']}/{c['gonderilen']} = {c['karsilanma']:.3f}  (zaman aşımı {c['zaman_asimi']})")
    print(f"İletim: toplam {s['iletim_toplam']} (Interest {s['iletim_interest']}, Data {s['iletim_data']}), "
          f"istek başına {s['iletim_toplam'] / max(s['istek'], 1):.2f}, düğüm başına {s['iletim_dugum']}")
    print(f"CS isabeti: {s['cs_isabet']}")
    print(f"Düşürmeler: {s['dusurme']}")
    for t in s["toparlanma"]:
        result = ("Data bir daha gelmedi" if t["ilk_yeni_data_ms"] is None else
                  f"ilk Data +{t['ilk_data_ms']} ms, arızadan sonra gönderilen Interest'in ilk Data'sı "
                  f"+{t['ilk_yeni_data_ms']} ms")
        print(f"Toparlanma: {t['kapatilan']} düğümü {t['kapanma_ms']} ms'de kapandı; {result}, "
              f"arıza sonrası zaman aşımı {t['ariza_sonrasi_zaman_asimi']}")
        if not t["yol_ustundeydi"]:
            print(f"  UYARI: kapanmadan önce {t['kapatilan']} üzerinden trafik geçmiyordu; "
                  "bu ölçüm toparlanmayı göstermez.")
    for n, m in sorted(s["bellek"].items()):
        print(f"Bellek {n}: {m}")
    return s


def plots(rows, outdir, title=""):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("matplotlib yok; grafik atlandı (pip install matplotlib)")
        return
    os.makedirs(outdir, exist_ok=True)
    groups = rtt_table(rows)
    by_hop = collections.defaultdict(list)
    for (node, h), v in groups.items():
        by_hop[h].extend(v)
    hops = sorted(h for h in by_hop if h is not None)
    if hops:
        fig, ax = plt.subplots(figsize=(6, 4))
        ax.boxplot([by_hop[h] for h in hops], showfliers=False)
        ax.set_xticks(range(1, len(hops) + 1), [f"{h} atlama" for h in hops])
        ax.set_ylabel("RTT (ms)")
        ax.set_title(title or "Atlama sayısına göre RTT")
        ax.grid(axis="y", alpha=0.3)
        fig.tight_layout()
        fig.savefig(os.path.join(outdir, "rtt_atlama.png"), dpi=150)
        plt.close(fig)
    rx = [(r["time"], r["val"]) for r in rows if r["ev"] == "APP_RX"]
    to = [r["time"] for r in rows if r["ev"] == "APP_TO"]
    if rx:
        fig, ax = plt.subplots(figsize=(8, 3.5))
        ax.plot([t / 1000 for t, _ in rx], [v for _, v in rx], ".", ms=4, label="Data (RTT)")
        if to:
            ax.plot([t / 1000 for t in to], [0] * len(to), "x", color="crimson", label="zaman aşımı")
        named = set()
        for t in recoveries(rows):
            text = f"{t['kapatilan']} kapandı"
            ax.axvline(t["kapanma_ms"] / 1000, color="gray", ls="--", label=None if text in named else text)
            named.add(text)
        ax.set_xlabel("zaman (s)")
        ax.set_ylabel("RTT (ms)")
        ax.legend(loc="lower center", bbox_to_anchor=(0.5, 1.0), ncol=4, fontsize=8, frameon=False)
        ax.grid(alpha=0.3)
        fig.tight_layout()
        fig.savefig(os.path.join(outdir, "rtt_zaman.png"), dpi=150)
        plt.close(fig)
    print(f"grafikler: {outdir}/")


def compare(paths, outdir=None):
    data = []
    print("deney                           istek  iletim  iletim/istek  Interest  Data   A'nın iletimi  "
          "CS isabet  ort.RTT  karşılanma")
    for p in paths:
        rows = load(p)
        s = summarize(rows)
        ratio = [c["karsilanma"] for c in s["tuketiciler"].values()]
        ratio = sum(ratio) / len(ratio) if ratio else float("nan")
        data.append((p, s, ratio))
        print(f"{label(p)[-30:]:30s} {s['istek']:6d}  {s['iletim_toplam']:6d}  "
              f"{s['iletim_toplam'] / max(s['istek'], 1):12.2f}  {s['iletim_interest']:8d}  {s['iletim_data']:4d}   "
              f"{s['iletim_dugum'].get('A', 0):13d}  {s['cs_isabet']:9d}  {s['rtt_ortalama']:7.1f}  {ratio:10.3f}")
    if outdir:
        try:
            import matplotlib
            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
        except ImportError:
            return
        os.makedirs(outdir, exist_ok=True)
        fig, ax = plt.subplots(figsize=(6, 3.5))
        labels = [label(p) for p, _, _ in data]
        ax.bar(labels, [s["iletim_toplam"] for _, s, _ in data], color="#1240e0")
        ax.set_ylabel("ağdaki toplam iletim")
        ax.grid(axis="y", alpha=0.3)
        fig.tight_layout()
        fig.savefig(os.path.join(outdir, "iletim_karsilastirma.png"), dpi=150)
        plt.close(fig)


def main():
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8")  # çıktı dosyaya yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kayitlar", nargs="+", help="CSV kaydı; iki laptopun kaydı için a.csv+b.csv")
    ap.add_argument("--grafik", help="grafiklerin yazılacağı klasör")
    ap.add_argument("--karsilastir", action="store_true")
    ap.add_argument("--csv-disa", help="RTT ham verisini bu CSV'ye yaz")
    a = ap.parse_args()
    if a.karsilastir:
        compare(a.kayitlar, a.grafik)
        return
    for p in a.kayitlar:
        rows = load(p)
        if not rows:
            print(f"{p}: olay bulunamadı", file=sys.stderr)
            continue
        print_report(p, rows)
        if a.grafik:
            plots(rows, a.grafik)
        if a.csv_disa:
            with open(a.csv_disa, "w", newline="", encoding="utf-8") as f:
                w = csv.writer(f)
                w.writerow(["zaman_ms", "tuketici", "ad", "rtt_ms", "atlama"])
                for r in rows:
                    if r["ev"] == "APP_RX":
                        w.writerow([r["time"], r["node"], r["name"], r["val"], hops_of(r["info"])])


if __name__ == "__main__":
    try:
        main()
    except FileNotFoundError as e:
        sys.exit(f"Dosya bulunamadı: {e.filename}")
