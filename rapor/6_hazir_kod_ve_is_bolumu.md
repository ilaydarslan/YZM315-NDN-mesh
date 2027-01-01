# 6. Hazır kod, yapay zekâ kullanımı ve iş bölümü

## Hazır kod ve araçlar

| Araç | Kullanım |
|---|---|
| arduino-pico 6.5.0 (Earle Philhower) | Wi-Fi, UDP/IP, seri port, sıcaklık sensörü |
| arduino-cli 1.6.1 | Kartlar için derleme |
| Python, pyserial, matplotlib | Kayıt toplama ve grafikler |
| GitHub Actions, CMake, g++ | Testler |

Hazır NDN kütüphanesi kullanılmadı; TLV, PIT, FIB, CS, stratejiler ve SHA-256 proje içinde yazıldı.

## Yapay zekâ kullanımı

Çekirdek kod, kart programı ve ölçüm araçları Claude (Anthropic) ile yazıldı. Testler, grafikler ve rapor bölümleri ilgili üyenin yapay zekâ aracıyla hazırlandı; araçların adları commit mesajlarında belirtilir.

## İş bölümü

| Üye | Yaptığı iş | Kullandığı yapay zekâ |
|---|---|---|
| İlayda Arslan | Kartların kurulumu ve ölçümler, çekirdek kod ve araçlar, raporun birleştirilmesi | Claude |
| Ahmed Berat Özer | Paket katmanı testleri, raporun 2. ve 5. bölümleri | Claude |
| Beyza Seray Seyrek | Tablo testleri, raporun 1. ve 3. bölümleri | Claude |
| Ahmet Güleç | Ölçüm grafikleri, raporun 4. ve 6. bölümleri | ChatGPT |
