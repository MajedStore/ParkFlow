# Veri ve Komut Akışı

Ders gereksinimi iki işleme motorundan söz eder ama biçimini belirtmez. Komut İşleme Motoru ve Veri İşleme Motoru ayrımı **bu projenin yorumudur**.

```
algoritma → IR → geleneksel assembly → [Komut Motoru: 7 geçiş → öğrenilmiş bölge kararları] → assembler → komut belleği ┐
                                                                                  ├→ CPU → OUT, path
otopark durumu ─────────────────────→ [Veri Motoru] ──────────→ veri belleği ─────┘
```

İkisi de ana bilgisayarda çalışan C++ kodudur; işlemcinin donanım birimi değildir. Süreleri simüle döngülere eklenmez, ayrıca mikrosaniye olarak ölçülür.

## Komut İşleme Motoru

Sınıf: `InstructionEngine`. Girdi yalnızca Base komutlarından oluşan geçerli bir programdır.

| Geçiş | Önce | Sonra | Güvenlik koşulu |
|---|---|---|---|
| CMIN | CMP, BGE, MOV, MOV | CMIN | araya giren etiket yok, bayraklar sonra kullanılmıyor |
| INDEX | SHLI t,i,2 + LOAD/STORE | LDX/STX | geçici t sonra kullanılmıyor |
| BTEST | SHR + ANDI 1 | BTEST | ara değer sonra kullanılmıyor |
| FUSE | CMP + Bxx | CBxx | bayraklar sonra kullanılmıyor |
| LOOP | baştan sınamalı döngü | sondan sınamalı döngü | döngü koşulu kaynaşık dallanma |
| REDUNDANT | aynı sabiti yeniden yükleme, kendine MOV | silinir | değer zaten yazmaçta |
| DEAD | sonucu okunmayan komut | silinir | yan etkisi yok |

"Sonra kullanılmıyor" bilgisi canlılık çözümlemesinden (`liveOut`) gelir. HALT'ta bütün yazmaçlar ölü sayılır, çünkü programın çıktısı bellektedir. Uygulanan her dönüşüm, önceki ve sonraki komutlarla birlikte `Transform` kaydına yazılır; arayüzdeki liste bu kayıttır.

REDUNDANT ve DEAD **genel amaçlı** geçişlerdir ve park programında hiç uygulanmaz: üretilen kod bu tür komut içermez. Elle yazılmış programlarda testlerle doğrulanmışlardır; park programındaki ölçülen katkıları **sıfırdır**.

### Öğrenilmiş bölge kararları

Yedi geçişten sonra `optimizeSites` (`learned_optimizer.cpp`) döngü ve dallanma bölgelerini bulur. Her bölge için geçerli adaylar belirlenimci olarak üretilir (döngü: 1×, 2×, 4× açma; dallanma: satır içi, program sonuna taşıma), çalıştırmadan önce 12 öznitelik çıkarılır, öğrenilmiş maliyet ağacı en düşük beklenen maliyetli **geçerli** adayı seçer ve aday uygulanır. Mod B bu adımda eğitimden seçilmiş sabit kuralı, Mod C öğrenilmiş modeli kullanır. Güvenlik denetimleri (tek girişli en iç döngü, etiketsiz blok, 4096 kelimelik komut belleği sınırı) modelden önce uygulanır; model geçersiz bir adayı seçemez. Ayrıntı: [AI_OPTIMIZATION.md](AI_OPTIMIZATION.md).

## Veri İşleme Motoru

Sınıf: `DataEngine`.

| Bilgi | Geleneksel (Mod A) | Gelişmiş (Mod B, C) |
|---|---|---|
| Kenar | `edgeTo`, `edgeW` ve kapalılık: ayrı kelimeler | tek kelime: `[31:16]` uzunluk (0 = kapalı), `[15:0]` hedef |
| Yer | düğüm ve mesafe: ayrı diziler | `spInfo`, iki biçim: TAM aramada `[31:16]` giriş mesafesi, `[15:0]` düğüm; SINIRLI aramada `[31:10]` giriş mesafesi, `[9:0]` yer numarası (düğüme göre sıralı listede doğrudan karşılaştırma anahtarı olarak kullanılır) |
| Doluluk | yer başına bir kelime | BIT: 32 yer/kelime; KELIME: yer başına bir kelime |
| Yer sırası | yer numarası | SINIRLI aramada düğüme göre sıralı |

İşlemci paketli biçimi doğrudan okur; ayrı bir açma aşaması yoktur. Uzunluğu SHRI, düğümü ANDI, doluluk bitini BTEST ayırır. Bit haritası ek bir kazanç sağlar: kelime sıfırsa 32 dolu yer tek sınamayla atlanır.

Şifreleme eklenmemiştir: zorunlu değildir ve bu problemde ölçülebilir bir yararı yoktur.

## Aktarım

Her kapı döngüde bir kelime taşır. "Orta, %50 rastgele" senaryosunda aktarılan toplam veri ve yükleme döngüsü [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md) içindedir.

Sınırlar: en fazla 1024 düğüm ve 1024 yer; yol parçası uzunluğu 1–32767; bütün parçaların toplamı 131071'den küçük (mesafeler `LDI` ile yüklenebilen aralıkta kalsın diye). Ayrıca problemin bütün bellek ayak izi (girdi, `dist`/`vis`/`prev`/`path` çalışma alanları, `OUT`) Base'in 0x2000 sonrası veri alanına (14.336 kelime) sığmalıdır; kurulan her görüntünün bitiş adresi de veri belleğine ve 18 bitlik adres sabitine sığmalıdır (`checkFits`). `DataEngine::checkProblem` geçersiz ya da sığmayan girdiyi, öznitelik çıkarılmadan ve program çalıştırılmadan **önce** reddeder.

Arayüz: Veri ve komut akışı. Testler: `tests/tests.cpp`, Optimizasyon bölümü.
