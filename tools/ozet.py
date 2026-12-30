#!/usr/bin/env python3
"""ozet.py - olcumler/ içindeki ham kayıtların hepsinden rapor tablolarını üretir.

  python tools/ozet.py                          olcumler/*.csv -> olcumler/ozet/
  python tools/ozet.py --klasor x --cikti y     başka klasörler

Üretilenler:
  istekler.csv     her istek bir satır: kaçıncı saniyede gitti, kaç ms'de yanıt geldi (gelmediyse boş),
                   isteğin ilk atlaması kaç ms sürdü
  deneyler.csv     her deney bir satır: istek, karşılanan, RTT, toplam iletim, önbellek isabeti
  toparlanma.csv   her düğüm arızası bir satır: Interest ömrü ve toparlanma süresi
  bellek.csv       her düğüm bir satır: boş yığın, tabloların en çok doluluğu, sinyal
  SONUCLAR.md      aynı sayılar okunur tablolar hâlinde

Rapor ve grafikler bu dosyaları kullanır. Sayılar elle yazılmaz: ham kayıt değişirse betik yeniden çalıştırılır.
"""
import argparse
import collections
import csv
import pathlib
import statistics
import sys

import analiz

SIRA = ["rtt", "hat", "cs_kapali", "cs_ara", "cs_acik", "taskin", "ogrenme",
        "ariza_500", "ariza", "ariza_2000", "aralik", "uzun"]


def istekler(kayit):
    """Her isteği yanıtıyla eşler. Önbellek deneylerinde aynı ad yinelenir; yanıt en eski bekleyen isteğindir."""
    bekleyen, hepsi = collections.defaultdict(collections.deque), []
    aralik = {}   # tüketici -> "iste" komutundaki istek aralığı (ms)
    cikis = {}    # Nonce -> (isteği gönderen tüketici, paketin çıkış zamanı, istek)
    for r in kayit:
        anahtar = (r["node"], r["name"])
        if r["ev"] == "CMD" and r["info"].startswith("iste "):
            aralik[r["node"]] = int(r["info"].split()[3])
        elif r["ev"] == "APP_TX":
            istek = {"zaman": r["time"], "tuketici": r["node"], "aralik": aralik.get(r["node"]), "atlama": None,
                     "ilk_atlama": None, "rtt": None}
            cikis[r["nonce"]] = [r["node"], None, istek]
            bekleyen[anahtar].append(istek)
            hepsi.append(istek)
        elif r["ev"] in ("TX", "RX") and r["pkt"] == "I" and r["nonce"] in cikis:
            tuketici, zaman, istek = cikis[r["nonce"]]
            if r["ev"] == "TX" and r["node"] == tuketici:
                cikis[r["nonce"]][1] = r["time"]
            elif r["ev"] == "RX" and r["node"] != tuketici and zaman is not None and istek["ilk_atlama"] is None:
                istek["ilk_atlama"] = r["time"] - zaman  # ilk duyan komşu; iki kart da aynı bilgisayarda
        elif r["ev"] in ("APP_RX", "APP_TO") and bekleyen[anahtar]:
            istek = bekleyen[anahtar].popleft()
            if r["ev"] == "APP_RX":
                istek["rtt"], istek["atlama"] = r["val"], analiz.hops_of(r["info"])
    return hepsi


def deney_satirlari(ad, kayit, liste):
    """Her tüketici ve istek aralığı için bir satır. İletim sayısı deneyin tamamınındır; tek satır varsa yazılır."""
    s = analiz.summarize(kayit)
    gruplar = sorted({(i["tuketici"], i["aralik"]) for i in liste})
    for t, aralik in gruplar:
        benim = [i for i in liste if (i["tuketici"], i["aralik"]) == (t, aralik)]
        rtt = [i["rtt"] for i in benim if i["rtt"] is not None]
        ilk = [i["ilk_atlama"] for i in benim if i["ilk_atlama"] is not None]
        tek = len(gruplar) == 1
        yield {
            "deney": ad,
            "tuketici": t,
            "aralik_ms": aralik,
            "atlama": max({i["atlama"] for i in benim if i["atlama"]}, default=None),
            "istek": len(benim),
            "karsilanan": len(rtt),
            "karsilanma_yuzde": round(100 * len(rtt) / len(benim), 1),
            "rtt_ortalama_ms": round(statistics.mean(rtt), 1),
            "rtt_ortanca_ms": round(statistics.median(rtt), 1),
            "rtt_95_ms": round(analiz.pct(rtt, 95), 1),
            "ilk_atlama_ortanca_ms": round(statistics.median(ilk), 1) if ilk else None,
            "iletim_interest": s["iletim_interest"] if tek else None,
            "iletim_data": s["iletim_data"] if tek else None,
            "iletim_toplam": s["iletim_toplam"] if tek else None,
            "cs_isabet": s["cs_isabet"] if tek else None,
        }


def interest_omru(kayit):
    """"iste A temp 250 0 0 1000" komutundaki son sayı."""
    for r in kayit:
        parca = r["info"].split()
        if r["ev"] == "CMD" and parca[:1] == ["iste"] and len(parca) == 7:
            return int(parca[6])
    return None


def toparlanmalar(ad, kayit):
    omur = interest_omru(kayit)
    for n, t in enumerate((t for t in analiz.recoveries(kayit) if t["yol_ustundeydi"]), 1):
        yield {"deney": ad, "interest_omru_ms": omur, "ariza_no": n, "kapanan_dugum": t["kapatilan"],
               "toparlanma_ms": t["ilk_yeni_data_ms"], "gelmeyen_yanit": t["ariza_sonrasi_zaman_asimi"]}


def bellek_tablosu(kayitlar):
    """Bütün deneylerin en kötü değeri: en az boş yığın, en dolu tablo, en zayıf sinyal."""
    dugumler = {}
    for kayit in kayitlar.values():
        for dugum, m in analiz.summarize(kayit)["bellek"].items():
            d = dugumler.setdefault(dugum, dict(m))
            d["bos_bellek_min"] = min(d["bos_bellek_min"], m["bos_bellek_min"])
            d["sinyal_dbm_en_zayif"] = min(d.get("sinyal_dbm_en_zayif", 0), m.get("sinyal_dbm_en_zayif", 0))
            for tablo in ("pit", "fib", "cs"):
                d[tablo + "_en_cok"] = max(d[tablo + "_en_cok"], m[tablo + "_en_cok"])
    for dugum, d in sorted(dugumler.items()):
        yield {"dugum": dugum, "kart": d["kart"], "bos_yigin_bayt": d["bos_bellek_min"],
               **{f"{t}_{alan}": d[f"{t}_{kaynak}"] for t in ("pit", "fib", "cs")
                  for alan, kaynak in (("en_cok", "en_cok"), ("kapasite", "kapasite"))},
               "sinyal_dbm_en_zayif": d["sinyal_dbm_en_zayif"]}


def csv_yaz(yol, satirlar):
    satirlar = list(satirlar)
    if not satirlar:
        return
    with open(yol, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, list(satirlar[0]), lineterminator="\n")
        w.writeheader()
        w.writerows(satirlar)


# ---------------------------------------------------------------- SONUCLAR.md
def sayi(x):
    """Türkçe yazım: 18.7 -> 18,7   1234 -> 1.234   1245.5 -> 1.245,5   yoksa -"""
    if x is None:
        return "-"
    metin = f"{x:,.1f}" if isinstance(x, float) and not x.is_integer() else f"{int(x):,}"
    return metin.translate(str.maketrans(",.", ".,"))


def tablo(basliklar, satirlar):
    return "\n".join(["| " + " | ".join(basliklar) + " |", "|" + "---|" * len(basliklar)]
                     + ["| " + " | ".join(str(h) for h in s) + " |" for s in satirlar])


def sonuclar_md(deneyler, toparlanma, bellek, uzun_istekler):
    d = {(s["deney"], s["tuketici"]): s for s in deneyler if s["deney"] != "aralik"}
    bolumler = ["# Ölçüm sonuçları",
                "Bu dosyayı `tools/ozet.py` ham kayıtlardan üretir, elle düzenlenmez. Süreler milisaniyedir."]

    def ekle(baslik, basliklar, satirlar, not_=""):
        if satirlar:
            bolumler.append(f"## {baslik}\n\n{tablo(basliklar, satirlar)}" + (f"\n\n{not_}" if not_ else ""))

    ekle("Gidiş-dönüş süresi (RTT)", ["Atlama", "İstek", "Karşılanan", "Oran", "Ortalama", "Ortanca", "%95"],
         [[a, s["istek"], s["karsilanan"], "%" + sayi(s["karsilanma_yuzde"]), sayi(s["rtt_ortalama_ms"]),
           sayi(s["rtt_ortanca_ms"]), sayi(s["rtt_95_ms"])]
          for a, k in ((1, ("rtt", "B")), (2, ("rtt", "D")), (3, ("hat", "D"))) if (s := d.get(k))],
         "Önbellek kapalı, 200 ms arayla. 3 atlama için kartlar A-B-C-D diye tek hatta dizildi.")
    iletim = ["Interest iletimi", "Data iletimi", "Toplam iletim"]
    ekle("Önbelleğin etkisi", ["Önbellek", *iletim, "Önbellek isabeti", "Ortalama RTT", "Karşılanan"],
         [[ad, sayi(s["iletim_interest"]), sayi(s["iletim_data"]), sayi(s["iletim_toplam"]), sayi(s["cs_isabet"]),
           sayi(s["rtt_ortalama_ms"]), f"{s['karsilanan']}/{s['istek']}"]
          for ad, k in (("Hiçbir kartta yok", "cs_kapali"), ("Yalnız ara düğümlerde", "cs_ara"),
                        ("Bütün kartlarda", "cs_acik")) if (s := d.get((k, "D")))],
         "D aynı 10 adı 20 kez ister.")
    ekle("Taşkın ve öğrenme", ["Strateji", *iletim, "İstek başına", "Ortalama RTT", "Karşılanan"],
         [[ad, sayi(s["iletim_interest"]), sayi(s["iletim_data"]), sayi(s["iletim_toplam"]),
           sayi(s["iletim_toplam"] / s["istek"]), sayi(s["rtt_ortalama_ms"]), f"{s['karsilanan']}/{s['istek']}"]
          for ad, k in (("Taşkın", "taskin"), ("Öğrenme", "ogrenme")) if (s := d.get((k, "D")))])

    gruplar = collections.defaultdict(list)
    for t in toparlanma:
        if t["toparlanma_ms"] is not None:
            gruplar[t["interest_omru_ms"]].append(t["toparlanma_ms"])
    ekle("Ara düğüm kapanınca toparlanma", ["Interest ömrü", "Arıza sayısı", "En kısa", "Ortanca", "En uzun"],
         [[sayi(o), len(v), sayi(min(v)), sayi(statistics.median(v)), sayi(max(v))] for o, v in sorted(gruplar.items())],
         "D'nin kullandığı ara düğüm kapatılır. Süre, kapanmadan sonra istenen ilk verinin gelmesine kadardır.")

    if uzun_istekler:
        s = d[("uzun", "D")]
        gelen = [i["zaman"] + i["rtt"] for i in uzun_istekler if i["rtt"] is not None]
        bosluk = max(b - a for a, b in zip(gelen, gelen[1:]))
        sure = (uzun_istekler[-1]["zaman"] - uzun_istekler[0]["zaman"]) / 60000
        ekle("10 dakika kesintisiz çalışma",
             ["Süre (dakika)", "İstek", "Karşılanan", "Oran", "Ortalama RTT", "%95", "İki veri arasındaki en uzun ara"],
             [[sayi(round(sure, 1)), s["istek"], s["karsilanan"], "%" + sayi(s["karsilanma_yuzde"]),
               sayi(s["rtt_ortalama_ms"]), sayi(s["rtt_95_ms"]), sayi(bosluk)]], "Saniyede bir istek.")
    ekle("İstek aralığının etkisi", ["İstekler arası", "Karşılanan", "İlk atlama (ortanca)", "RTT ortanca", "RTT %95"],
         [[sayi(s["aralik_ms"]), f"{s['karsilanan']}/{s['istek']}", sayi(s["ilk_atlama_ortanca_ms"]),
           sayi(s["rtt_ortanca_ms"]), sayi(s["rtt_95_ms"])] for s in deneyler if s["deney"] == "aralik"],
         "İki atlama, önbellek kapalı. İlk atlama: Interest'in D'den ara düğüme ulaşma süresi.")
    ekle("Bellek ve tablo doluluğu", ["Düğüm", "Kart", "En az boş yığın (bayt)", "PIT", "FIB", "CS", "En zayıf sinyal"],
         [[b["dugum"], b["kart"], sayi(b["bos_yigin_bayt"]),
           *(f"{b[t + '_en_cok']}/{b[t + '_kapasite']}" for t in ("pit", "fib", "cs")),
           f"{b['sinyal_dbm_en_zayif']} dBm"] for b in bellek],
         "Tablo sütunları: görülen en çok dolu kayıt / kapasite. Bütün deneylerin en kötü değerleri.")
    return "\n\n".join(bolumler) + "\n"


def main():
    for akis in (sys.stdout, sys.stderr):
        akis.reconfigure(encoding="utf-8")  # yönlendirilince Türkçe harfler hata vermesin
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--klasor", type=pathlib.Path, default=pathlib.Path("olcumler"))
    ap.add_argument("--cikti", type=pathlib.Path, help="varsayılan: <klasor>/ozet")
    a = ap.parse_args()
    cikti = a.cikti or a.klasor / "ozet"

    kayitlar = {ad: analiz.load(str(yol)) for ad in SIRA if (yol := a.klasor / f"{ad}.csv").is_file()}
    if not kayitlar:
        sys.exit(f"{a.klasor} içinde ölçüm kaydı yok.")
    liste = {ad: istekler(kayit) for ad, kayit in kayitlar.items()}
    deneyler = [s for ad, kayit in kayitlar.items() for s in deney_satirlari(ad, kayit, liste[ad])]
    toparlanma = [t for ad, kayit in kayitlar.items() if ad.startswith("ariza") for t in toparlanmalar(ad, kayit)]
    bellek = list(bellek_tablosu(kayitlar))

    cikti.mkdir(parents=True, exist_ok=True)
    csv_yaz(cikti / "istekler.csv", (
        {"deney": ad, "saniye": round((i["zaman"] - istek[0]["zaman"]) / 1000, 2), "tuketici": i["tuketici"],
         "aralik_ms": i["aralik"], "atlama": i["atlama"], "ilk_atlama_ms": i["ilk_atlama"], "rtt_ms": i["rtt"]}
        for ad, istek in liste.items() for i in istek))
    csv_yaz(cikti / "deneyler.csv", deneyler)
    csv_yaz(cikti / "toparlanma.csv", toparlanma)
    csv_yaz(cikti / "bellek.csv", bellek)
    (cikti / "SONUCLAR.md").write_text(sonuclar_md(deneyler, toparlanma, bellek, liste.get("uzun")),
                                       encoding="utf-8", newline="\n")
    print(f"{len(kayitlar)} deney -> {cikti}")


if __name__ == "__main__":
    main()
