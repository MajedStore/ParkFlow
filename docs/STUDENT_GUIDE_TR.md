# Öğrenci Rehberi

Amaç: projeyi ezberlemeden, her adımını kendi sözlerinizle açıklayabilmek. Sıra önemlidir; her bölüm bir öncekine dayanır.

## 1. Çalıştırın ve bakın (20 dk)

1. `start.bat` ile arayüzü açın, **Otopark** sayfasında "1. girişten araç" düğmesine basın.
2. "Son yer ataması" kutusundaki döngü sayısını not edin.
3. Aynı durumu Mod A, B ve C'de deneyin. Yer aynı kurala göre seçilir, döngü sayısı değişir.
4. "Bu hesabı işlemcide adım adım izle" bağlantısına tıklayın.

**Kendinize sorun:** Seçilen yer neden haritada en yakın görünen yer olmayabilir?

## 2. Kaynak dosyaları okuma sırası

| Sıra | Dosya | Neye bakmalı? |
|---:|---|---|
| 1 | `programs/toplam.pasm` | Assembly neye benziyor |
| 2 | `src/architecture/isa.h`, `isa.cpp` | Biçimler, `encode`, `decode`, kontrol kelimeleri |
| 3 | `src/architecture/components.h` | ALU, yazmaç öbeği, bellek |
| 4 | `src/architecture/control_unit.cpp` | Aşama sırası ve sinyaller |
| 5 | `src/architecture/cpu.cpp` | `microStep`: işlemcinin kalbi |
| 6 | `src/assembly/assembler.cpp` | İki geçişli çeviri, etiketler |
| 7 | `src/assembly/parking_program.cpp` | Dijkstra'nın komutlara dönüşmesi |
| 8 | `src/optimization/data_engine.cpp` | Bellek düzeni ve paketleme |
| 9 | `src/optimization/instruction_engine.cpp` | Kalıp eşleme, `liveOut` |
| 10 | `src/optimization/ai_optimizer.cpp` | Strateji öznitelikleri, ağaç, karar |
| 11 | `src/optimization/learned_optimizer.cpp` | Bölgeler, adaylar, öğrenilmiş dönüşüm kararı |
| 12 | `src/simulation/pipeline.cpp` | Bütün parçaların birleştiği yer |
| 13 | `tests/test_cpu.cpp`, `tests/test_final.cpp` | Her kuralın küçük örneği; elle hesaplanmış öznitelikler |

Sunucu ve arayüz (`src/server`, `web`) en sona kalabilir; mimari açısından gerekli değildir.

## 3. Elle yürütme 1: Base'de toplama

`programs/toplam.pasm`, 1'den 5'e kadar toplar.

```
0000  3C400000  LDI  R1, 0
0004  3C800001  LDI  R2, 1
0008  3CC00005  LDI  R3, 5
000C  08448000  dongu: ADD  R1, R1, R2
0010  28880001  ADDI R2, R2, 1
0014  480C8000  CMP  R3, R2
0018  5FFFFFFC  BGE  dongu
001C  3D002000  LDI  R4, 0x2000
0020  44500000  STORE R1, [R4]
0024  04000000  HALT
```

| Tur | R1 (ADD sonrası) | R2 (ADDI sonrası) | CMP R3, R2 | BGE |
|---:|---:|---:|---|---|
| 1 | 1 | 2 | 5−2 = 3, N=0 | alınır |
| 2 | 3 | 3 | 2 | alınır |
| 3 | 6 | 4 | 1 | alınır |
| 4 | 10 | 5 | 0, Z=1 | alınır |
| 5 | 15 | 6 | −1, N=1 | alınmaz |

**Döngü hesabı:** üç LDI 3×4 = 12. Bir tur 4+4+3+3 = 14, beş tur 70. Sonra LDI 4, STORE 4, HALT 2. Toplam **92**. Yürütülen komut 3 + 20 + 3 = 26.

Doğrulama: İşlemci simülasyonu → Kendi assembly programını dene → "1…5 toplamı" → Birleştir ve yükle → Sonuna kadar. Sayaçta 92 görmelisiniz. **Bellek** kutusunda adres `0x2000` açıktır: Base'de de Enhanced'de de orada 15 görünür ve "erişilen adresler" listesinde yalnızca 0x2000 vardır. (Enhanced'de veri belleği ayrıdır ve 0'dan başlar; bu program yine de 0x2000'e yazar ve görüntüleyici o adresi gösterir.)

## 4. Elle yürütme 2: Enhanced'da en küçük eleman

`programs/enkucuk.pasm` belleğe 9, 4, 7, 2 yazar, sonra en küçüğü arar. Öngetirme isabetinde her komut bir döngü kısalır; ilk komut ve alınan dallanmadan sonraki komut tam maliyet öder.

Hazırlık 12 komuttur: 8 LDI (ilki 4, diğerleri 3) ve 4 STORE (3'er). 4 + 11×3 = 37 döngü.

| Tur | LDX | CMIN | ADDI | CBLT | Tur | R5, R6 |
|---:|---:|---:|---:|---:|---:|---|
| 1 (9) | 4 | 4, günceller | 3 | 2 | 13 | 9, 0 |
| 2 (4) | 5 | 4, günceller | 3 | 2 | 14 | 4, 1 |
| 3 (7) | 5 | 2, güncellemez | 3 | 2 | 12 | 4, 1 |
| 4 (2) | 5 | 4, günceller | 3 | 2 | 14 | 2, 3 |

Döngü 53. Son üç komut 3 + 3 + 1 = 7. Toplam 37 + 53 + 7 = **97**. Simülatörde aynı sayıyı görürsünüz.

## 5. Elle yürütme 3: Dijkstra ve yer seçimi

Dört düğüm, kaynak 0. Yollar: 0–1 (4), 0–2 (1), 2–1 (2), 1–3 (5). Yerler: P1 düğüm 3'te (giriş 1), P2 düğüm 1'de (giriş 3), P3 düğüm 2'de (giriş 4) ama **dolu**.

| Adım | Kesinleşen | dist[0] | dist[1] | dist[2] | dist[3] |
|---:|---|---:|---:|---:|---:|
| 0 | – | 0 | ∞ | ∞ | ∞ |
| 1 | 0 | 0 | 4 | 1 | ∞ |
| 2 | 2 | 0 | **3** | 1 | ∞ |
| 3 | 1 | 0 | 3 | 1 | 8 |
| 4 | 3 | 0 | 3 | 1 | 8 |

P1 = 8 + 1 = 9, P2 = 3 + 3 = 6. P3 dolu olduğu için adaydan çıkar (boş olsaydı 5 ile kazanırdı). Sonuç **P2, 6 m**, rota 0 → 2 → 1. Doğrudan 0–1 yolu daha uzundur.

Bu örnek otomatik testlerde üç modda da çalıştırılır ("elle çözülen örnek").

**SINIRLI arama neden doğru?** Dijkstra düğümleri artan mesafeyle kesinleştirir. Sıradaki düğümün mesafesi eldeki en iyi yerden küçük değilse, girişi en az 1 m olan hiçbir sonraki yer daha iyi olamaz. Burada adım 3'ten sonra en iyi 6, sıradaki düğüm 8: arama durur.

## 6. Yapay zekâ assembly'yi nasıl değiştirir? (gerçek örnek)

Senaryo "Orta, %90 dolu" (28 düğüm, 72 yer), strateji `SINIRLI-KELIME-X4`. Belirlenimci geçişlerden sonra yer tarama döngüsü şöyledir (`yerler_govde`):

```
yerler_govde:
    LDX  R11, [R9*4+764]      ; doluluk[i]
    CBNE R11, R0, yer_ileri   ; doluysa atla
    LDX  R11, [R9*4+476]      ; spInfo[i] = mesafe<<10 | yer
    ADD  R11, R12, R11        ; + düğüm mesafesi
    CMIN R7, R11, R8, R5      ; daha iyiyse en iyiyi güncelle
min4:
yer_ileri:
    ADDI R9, R9, 1
    CBLT R9, R10, yerler_govde
```

**1. Adaylar** (belirlenimci üretilir, üçü de geçerli): açma yok, 2× açma, 4× açma. 4× açmada gövde dört kez kopyalanır; kopyalar arasına ters çıkış denetimi konur ve etiketler yeniden adlandırılır:

```
    ...ilk kopya...
yer_ileri:
    ADDI R9, R9, 1
    CBGE R9, R10, yerler_govde_cikis   ; kopyalar arası çıkış denetimi
yerler_govde_k1:
    LDX  R11, [R9*4+764]
    CBNE R11, R0, yer_ileri_k1
    ...
yer_ileri_k3:
    ADDI R9, R9, 1
    CBLT R9, R10, yerler_govde
```

**2. Öznitelikler** (çalıştırmadan önce): görev = yer taraması, gövde 6 komut, **yükleme payı = 97 kelime** (veri 263 − kod 166), N = 28, S = 72, boş oran 0,097, sınırlı arama = 1...

**3. Karar yolu:** `yükleme payı = 97 > 18,5` → 54.041 eğitim örneğinin yaprağı. Beklenen göreli maliyet: 1× **1,00623**, 2× **1,00210**, 4× **1,00011**. Model **4×** seçer; sabit kural (eğitimde bu görev için ortalama en iyi) 2× seçerdi.

**4. Neden?** Enhanced'de yükleme max(kod, veri) döngüdür. Kod veri alanından 97 kelime küçük olduğu için 4× açmanın eklediği 21 kelime yükleme süresini **hiç** değiştirmez; açma yalnızca dallanma ve öngetirme atımını azaltır.

**5. Ölçülen etki** (yalnızca bu bölge değiştirilerek, diğerleri dönüşümsüz): 1× 13.965, 2× 13.933, 4× **13.917** toplam döngü; yükleme her üçünde 263. Bütün bölgelerde modelin kararlarıyla program 13.716 döngüde, sabit kuralla 13.825 döngüde biter (C → D %0,8).

**Dürüst not:** Aynı senaryoda `yer_ileri` bloğunu dışarı taşımak tek başına ölçüldüğünde 13.911 döngü verir, yani küçük bir kazançtır. Dallanma modeli tek yapraklı olduğu için bunu bilemez ve satır içi tutar. Bu ayrıntıların hepsi **Yapay zekâ** sayfasında görülür; "Tüm adayları ölç (analiz)" düğmesi ölçümleri yalnızca istendiğinde çalıştırır.

**Kim neye karar verir?** Döngü açma miktarı ve dallanma yerleşimi: öğrenilmiş model. CMIN/LDX/BTEST/kaynaşık dallanma: her zaman, kural. Bir adayın uygulanıp uygulanamayacağı (tek girişli en iç döngü mü, komut belleğine sığıyor mu): kural; model bunu değiştiremez.

## 7. Testler ve hata ekleme

- `test.bat` 66 testi çalıştırır (yaklaşık 45 saniye). Bir grubu seçmek için: `build\tests.exe Komut`.
- Her testin süre bütçesi vardır (varsayılan 120 s). Aşılırsa "ZAMAN ASIMI", testin adı ve son denetimin dosya:satır bilgisi yazılır ve çıkış kodu 3 olur.
- `tests/test_final.cpp` içindeki **altın karar tablosu**, on sabit senaryoda modelin seçtiği strateji ve bölge kararlarını sabitler. Modeli yeniden eğitirseniz (`build\parkflow.exe train`) tablo değişebilir; test hangi satırın değiştiğini yazar. Yeni değerleri ancak değişikliğin bilerek yapıldığından eminseniz tabloya yazın.
- Mutasyon testi: `python tools\mutation_test.py --jobs 6`. Betik projeyi geçici bir klasöre kopyalar, her mutant için tek bir satırı değiştirir, derler ve testleri çalıştırır; asıl dosyalara dokunmaz. Sonuç `data\mutation_results.json` dosyasına yazılır. Zaman aşımına uğrayan mutant "yakalandı" sayılmaz, ayrıca raporlanır.

## 8. Deneyin

1. Simülatörde Mod A'yı yükleyin, "Sonraki döngü" ile ilk LOAD'u izleyin. Beş döngüde hangi kutular yanıyor?
2. `CMP` satırına kesme noktası koyun, bayrakların ne zaman değiştiğini görün.
3. Aynı algoritma satırını Assembly sayfasında Mod A ve C'de karşılaştırın.
4. `enkucuk.pasm` içindeki 2'yi 11 yapın; döngü sayısını önce hesaplayın, sonra ölçün. (Yanıt: 95)
5. Otoparkı %100 doldurup bir araç gönderin; araç bekleme kuyruğuna girer. Yapay zekâ sayfasında hangi strateji seçildi, neden?
6. Simülatörde LDI'yi adım adım izleyin: EXEC aşamasında ALUSrcA neden "–"?
7. Yapay zekâ sayfasında "Tüm adayları ölç (analiz)" düğmesine basın; modelin seçtiği aday ölçümde gerçekten en iyi mi?

Not: simülatör sunucuda tek bir oturum tutar; iki sekmeden aynı anda kullanılırsa ikisi aynı işlemciyi görür.

## 9. Sunumda gelebilecek sorular

**Bu RISC-V mi?** Hayır. RISC ilkelerini kullanır, ama kodlaması, özel komutları ve döngü modeli bu projeye aittir. Tamamen özgün bir mimari akımı olduğunu da iddia etmeyiz.

**Yapay zekâ nerede?** İki yerde: (1) hangi programın ve veri düzeninin üretileceğini seçen strateji ağacında, (2) assembly dönüştürülürken her döngünün kaç kat açılacağına ve kısa dallanma bloklarının yerine karar veren maliyet ağaçlarında. İkisi de gerçek ParkISA ölçümlerinden öğrenilmiştir. Yolu yapay zekâ bulmaz; yolu Dijkstra bulur.

**Yapay zekâ ne kadar kazandırıyor?** Dürüst yanıt: az. Aynı strateji ve aynı geçişlerle, yalnızca komut kararlarını modele bırakmak 500 test senaryosunda %0,30 kazandırır (411 kazanç, 81 kayıp, en kötü %4,9 kayıp). Strateji seçimi bunun üzerine %2,1 ekler. B → C'deki büyük fark (2,77×) erken duran aramadan gelir; bu yapay zekâ değil, algoritmadır.

**Neden bazı kararlar yapay zekâya verilmedi?** CMIN veya kaynaşık dallanma gibi dönüşümler güvenlik koşulu sağlandığında her zaman kazandırır; öğrenilecek bir ödünleşim yoktur. Model yalnızca sonucun senaryoya göre değiştiği yerde karar verir.

**Algoritma gerçekten işlemcide mi çalışıyor?** Evet. Sonuç veri belleğindeki OUT alanından okunur. C++ referansı yalnızca karşılaştırma içindir. Mutasyon testinde işlemciye bilerek hata konduğunda (örneğin CMIN koşulu ters çevrildiğinde) testler başarısız olmuştur.

**Neden boru hattı yok?** Her komutun aşamalarını tek tek gösterebilmek için çok döngülü tasarım seçildi. Öngetirme, boru hattının en basit parçasıdır.

**CMIN hile mi?** Bir karşılaştırma ve iki kopyalama yapar. Döngüyü, belleği ve Dijkstra'yı program yürütür.

## 10. Sözlük

| Türkçe | İngilizce | Kısa anlam |
|---|---|---|
| Komut seti mimarisi | Instruction set architecture (ISA) | Yazılımla donanım arasındaki sözleşme |
| Veri yolu | Data path | Değerlerin geçtiği birimler ve hatlar |
| Kontrol yolu | Control path | Veri yolunu yöneten sinyaller |
| Yazmaç öbeği | Register file | İşlemci içindeki hızlı saklama |
| Program sayacı | Program counter (PC) | Sıradaki komutun adresi |
| Komut yazmacı | Instruction register (IR) | Getirilmiş komut |
| İşlem kodu | Opcode | Komutun türünü seçen bitler |
| İşlenen | Operand | Komutun girdisi |
| Anlık değer | Immediate | Komutun içindeki sabit |
| Çözücü | Decoder | Komut alanlarını ayıran birim |
| Çoklayıcı | Multiplexer | Girişlerden birini seçen devre |
| Geri yazma | Write-back | Sonucu yazmaca yazma |
| Mikro işlem | Micro-operation | Bir aşamada yapılan iş |
| Saat döngüsü | Clock cycle | Zaman birimi |
| Komut başına döngü | Cycles per instruction (CPI) | Döngü ÷ yürütülen komut |
| Öngetirme | Prefetch | Komutu gerekmeden önce alma |
| Kaynaşık komut | Fused instruction | İki işi birleştiren komut |
| Tümleşik bellek | Unified (von Neumann) memory | Komut ve veri aynı bellekte |
| Ayrı bellek | Harvard memory | Komut ve veri ayrı kapılarda |
| Canlılık çözümlemesi | Liveness analysis | Değer sonra okunacak mı? |
| Döngü açma | Loop unrolling | Gövdeyi çoğaltıp dallanmayı azaltma |
| Mutasyon testi | Mutation testing | Koda bilerek hata koyup testlerin yakalayıp yakalamadığına bakma |
| Parmak izi | Fingerprint | Senaryonun kanonik özeti; kümeler arası tekrarı önler |
| Ara gösterim | Intermediate representation (IR) | Algoritma ile assembly arası biçim |
| Karar ağacı | Decision tree | Eşiklerle ayıran öğrenilmiş model |
| Öznitelik | Feature | Modelin girdisi |
| Eğitim / test kümesi | Training / test set | Öğrenme / tarafsız ölçüm verisi |
| Geometrik ortalama | Geometric mean | Oranları özetlemek için uygun ortalama |

"IR" iki anlamda geçer: işlemcide komut yazmacı, derleme tarafında ara gösterim.
