# Proje raporu

Rapor en fazla 10 sayfa olacak. Her bölüm ayrı bir dosyadadır, sonunda tek belgede birleştirilir. Bölümleri grup
üyeleri yazar; görev tarifleri [docs/gorevler/](../docs/gorevler/) içindedir.

| Dosya | Bölüm | Hedef uzunluk | Görev |
|---|---|---|---|
| `1_giris_ve_donanim.md` | Amaç, donanım, ağ düzeni | 1,5 sayfa | 2 |
| `2_paket_katmani.md` | NDN paketleri: TLV, Interest, Data, imza | 1 sayfa | 1 |
| `3_iletici_ve_tasarim.md` | PIT, FIB, CS, stratejiler, tasarım desenleri | 2 sayfa | 2 |
| `4_olcumler.md` | Ölçümler, grafikler, yorum | 3,5 sayfa | 3 |
| `5_sorunlar.md` | Karşılaşılan sorunlar | 1 sayfa | 1 |
| `6_hazir_kod_ve_is_bolumu.md` | Hazır kod, yapay zekâ kullanımı, iş bölümü | 0,5 sayfa | 3 |

Bölümlerdeki sayılar [olcumler/ozet/SONUCLAR.md](../olcumler/ozet/SONUCLAR.md) dosyasından alınır. O dosyayı
`tools/ozet.py` ham kayıtlardan üretir. Grafikler `grafikler/` klasöründedir.
