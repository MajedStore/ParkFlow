# Ölçüm Sonuçları

Tablolar `data/benchmark.json` ve `data/controlled_test.csv` dosyalarından üretilmiştir. Yenilemek için: `build\parkflow.exe bench` (12 çekirdekte yaklaşık 25 saniye; önce `train` çalıştırılmış olmalıdır). Döngüler belirlenimcidir ve her bilgisayarda aynı çıkar; mikrosaniyeler bilgisayara bağlıdır. Bütün yapılandırmaların sonucu bütün senaryolarda referans çözümle aynıdır (10/10 sabit senaryo, 500/500 test senaryosu).

Toplam döngü = işlemci döngüsü + yükleme döngüsü (+ varsa başarısız denemenin döngüleri). Yükleme: Base'de kod + veri kelimesi (tek kapı), Enhanced'de max(kod, veri) (iki kapı paralel).

## Yapılandırmalar

| | Mimari | Strateji (arama + veri düzeni) | Belirlenimci geçişler | Döngü/dallanma kararları |
|---|---|---|---|---|
| **A** | Base | geleneksel | yok | yok |
| **B** | Enhanced | `TAM-BIT-X1` (A ile aynı arama) | 7 geçiş | sabit kural |
| **C** | Enhanced | eğitimde en iyi sabit strateji `SINIRLI-KELIME-X4` (uygun değilse en yakın uygun olan) | 7 geçiş | sabit kural |
| **D** | C ile aynı | C ile aynı | C ile aynı | **öğrenilmiş model** |
| **E** | Enhanced | **strateji seçici** | 7 geçiş | **öğrenilmiş model** |
| **F** | Enhanced | 8 stratejinin hepsi | 7 geçiş | {dönüşümsüz, sabit kural, öğrenilmiş, bölge başına ölçülen en iyi}; ölçülen en düşük (çevrimdışı, gerçekleştirilemez üst sınır) |

Arayüzdeki **Mod A = A**, **Mod B = B**, **Mod C = E**'dir. "Sabit kural" ve en iyi sabit strateji yalnızca **eğitim** kümesinden seçilmiştir.

## Kontrollü karşılaştırma: görülmemiş 500 test senaryosu

Test senaryolarının parmak izi eğitim ve doğrulama kümelerinde yoktur (tohum 3003).

| Karşılaştırma | Geometrik ort. | Ortalama | Ortanca | Toplamların oranı | Kazanç / eşit / kayıp | En kötü | En iyi |
|---|---:|---:|---:|---:|---:|---:|---:|
| A → B | 2,3433× | 2,3479× | 2,3351× | 2,3660× | 500 / 0 / 0 | 2,031× | 4,589× |
| B → C | 2,7658× | 3,7691× | 2,5197× | 2,7620× | 459 / 0 / 41 | 0,807× | 24,803× |
| **C → D** | **1,0030×** | 1,0030× | 1,0037× | 1,0043× | 411 / 8 / 81 | 0,951× | 1,036× |
| D → E | 1,0205× | 1,0214× | 1,0000× | 1,0210× | 236 / 198 / 66 | 0,943× | 1,243× |
| C → E | 1,0236× | 1,0246× | 1,0064× | 1,0253× | 387 / 6 / 107 | 0,945× | 1,255× |
| A → E | 6,6338× | 9,0027× | 5,9087× | 6,7005× | 500 / 0 / 0 | 2,315× | 61,950× |
| C → F | 1,0342× | 1,0351× | 1,0178× | 1,0314× | 469 / 31 / 0 | 1,000× | 1,255× |
| D → F | 1,0311× | 1,0319× | 1,0158× | 1,0271× | 472 / 28 / 0 | 1,000× | 1,244× |
| E → F | 1,0103× | 1,0105× | 1,0024× | 1,0060× | 386 / 114 / 0 | 1,000× | 1,101× |

**Kritik karşılaştırma C → D:** iki yapılandırma aynı mimariyi, aynı stratejiyi, aynı veri düzenini, aynı belleği ve aynı belirlenimci geçişleri kullanır; yalnızca döngü açma ve dallanma yerleşimi kararlarını kimin verdiği değişir. Öğrenilmiş kararlar geometrik ortalamada **%0,30** kazandırır, 500 senaryonun 411'inde daha iyi, 81'inde daha kötüdür; en kötü durumda %4,9 kaybettirir. Sabit kuraldan çevrimdışı en iyiye kalan pay %3,42'dir.

### Yapılandırma başına ortalamalar (500 test senaryosu)

| Ölçüm | A | B | C | D | E | F |
|---|---:|---:|---:|---:|---:|---:|
| Toplam döngü, ortalama | 55.914 | 23.632 | 8.556 | 8.520 | 8.345 | 8.295 |
| İşlemci döngüsü | 55.244 | 23.390 | 8.195 | 8.161 | 8.054 | 8.005 |
| Yükleme döngüsü | 670 | 242 | 361 | 359 | 291 | 290 |
| Yürütülen komut | 15.361 | 7.934 | 2.710 | 2.706 | 2.672 | 2.663 |
| Statik komut | 112 | 152 | 142 | 199 | 196 | 186 |
| Veri belleği erişimi | 2.534 | 2.265 | 972 | 972 | 958 | 952 |
| Dallanma | 4.986 | 2.975 | 757 | 753 | 738 | 745 |
| Öngetirme isabeti / atılan | 0 / 0 | 6.895 / 1.038 | 2.468 / 242 | 2.488 / 217 | 2.461 / 210 | 2.467 / 196 |
| Program (bayt) | 448 | 608 | 568 | 797 | 784 | 744 |
| Aktarılan girdi (bayt) | 2.231 | 854 | 1.399 | 1.399 | 1.113 | 1.132 |
| Komut Motoru (µs) | 4 | 364 | 314 | 355 | 427 | 338 |
| Bölge kararları (µs) | 3 | 1.372 | 1.300 | 2.084 | 1.969 | 745 |
| bunun model çıkarımı (µs) | 0 | 0 | 0 | 31 | 21 | 6 |
| Strateji seçici (µs) | 0 | 0 | 0 | 0 | 12 | 0 |
| Uçtan uca ana bilgisayar süresi (µs) | 3.764 | 4.337 | 2.783 | 3.753 | 3.852 | 2.270 |

Süreler ana bilgisayar ölçümüdür ve simüle döngülerle karıştırılmamalıdır. Bölge kararlarının süresinin çoğu adayların geçerlilik denetimi ve arayüz için açıklama metnidir; model çıkarımı 6–31 µs'dir. F'nin süresi yalnızca seçilen son çalıştırmanınkidir; onu bulmak için yapılan ölçümler dahil değildir.

### D'nin C'ye göre en çok kaybettiği ve kazandığı senaryolar

| | Senaryo | C | D | F |
|---|---|---:|---:|---:|
| kayıp | 12 düğüm, 36 yer, %24 dolu, girişe yakın dolu | 784 | 824 | 744 |
| kayıp | 16 düğüm, 36 yer, %5 dolu, girişe yakın dolu | 952 | 991 | 929 |
| kayıp | 14 düğüm, 32 yer, %68 dolu, rastgele | 1.081 | 1.121 | 1.029 |
| kazanç | 9 düğüm, 30 yer, %24 dolu, karışık | 1.077 | 1.040 | 905 |
| kazanç | 9 düğüm, 30 yer, %30 dolu, rastgele | 1.077 | 1.040 | 905 |
| kazanç | 7 düğüm, 12 yer, %17 dolu, karışık | 1.194 | 1.159 | 1.130 |

Kayıplar küçük otoparklarda olur: art arda 4× açmalar programı veri alanından büyük yapar ve yükleme süresi artar. Model bölge bölge karar verir; programın son boyutunu birlikte planlamaz.

## Katkıların ayrıştırılması

Her kademe bir öncekine tek bir değişiklik ekler. Geometrik ortalama toplam döngü:

| Kademe | Katkı türü | Test (500) | Adım | A'ya göre | Sabit (10) | Adım |
|---|---|---:|---:|---:|---:|---:|
| Mod A: ParkISA Base | taban | 32.771 | 1,000× | 1,000× | 55.553 | 1,000× |
| + öngetirme tamponu (tek kapılı bellek) | mimari | 25.559 | 1,282× | 1,282× | 43.216 | 1,285× |
| + ayrı komut/veri belleği | mimari | 25.228 | 1,013× | 1,299× | 42.843 | 1,009× |
| + özel komutlar ve 7 belirlenimci geçiş | komut dönüşümü | 14.612 | 1,726× | 2,243× | 24.657 | 1,738× |
| + Veri Motoru düzeni (`TAM-BIT-X1`) | veri gösterimi | 14.459 | 1,011× | 2,267× | 24.260 | 1,016× |
| + sabit döngü/dallanma kuralı = **B** | komut dönüşümü | 13.985 | 1,034× | 2,343× | 23.308 | 1,041× |
| + en iyi sabit strateji = **C** | algoritma (erken durma) + veri düzeni | 5.056 | 2,766× | 6,481× | 11.310 | 2,061× |
| + öğrenilmiş komut kararları = **D** | öğrenilmiş | 5.041 | 1,003× | 6,501× | 11.288 | 1,002× |
| + uyarlamalı strateji = **E** (Mod C) | öğrenilmiş | 4.940 | 1,021× | 6,634× | 11.219 | 1,006× |

- **Mimari** (öngetirme + ayrı bellekler): yaklaşık 1,30×. Öngetirme tek kapılı bellekte bile %28 kazandırır; belleği ayırmak buna yalnızca %1 ekler, çünkü çok döngülü bu tasarımda kapı çakışması yalnızca STORE'un bellek döngüsünde olur.
- **Komut dönüşümü** (özel komutlar + belirlenimci geçişler + sabit açma kuralı): yaklaşık 1,79×. En büyük tek adım budur.
- **Veri gösterimi:** işlemci döngüsüne etkisi %1–2'dir; asıl etkisi aktarılan veri miktarındadır.
- **Algoritma:** erken duran arama ortalamada 2,1–2,8 kat kazandırır. Bu bir **donanım hızlanması değildir**; daha az iş yapılmasıdır ve Base işlemcide de uygulanabilirdi.
- **Öğrenilmiş katkılar:** komut kararları %0,2–0,3, uyarlamalı strateji %0,6–2,1.

## Sabit senaryolar

| Senaryo | A | B | C | D | E | F | E stratejisi |
|---|---:|---:|---:|---:|---:|---:|---|
| Küçük, boş | 13.468 | 5.922 | 1.831 | 1.869 | 1.869 | 1.765 | SINIRLI-KELIME-X4 |
| Küçük, %50 dolu | 12.957 | 5.673 | 3.752 | 3.785 | 3.785 | 3.651 | SINIRLI-KELIME-X4 |
| Orta, boş | 41.275 | 17.691 | 2.843 | 2.830 | 2.801 | 2.798 | SINIRLI-BIT-X4 |
| Orta, %50 rastgele | 39.943 | 17.043 | 2.835 | 2.822 | 2.793 | 2.790 | SINIRLI-BIT-X4 |
| Orta, %90 dolu | 39.013 | 16.063 | 13.825 | 13.716 | 13.716 | 13.662 | SINIRLI-KELIME-X4 |
| Orta, yollar kapalı | 27.885 | 11.394 | 9.413 | 9.343 | 9.531 | 9.327 | SINIRLI-BIT-X4 |
| Büyük, %30 dolu | 176.282 | 74.607 | 23.651 | 23.517 | 23.517 | 23.482 | SINIRLI-KELIME-X4 |
| Büyük, %70 dolu | 173.257 | 71.557 | 48.456 | 48.163 | 48.163 | 48.047 | SINIRLI-KELIME-X4 |
| Büyük, %97 dolu | 171.440 | 69.624 | 62.875 | 62.469 | 62.565 | 62.282 | TAM-BIT-X4 |
| Büyük, tamamen dolu | 170.815 | 68.680 | 65.964 | 65.544 | 61.637 | 61.637 | TAM-BIT-X4 |

Geometrik ortalama: A → B 2,383×, B → C 2,061×, C → D 1,0020×, D → E 1,0061×, A → E 4,951×, E → F 1,013×. D iki küçük senaryoda C'den yavaştır (yükleme 142 → 184 döngü); E iki senaryoda D'den yavaştır (strateji seçici yanlış tahmin).

### Ayrıntı: "Orta, %50 rastgele"

| Ölçüm | A | B | C | D | E |
|---|---:|---:|---:|---:|---:|
| Strateji | geleneksel | TAM-BIT-X1 | SINIRLI-KELIME-X4 | SINIRLI-KELIME-X4 | SINIRLI-BIT-X4 |
| Değişen bölge | 0 | 4 | 4 | 5 | 4 |
| Statik komut | 112 | 152 | 142 | 232 | 206 |
| Yürütülen komut | 10.924 | 5.725 | 865 | 864 | 873 |
| İşlemci döngüsü | 39.409 | 16.878 | 2.572 | 2.559 | 2.587 |
| Yükleme döngüsü | 534 | 165 | 263 | 263 | 206 |
| Toplam döngü | 39.943 | 17.043 | 2.835 | 2.822 | 2.793 |
| CPI | 3,61 | 2,95 | 2,97 | 2,96 | 2,96 |
| Veri okuma / yazma | 1.693 / 147 | 1.472 / 147 | 254 / 76 | 254 / 76 | 254 / 76 |
| Komut belleği okuma | 10.924 | 6.455 | 906 | 894 | 905 |
| Program / veri alanı (bayt) | 448 / 2.152 | 608 / 1.124 | 568 / 1.516 | 928 / 1.516 | 824 / 1.240 |
| Aktarılan veri (bayt) | 9.048 | 7.136 | 2.372 | 2.372 | 2.096 |
| Dallanma (alınan) | 3.474 (1.906) | 2.138 (730) | 218 (41) | 217 (30) | 218 (32) |
| Öngetirme isabeti / atılan | 0 / 0 | 4.994 / 730 | 823 / 41 | 833 / 30 | 840 / 32 |

## Belirlenimci geçiş çıkarma deneyi

Mod B'de bir geçiş kapatılınca işlemci döngüsündeki artış (10 sabit senaryo):

| Kapatılan geçiş | Yavaşlama | Uygulandığı yer (10 senaryo toplamı) |
|---|---:|---:|
| Koşullu seçim (CMIN) | %3,4 | 20 |
| Ölçekli indeks (LDX/STX) | %28,0 | 190 |
| Bit testi (BTEST) | %0,9 | 10 |
| Kaynaşık dallanma (CBxx) | %40,6 | 140 |
| Gereksiz yazmaç işlemi | %0,0 | 0 |
| Ölü komut silme | %0,0 | 0 |
| Döngü ters çevirme | %15,4 | 50 |

Gereksiz yazmaç işlemi ve ölü komut silme **genel amaçlı** geçişlerdir: park programında uygulanacak yer bulmazlar; otomatik testlerde elle yazılmış programlarla doğrulanırlar.

## Geçerlilik sınırları

- Senaryolar sentetiktir. Sonuçlar bu senaryo üreticisi ve bu döngü modeli için geçerlidir.
- Özel komutlar gerçek bir donanımda saat periyodunu uzatabilir (örneğin LDX'in kaydırıcı + toplayıcı yolu, CMIN'in iki yazma kapısı). Bu modellenmemiştir; döngü kazancı doğrudan donanım hızlanması değildir.
- B → C ve A → E hızlanmalarının büyük bölümü algoritmadandır (erken duran arama); mimariye atfedilemez.
- Ana bilgisayar süreleri simülatörün ve hazırlık adımlarının bu bilgisayardaki maliyetidir; ParkISA'nın hızını göstermez.
