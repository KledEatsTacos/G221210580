# Çoklu İş Parçacıklı Üretici–Tüketici Sistemi ve Kilitlenme Tespiti

Sakarya Üniversitesi – İşletim Sistemleri Dersi Projesi (2026–2027 Güz)

Üretici ve tüketici iş parçacıkları, sınırlı tamponlar üzerinden veri aktarır.
Ayrı bir dedektör iş parçacığı bekleme grafiğini izler; kilitlenmeleri bulur,
gösterir ve sistemi kurtarır.

## Derleme ve çalıştırma

Linux (veya WSL), `gcc` ve `make` gereklidir.

```sh
make                                          # derle
./uretici_tuketici configs/ornek.cfg          # ödevdeki örnek yapılandırma
./uretici_tuketici configs/deney3.cfg -v      # bütün olayları terminalde göster
```

| Seçenek | Anlamı |
|---|---|
| `-l dosya` | Günlük dosyası (varsayılan `calisma.log`) |
| `-c dosya` | Sonuçları CSV dosyasına ekle |
| `-v` | Bütün olayları terminale de yaz |

`Ctrl+C` programı düzgün biçimde durdurur ve özet yine yazılır.

## Testler ve deneyler

```sh
make test          # kısa doğruluk testleri
make tsan          # ThreadSanitizer ile yarış durumu denetimi
make deneyler      # bütün deneyler, sırayla (yaklaşık 6 dakika)
make -j7 deneyler  # aynı deneyler, eşzamanlı (yaklaşık 1 dakika)
```

Sonuçlar `results/` klasörüne yazılır: `*.txt` terminal çıktısı, `*.log` tam
günlük, `ozet.csv` özet tablo.

## Yapılandırma dosyası

```
A[22]      // A tamponunun boyutu
t:20       // çalışma süresi (saniye)
P1>A       // P1, A'ya üretir
A>C1       // C1, A'dan tüketir
B>C3>A     // C3, B'den tüketir ve A'ya üretir
P1:2       // P1'in aralığı (ms)
```

Deneyler için eklenen isteğe bağlı satırlar:

| Satır | Anlamı |
|---|---|
| `mode:normal` | Varsayılan. İş parçacığı aynı anda tek kilit tutar |
| `mode:nested` | Aktarıcılar iki kilidi iç içe, aktarım yönünde alır (kilitlenebilir) |
| `mode:ordered` | İki kilit iç içe ama herkes için aynı sırada alınır (kilitlenmez) |
| `hold:2` | İç içe kipte ilk kilitten sonraki bekleme (ms) |
| `detect:100` | Dedektörün denetim aralığı (ms) |

## Dosya düzeni

| Dosya | Görevi |
|---|---|
| `src/main.c` | Başlatma, süre yönetimi, kapanış |
| `src/config.c` | Yapılandırma ayrıştırıcısı |
| `src/producer.c`, `src/consumer.c` | İş parçacıkları |
| `src/worker.c` | İş parçacıklarının ortak yardımcıları |
| `src/buffer.c` | Sınırlı tampon |
| `src/sync.c` | İzlenen mutex ve koşul değişkeni işlemleri |
| `src/monitor.c` | "Kim neyi tutuyor / bekliyor" tablosu |
| `src/deadlock.c` | Kilitlenme tespiti ve kurtarma |
| `src/report.c` | Performans özeti ve doğruluk denetimi |
| `src/common/` | Günlük, zaman ve hata yardımcıları |
| `configs/` | Örnek ve deney yapılandırmaları |
| `tests/` | Test betikleri ve bağımsız günlük denetleyicisi |
| `docs/REPORT.pdf` | Teknik rapor |
