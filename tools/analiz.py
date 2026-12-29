#!/usr/bin/env python3
"""analiz.py - Düğüm kayıtlarından Bölüm 7'deki ölçümleri hesaplar.

Girdi: seri_kayit.py'nin ürettiği CSV ya da simülatörün kaydı (ikisi de olur).
Yalnızca Python standart kütüphanesi gerekir; grafik için matplotlib (isteğe bağlı).

  python analiz.py olcum.csv                       # tek kayıt özeti
  python analiz.py olcum.csv --grafik grafikler    # + PNG grafikler
  python analiz.py taskin.csv ogrenme.csv --karsilastir   # deneyleri yan yana koy
  python analiz.py olcum.csv --csv-disa rtt.csv    # RTT ham verisini CSV'ye yaz (teslim için)

Hesaplananlar:
  RTT (atlama sayısına göre ortalama / ortanca / %95), Interest karşılanma oranı,
  toplam iletim sayısı (taşkın-öğrenme karşılaştırması), CS isabetleri,
  toparlanma süresi (düğüm kapatıldıktan sonra ilk başarılı Data), bellek ve tablo doluluğu.
"""
import argparse
import collections
import csv
import re
import statistics
import sys

FIELDS = ["t_ms", "node", "ev", "pkt", "name", "nonce", "face", "val", "info"]


def load(path):
    """Kaydı okur; her satır bir sözlük. 'time' ortak saattir (pc_ms varsa o)."""
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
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
            rows.append(rec)
    return rows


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


def failure_time(rows):
    for r in rows:
        if (r["ev"] == "NODE" and r["info"] == "kapandi") or (r["ev"] == "CMD" and "dugum kapat" in r["info"]) or (
            r["ev"] == "PORT" and r["info"] == "baglanti_koptu"
        ):
            return r["time"], r["node"]
    return None, None


def recovery(rows):
    t_fail, node = failure_time(rows)
    if t_fail is None:
        return None
    sent_at = {}
    first_any = first_new = None
    for r in rows:
        if r["ev"] == "APP_TX":
            sent_at[(r["node"], r["name"])] = r["time"]
        elif r["ev"] == "APP_RX" and r["time"] >= t_fail:
            if first_any is None:
                first_any = r["time"]
            if first_new is None and sent_at.get((r["node"], r["name"]), -1) >= t_fail:
                first_new = r["time"]
    timeouts = sum(1 for r in rows if r["ev"] == "APP_TO" and r["time"] >= t_fail)
    return {
        "kapatilan": node,
        "kapanma_ms": t_fail,
        "ilk_data_ms": None if first_any is None else first_any - t_fail,
        "ilk_yeni_data_ms": None if first_new is None else first_new - t_fail,
        "ariza_sonrasi_zaman_asimi": timeouts,
    }


def summarize(rows):
    s = {}
    tx = [r for r in rows if r["ev"] == "TX"]
    s["iletim_toplam"] = len(tx)
    s["iletim_interest"] = sum(1 for r in tx if r["pkt"] == "I")
    s["iletim_data"] = sum(1 for r in tx if r["pkt"] == "D")
    s["iletim_dugum"] = dict(sorted(collections.Counter(r["node"] for r in tx).items()))
    s["cs_isabet"] = sum(1 for r in rows if r["ev"] == "CS_HIT")
    s["dusurme"] = dict(collections.Counter(r["info"] for r in rows if r["ev"] == "DROP").most_common())
    cons = collections.defaultdict(lambda: [0, 0, 0])
    for r in rows:
        if r["ev"] in ("APP_TX", "APP_RX", "APP_TO"):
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
    s["bellek"] = mem
    s["toparlanma"] = recovery(rows)
    return s


def print_report(path, rows):
    s = summarize(rows)
    print(f"=== {path} ({len(rows)} olay)")
    print("RTT (ms) - tüketici / atlama:   n   ortalama  ortanca   %95   en-az  en-çok")
    for (node, h), v in sorted(rtt_table(rows).items(), key=lambda kv: (kv[0][0], kv[0][1] or 0)):
        print(f"  {node} / {h if h is not None else '?'} atlama      {len(v):4d}  {statistics.mean(v):8.1f}  "
              f"{statistics.median(v):7.1f}  {pct(v, 95):6.1f}  {min(v):5d}  {max(v):6d}")
    for n, c in sorted(s["tuketiciler"].items()):
        print(f"Karşılanma {n}: {c['alinan']}/{c['gonderilen']} = {c['karsilanma']:.3f}  (zaman aşımı {c['zaman_asimi']})")
    print(f"İletim: toplam {s['iletim_toplam']} (Interest {s['iletim_interest']}, Data {s['iletim_data']})  "
          f"düğüm başına {s['iletim_dugum']}")
    print(f"CS isabeti: {s['cs_isabet']}")
    print(f"Düşürmeler: {s['dusurme']}")
    if s["toparlanma"]:
        t = s["toparlanma"]
        print(f"Toparlanma: {t['kapatilan']} düğümü {t['kapanma_ms']} ms'de kapandı; ilk Data +{t['ilk_data_ms']} ms, "
              f"arızadan sonra gönderilen Interest'in ilk Data'sı +{t['ilk_yeni_data_ms']} ms, "
              f"arıza sonrası zaman aşımı {t['ariza_sonrasi_zaman_asimi']}")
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
    import os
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
        t_fail, node = failure_time(rows)
        if t_fail is not None:
            ax.axvline(t_fail / 1000, color="gray", ls="--", label=f"{node} kapandı")
        ax.set_xlabel("zaman (s)")
        ax.set_ylabel("RTT (ms)")
        ax.legend(loc="upper right", fontsize=8)
        ax.grid(alpha=0.3)
        fig.tight_layout()
        fig.savefig(os.path.join(outdir, "rtt_zaman.png"), dpi=150)
        plt.close(fig)
    print(f"grafikler: {outdir}/")


def compare(paths, outdir=None):
    data = []
    print("deney                          iletim  Interest  Data   A'nın iletimi  CS isabet  ort.RTT  karşılanma")
    for p in paths:
        rows = load(p)
        s = summarize(rows)
        ratio = [c["karsilanma"] for c in s["tuketiciler"].values()]
        ratio = sum(ratio) / len(ratio) if ratio else float("nan")
        data.append((p, s, ratio))
        print(f"{p[-30:]:30s} {s['iletim_toplam']:6d}  {s['iletim_interest']:8d}  {s['iletim_data']:4d}   "
              f"{s['iletim_dugum'].get('A', 0):13d}  {s['cs_isabet']:9d}  {s['rtt_ortalama']:7.1f}  {ratio:10.3f}")
    if outdir:
        try:
            import matplotlib
            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
        except ImportError:
            return
        import os
        os.makedirs(outdir, exist_ok=True)
        fig, ax = plt.subplots(figsize=(6, 3.5))
        labels = [os.path.splitext(os.path.basename(p))[0] for p, _, _ in data]
        ax.bar(labels, [s["iletim_toplam"] for _, s, _ in data], color="#1240e0")
        ax.set_ylabel("ağdaki toplam iletim")
        ax.grid(axis="y", alpha=0.3)
        fig.tight_layout()
        fig.savefig(os.path.join(outdir, "iletim_karsilastirma.png"), dpi=150)
        plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kayitlar", nargs="+")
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
    main()
