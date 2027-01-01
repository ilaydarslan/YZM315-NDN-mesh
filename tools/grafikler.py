"""Gerçek kart ölçümlerinden raporun altı grafiğini üretir."""
import csv
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter

KOK = Path(__file__).resolve().parents[1]
VERI = KOK / "olcumler" / "ozet"
CIKTI = KOK / "rapor" / "grafikler"
MAVI, TURUNCU, YESIL = "#257de0", "#f47230", "#00b894"
KIRMIZI, KOYU, GRI = "#ec4647", "#191919", "#666666"

plt.rcParams.update({
    "figure.figsize": (6, 3.5), "figure.dpi": 150, "savefig.dpi": 150,
    "figure.facecolor": "white", "axes.facecolor": "white",
    "font.family": "DejaVu Sans", "font.size": 10,
    "text.color": KOYU, "axes.labelcolor": KOYU,
    "axes.edgecolor": GRI, "axes.spines.top": False,
    "axes.spines.right": False, "xtick.color": GRI, "ytick.color": GRI,
    "legend.frameon": False,
})


def oku(ad):
    with (VERI / ad).open(encoding="utf-8-sig", newline="") as dosya:
        return list(csv.DictReader(dosya))


def tr(sayi):
    # Binlik ayırıcı nokta, ondalık ayırıcı virgül.
    return f"{sayi:,.10f}".rstrip("0").rstrip(".").translate(
        str.maketrans({",": ".", ".": ","})
    )


def eksen(ax):
    ax.set_axisbelow(True)
    ax.grid(axis="y", color="#e6e6e6", linewidth=0.7, linestyle="-")
    ax.xaxis.set_major_formatter(FuncFormatter(lambda x, _: tr(x)))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda y, _: tr(y)))
    ax.tick_params(length=3)


def kaydet(fig, ad):
    fig.tight_layout(pad=1.0)
    yol = CIKTI / ad
    fig.savefig(yol)
    plt.close(fig)
    print(yol.relative_to(KOK))


# Önbellek kapalıyken bir, iki ve üç atlamada RTT dağılımını karşılaştırır.
def rtt_atlama(istekler):
    gruplar = []
    for deney, tuketici in (("rtt", "B"), ("rtt", "D"), ("hat", "D")):
        gruplar.append([
            float(r["rtt_ms"]) for r in istekler
            if r["deney"] == deney and r["tuketici"] == tuketici
            and r["rtt_ms"] != ""
        ])
    fig, ax = plt.subplots()
    eksen(ax)
    ax.boxplot(gruplar, widths=0.45, showfliers=False, patch_artist=True,
               boxprops={"facecolor": MAVI, "edgecolor": MAVI, "alpha": 0.7},
               whiskerprops={"color": MAVI}, capprops={"color": MAVI},
               medianprops={"color": KOYU, "linewidth": 2})
    ax.set_xticks([1, 2, 3], ["1 atlama", "2 atlama", "3 atlama"])
    ax.set_ylabel("RTT (ms)")
    ax.set_ylim(bottom=0)
    kaydet(fig, "rtt_atlama.png")


# Önbellek konumuna göre toplam iletimi ve ortalama RTT'yi ayrı eksenlerde gösterir.
def onbellek(deneyler):
    secim = {r["deney"]: r for r in deneyler}
    satirlar = [secim[d] for d in ("cs_kapali", "cs_ara", "cs_acik")]
    etiketler = ["Yok", "Ara\ndüğümlerde", "Bütün\nkartlarda"]
    fig, eksenler = plt.subplots(1, 2)
    for ax, sutun, ad in zip(eksenler, ("iletim_toplam", "rtt_ortalama_ms"),
                             ("Toplam iletim (adet)", "Ortalama RTT (ms)")):
        eksen(ax)
        degerler = [float(r[sutun]) for r in satirlar]
        cubuklar = ax.bar(range(3), degerler, width=0.45, color=MAVI)
        ax.bar_label(cubuklar, labels=[tr(v) for v in degerler],
                     padding=3, fontsize=9, color=KOYU)
        ax.set_xticks(range(3), etiketler, fontsize=8)
        ax.set_ylabel(ad)
        ax.set_ylim(0, max(degerler) * 1.19)
    kaydet(fig, "onbellek.png")


# Taşkın ve öğrenme stratejilerinde Interest ve Data iletimlerini karşılaştırır.
def strateji(deneyler):
    secim = {r["deney"]: r for r in deneyler}
    satirlar = [secim[d] for d in ("taskin", "ogrenme")]
    interest = [int(r["iletim_interest"]) for r in satirlar]
    data = [int(r["iletim_data"]) for r in satirlar]
    toplam = [i + d for i, d in zip(interest, data)]
    fig, ax = plt.subplots()
    eksen(ax)
    ax.bar([0, 1], interest, width=0.45, color=MAVI, label="Interest")
    ust = ax.bar([0, 1], data, bottom=interest, width=0.45, color=TURUNCU,
                 edgecolor="white", linewidth=1, label="Data")
    ax.bar_label(ust, labels=[tr(v) for v in toplam], padding=3, color=KOYU)
    ax.set_xticks([0, 1], ["Taşkın", "Öğrenme"])
    ax.set_xlim(-0.65, 1.65)
    ax.set_ylabel("İletim (adet)")
    ax.set_ylim(0, max(toplam) * 1.25)
    ax.legend(loc="upper right")
    kaydet(fig, "strateji.png")


# Her arızanın toparlanma süresini ve Interest ömrüne göre ortancayı gösterir.
def toparlanma(arizalar):
    fig, ax = plt.subplots()
    eksen(ax)
    omurler = sorted({int(r["interest_omru_ms"]) for r in arizalar})
    for omur in omurler:
        x = omur / 1000
        sureler = [int(r["toparlanma_ms"]) / 1000 for r in arizalar
                   if int(r["interest_omru_ms"]) == omur]
        ortanca = median(sureler)
        ax.scatter([x] * len(sureler), sureler, s=36, alpha=0.5,
                   color=MAVI, linewidths=0, zorder=3)
        ax.hlines(ortanca, x - 0.07, x + 0.07, color=MAVI, linewidth=2, zorder=4)
        ax.annotate(tr(ortanca), (x + 0.07, ortanca), xytext=(5, 0),
                    textcoords="offset points", va="center", color=KOYU, fontsize=9)
    ax.set_xticks([v / 1000 for v in omurler])
    ax.set_xlim(0.25, 2.38)
    ax.set_ylim(bottom=0)
    ax.set_xlabel("Interest ömrü (sn)")
    ax.set_ylabel("Toparlanma süresi (sn)")
    kaydet(fig, "toparlanma.png")


# İstek aralığına göre RTT ve ilk atlama sürelerinin ortancalarını gösterir.
def aralik(deneyler):
    satirlar = sorted((r for r in deneyler if r["deney"] == "aralik"),
                      key=lambda r: int(r["aralik_ms"]))
    x = [int(r["aralik_ms"]) for r in satirlar]
    fig, ax = plt.subplots()
    eksen(ax)
    ax.plot(x, [float(r["rtt_ortanca_ms"]) for r in satirlar],
            color=MAVI, marker="o", markersize=6, linewidth=2, label="RTT ortancası")
    ax.plot(x, [float(r["ilk_atlama_ortanca_ms"]) for r in satirlar],
            color=TURUNCU, marker="o", markersize=6, linewidth=2,
            label="İlk atlama ortancası")
    ax.set_xticks(x)
    ax.set_ylim(0, 125)
    ax.set_xlabel("İstekler arası süre (ms)")
    ax.set_ylabel("Süre (ms)")
    ax.legend(loc="upper left")
    kaydet(fig, "aralik.png")


# On dakika boyunca her isteğin RTT'sini ve yanıtsız kalan isteği gösterir.
def uzun(istekler):
    satirlar = [r for r in istekler if r["deney"] == "uzun"]
    yanit = [(float(r["saniye"]) / 60, float(r["rtt_ms"]))
             for r in satirlar if r["rtt_ms"] != ""]
    kayip = [float(r["saniye"]) / 60 for r in satirlar if r["rtt_ms"] == ""]
    fig, ax = plt.subplots()
    eksen(ax)
    ax.scatter([x for x, _ in yanit], [y for _, y in yanit],
               s=9, color=MAVI, alpha=0.75, linewidths=0, label="RTT")
    ax.scatter(kayip, [0] * len(kayip), color=KIRMIZI, marker="x",
               s=42, linewidths=1.6, zorder=4, label="yanıt gelmedi")
    ax.set_xlim(-0.1, 10.1)
    ax.set_xticks(range(0, 11, 2))
    ax.set_ylim(bottom=-8)
    ax.set_yticks([0, 25, 50, 75, 100, 125, 150])
    ax.set_xlabel("Zaman (dakika)")
    ax.set_ylabel("RTT (ms)")
    ax.legend(loc="lower right", markerscale=1.0)
    kaydet(fig, "uzun.png")


def main():
    CIKTI.mkdir(parents=True, exist_ok=True)
    istekler = oku("istekler.csv")
    deneyler = oku("deneyler.csv")
    arizalar = oku("toparlanma.csv")
    rtt_atlama(istekler)
    onbellek(deneyler)
    strateji(deneyler)
    toparlanma(arizalar)
    aralik(deneyler)
    uzun(istekler)


if __name__ == "__main__":
    main()
