# 6. Hazır kod, yapay zekâ kullanımı ve iş bölümü

> Taslak: üyeler kendi bölümlerini ekleyince 6.2 ve 6.3 kesinleşecek.

## 6.1 Kullanılan hazır kod ve araçlar

| Araç | Ne için |
|---|---|
| arduino-pico 6.5.0 (Earle Philhower) | Wi-Fi, UDP/IP, seri port, sıcaklık sensörünü okuma |
| arduino-cli 1.6.1 | Kartlar için derleme |
| Python, pyserial, matplotlib | Kayıt toplama ve grafikler |
| GitHub Actions, CMake, g++ | Testlerin her değişiklikte kendiliğinden çalışması |

Hazır NDN kütüphanesi kullanmadık. TLV kodlama, PIT, FIB, CS, stratejiler ve SHA-256 bu depoda yazıldı.

## 6.2 Yapay zekâ kullanımı

Çekirdek kod, kart programı, ölçüm araçları ve raporun 1, 5 ve 6. bölümleri Claude (Anthropic) ile yazıldı. Testlerin
bir bölümü, grafikler ve raporun 2, 3 ve 4. bölümleri üyelerin kendi kullandıkları yapay zekâ araçlarıyla hazırlandı;
hangi aracın kullanıldığı commit mesajlarında ve aşağıdaki tabloda yazar.

## 6.3 İş bölümü

| Üye | Yaptığı iş | Kullandığı yapay zekâ |
|---|---|---|
| (ad soyad) | Kartların kurulumu, deneyler, demo | Claude |
| (ad soyad) | Paket katmanı testleri, Bölüm 2 | |
| (ad soyad) | Tablo testleri, Bölüm 3 | |
| (ad soyad) | Grafikler, Bölüm 4 | |
