# Gereksinim Uygunluk Matrisi

Testler: `test.bat`. Son çalıştırma: 66/66 test, 478.888/478.888 denetim başarılı; mutasyon testinde 54/54 mutant (özgün 45 dahil) denetim başarısızlığıyla yakalandı, zaman aşımı 0. Mutasyon testi ve bütün sayılar: [../ParkFlow_Final_Validation.md](../ParkFlow_Final_Validation.md).

## A. Derste belirtilen gereksinimler

| # | Gereksinim | Durum |
|---:|---|---|
| 1 | Bilinen mimari ilkelerinden başlayıp kendi mimarisini geliştirmek | Karşılandı |
| 2 | Kendi komutlarını eklemek ve mimariyi iyileştirmek | Karşılandı |
| 3 | Veri yolu ve kontrol yolunu göstermek | Karşılandı |
| 4 | Uygulama kodu, assembly ve verinin işlemciye hazırlanışını iyileştirmek | Karşılandı |
| 5 | Yapay zekânın assembly dönüşümüne ve optimizasyona gerçekten katılması | Karşılandı; ölçülen katkı küçük |
| 6 | Geleneksel ve yapay zekâ destekli yürütmeyi karşılaştırmak | Karşılandı |
| 7 | Assembly ile işlemci arasındaki katmanı iyileştirmek | Karşılandı |
| 8 | Simülasyon ve tam veri akışı (zorunlu) | Karşılandı |
| 9 | Rapor, gösterim ve video | Rapor ve gösterim hazır; **video hazırlanmadı** |

### 1. Kendi mimarisi

- **Kaynak:** `src/architecture/isa.cpp`, `cpu.cpp`; `encode`, `decode`, `CPU::microStep`
- **Arayüz:** Mimari, Komut seti
- **Test:** elle hesaplanmış makine kodları; 20.000 rastgele komutta kodlama-çözme; geçersiz komutlar
- **Kanıt:** 32 komutluk kodlama, iki yapılandırma, belgelenmiş döngü modeli
- **Sınır:** RISC ilkelerine dayanır; tamamen özgün olduğu iddia edilmez

### 2. Özel komutlar

- **Kaynak:** `isa.cpp` kontrol kelimeleri; `control_unit.cpp`, WB2 aşaması
- **Arayüz:** Komut seti → Özel
- **Test:** LDX/STX, CMIN, BTEST, CBxx testleri; Base'de özel komutun reddi
- **Kanıt:** geçiş çıkarma deneyinde CBxx %40,6, LDX/STX %28,0, CMIN %3,4, BTEST %0,9 yavaşlama; taşmalı BGE/CBGE sınır testleri
- **Sınır:** alan ve saat periyodu bedeli modellenmedi

### 3. Veri yolu ve kontrol yolu

- **Kaynak:** `ControlUnit::signals`, `MicroEvent`; `web/js/datapath.js`
- **Arayüz:** Mimari, İşlemci simülasyonu
- **Test:** iz kayıtları gölge modelle birebir karşılaştırılır
- **Kanıt:** çizim yalnızca CPU'nun ürettiği olaylardan boyanır
- **Sınır:** diyagramda yazmaç okuma kapısı seçicileri (PortA, PortB) ayrı kutu değildir

### 4. Veri ve kodun hazırlanması

- **Kaynak:** `DataEngine`, `InstructionEngine`, `parking_program.cpp`
- **Arayüz:** Veri ve komut akışı
- **Test:** paketleme doğruluğu; 128 geçiş birleşimi × 8 strateji
- **Kanıt:** "Orta, %50" senaryosunda aktarılan veri ve program boyutu ([BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md))
- **Sınır:** motorlar yazılımdır, donanım birimi değildir

### 5. Yapay zekâ

- **Kaynak:** `DecisionTree::train`, `decideStrategy` (strateji); `findSites`, `optimizeSites`, `CostTree` (assembly dönüşümü); `makeSplits`, `measureSites`, `trainAndEvaluate`
- **Arayüz:** Yapay zekâ optimizasyonu: "Hangi karar kimden gelir?" tablosu, bölge başına öznitelik, karar yolu, adaylar, beklenen maliyet, önce/sonra assembly; ölçüm yalnızca düğmeyle
- **Test:** elle hesaplanmış öznitelik vektörleri; altın karar tablosu; her adayın 40 senaryo × 8 stratejide referansla eşitliği; yalnızca en iç döngünün açılması; komut belleği sınırı; bozuk model dosyasının reddi; modelsiz güvenli geri dönüş; CSV kümelerinin parmak iziyle ayrıklığı ve tohumdan yeniden üretilmesi
- **Kanıt:** iki model gerçek çalıştırmalardan öğrenildi (2000 senaryo; 156.000 bölge ölçümü, hatalı aday 0). Aynı her şeyle yalnızca dönüşüm kararını değiştiren C → D karşılaştırması 500 görülmemiş senaryoda 1,0030× (411/8/81)
- **Sınır:** katkı küçüktür; kararlar bölge bölge açgözlüdür ve küçük otoparklarda kaybettirebilir (en kötü 0,951×); dallanma yerleşimi modeli tek yapraklıdır (kazanç bulunamadı). Strateji seçici en iyi sabit stratejiye göre %2,1 kazandırır

### 6. Karşılaştırma

- **Kaynak:** `runBenchmark`, `compareProblem`
- **Arayüz:** Performans karşılaştırması
- **Test:** sayaçların tutarlılığı, tekrarlanabilirliği; 600 otopark + 600 düzensiz grafta bütün modların referansla eşitliği
- **Kanıt:** 500 görülmemiş senaryo ve on sabit senaryoda A–F yapılandırmaları; geometrik/aritmetik ortalama, ortanca, kazanç/eşit/kayıp, en kötü durum, çevrimdışı en iyiye kalan pay; katkıların ayrıştırılması
- **Sınır:** senaryolar sentetik; simüle döngüler donanım hızı değildir (özel komutların saat periyodu etkisi modellenmedi); ana bilgisayar süreleri ayrı verilir

### 7. Assembly ile işlemci arası katman

- **Kaynak:** `lowerToBase`, `InstructionEngine::run`, `liveOut`, `assemble`
- **Arayüz:** Assembly; Yapay zekâ → uygulanan dönüşümler
- **Test:** 3000 rastgele programda dönüşüm eşdeğerliği; güvenli olmayan kalıplara dokunulmaması
- **Kanıt:** her dönüşümün öncesi, sonrası ve yürütülme sayısı kaydedilir
- **Sınır:** iki temizlik geçişi (REDUNDANT, DEAD) genel amaçlıdır ve park programında uygulanacak yer bulmaz

### 8. Simülasyon

- **Kaynak:** `SimSession`, `CPU::microStep`; `web/js/sim.js`
- **Arayüz:** İşlemci simülasyonu
- **Test:** mikro işlem, döngü ve komut adımları aynı sona ulaşır; her komutta tek FETCH; adım ve döngü sayısı eşitliği; LDI'de ALU A girişi kullanılmaz; bellek görüntüleyici Base ve Enhanced'de 0x2000'i gösterir; kesme noktası
- **Kanıt:** yazmaç, bellek, sinyal ve sayaçlar CPU nesnesinden okunur
- **Sınır:** döngü düzeyinde davranış modeli; devre düzeyi değil. Sunucu tek bir simülatör oturumu tutar

### 9. Rapor, gösterim, video

[ACADEMIC_REPORT_TR.md](ACADEMIC_REPORT_TR.md) raporu, uygulama gösterimi karşılar. Video öğrenci tarafından çekilmelidir; [STUDENT_GUIDE_TR.md](STUDENT_GUIDE_TR.md) 1., 3., 6. ve 8. bölümleri akış olarak kullanılabilir.

## B. Derste yön olarak önerilenler

| Öneri | Durum |
|---|---|
| Komut ve veriyi ayırmak | Yapıldı: ayrı bellekler ve kapılar. Ölçülen katkı küçük |
| İki işleme motoru | Yapıldı. Biçimi derste tam belirtilmedi; **yorum bize aittir** |
| Veri düzenleme, sıkıştırma | Yapıldı: paketli kenar, yer, doluluk bitleri |
| Komut birleştirme | Yapıldı: CBxx, CMIN, LDX/STX, BTEST |
| Mimariye duyarlı dönüşüm | Yapıldı: yalnızca Enhanced'ın tanıdığı kalıplar |
| Şifreleme | Yapılmadı: zorunlu değil, ölçülebilir yararı yok |

## C. Projenin kendi kararları (ders gereksinimi değildir)

16 yazmaç, 32 bit genişlik, çok döngülü tasarım, döngü maliyetleri, bellek boyutları, otopark problemi, Dijkstra, karar ağaçları, hangi dönüşümlerin öğrenilip hangilerinin kural kalacağı, C++17, web arayüzü.
