# ParkISA Mimarisi

ParkISA sıfırdan icat edilmiş bir fikir değildir: sabit uzunluklu komut, yükle-sakla düzeni ve sıfır yazmacı gibi RISC ilkelerini kullanır. Kodlama, özel komutlar, iki yapılandırma ve döngü modeli bu proje için tasarlanmıştır. İşlemci bir **yazılım simülasyonudur**; fiziksel donanım değildir.

## Programcının gördüğü durum

| Öğe | Tanım |
|---|---|
| Yazmaçlar | R0–R15, 32 bit. R0 her zaman 0 okunur, yazma yok sayılır |
| PC | Yürütülen komutun bayt adresi, 4'ün katı |
| IR | Getirilmiş 32 bitlik komut |
| Bayraklar | Z, N, V; **yalnızca `CMP`** yazar |
| Sayılar | İkiye tümleyen, 32 bit; taşma sarılır |
| Bayt sırası | Little-endian; yalnızca hizalı 32 bit erişim |

Çağrı yığını, kesme ve ayrıcalık düzeyi yoktur. Giriş/çıkış bellek üzerindendir: ana bilgisayar girdiyi veri belleğine yükler, HALT sonrasında `OUT` alanını okur.

## İki yapılandırma

| Özellik | Base (Mod A) | Enhanced (Mod B, C) |
|---|---|---|
| Bellek | 64 KB tümleşik, tek kapı; veri 0x2000'den başlar | 16 KB komut + 64 KB veri, ayrı kapılar |
| Öngetirme | yok | tek kelimelik tampon |
| Komutlar | 24 | 24 + 8 özel |
| Özel donanım | – | ×4 ölçekli adres, kaynaşık dallanma kararı, CMIN'in ikinci yazma döngüsü |

**Neden tek kelimelik öngetirme?** Çok döngülü işlemcide komut belleği, getirme dışındaki döngülerde boş durur. Sıradaki komutu mevcut komutun son döngüsünde almak, boru hattının tehlike denetimini gerektirmeden getirme döngüsünü örter.

**Neden ayrı bellek?** Tek kapılı bellekte `STORE`'un bellek döngüsü aynı zamanda son döngüsüdür ve öngetirme yapılamaz. Ayrıca program ile veri paralel yüklenebilir. Ölçülen katkı küçüktür (bkz. [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md)).

## Yürütme aşamaları

| Aşama | Döngü | İş |
|---|---:|---|
| FETCH | 1, öngetirme isabetinde 0 | IR ← KomutBelleği[PC] ya da tampon |
| DECODE | 1 | İşlem kodu kontrol kelimesini seçer |
| OPREAD | DECODE ile aynı | A ve B mandallarına yazmaç okunur |
| EXEC | 1 | ALU, bayrak, dallanma kararı, hedef adres |
| MEM | 1 | Veri belleği okuma/yazma |
| WB, WB2 | 1'er | Yazmaç yazma; WB2 yalnızca CMIN |
| PCUPD | son döngü ile aynı | PC ← PC+4 ya da hedef; öngetirme |

### Komut maliyetleri (öngetirmesiz)

| Komutlar | Döngü |
|---|---:|
| NOP, HALT | 2 |
| CMP, JMP, Bxx, CBxx | 3 |
| ALU, anlık, MOV, LDI, BTEST, STORE, STX | 4 |
| LOAD, LDX | 5 |
| CMIN | 3 (güncelleme yok) / 5 (güncelleme var) |

Öngetirme isabetinde maliyet bir azalır. Alınan dallanma tamponu boşaltır, bir sonraki komut tam maliyet öder.

CMIN, iki yazmaç yazdığı için iki yazma döngüsü harcar. Üçüncü kaynağını (rs2), ilk yazma döngüsünde boşta olan okuma kapısından okur. Böylece yazmaç öbeği iki okuma, bir yazma kapısında kalır.

### Yükleme maliyeti

Her kapı döngüde bir kelime yükler. Base: kod + veri (tek kapı, sırayla). Enhanced: max(kod, veri) (iki kapı, paralel). **Toplam döngü = işlemci döngüsü + yükleme döngüsü** (+ Mod C'de hata veren bir denemeden sonra güvenli stratejiye dönülürse, başarısız denemenin döngüleri). Bu kural öğrenilmiş döngü açma kararını da belirler: Enhanced'de program veri alanından küçük kaldıkça büyümesi yükleme süresini artırmaz (`loadCycles`, `pipeline.cpp`; testler: "yükleme maliyeti").

## Veri yolu

Üç ayrı yol vardır; arayüzde renkle ayrılır.

- **Veri yolu:** bellek → IR; yazmaç öbeği → A/B → ALU; ALU veya bellek → WBMUX → yazmaç öbeği; B → veri belleği (STORE).
- **Adres yolu:** PC → komut belleği; ALU → veri belleği; PC+4 ve dallanma toplayıcısı → PCMUX → PC; IR'nin yazmaç numarası alanları → yazmaç öbeği.
- **Kontrol yolu:** çözücü → kontrol birimi → çoklayıcılar, yazma izinleri, ALU işlemi.

| Çoklayıcı | Sinyal | Seçenekler |
|---|---|---|
| A girişi | ALUSrcA | A, A×4 (yalnızca LDX/STX), kullanılmıyor (LDI, JMP, HALT...) |
| B girişi | ALUSrcB | B, imm18, kullanılmıyor |

Bir komut bir ALU girişini kullanmıyorsa (örneğin LDI yalnızca imm18'i geçirir) o giriş için ALUSrc "–" gösterilir ve mikro işlem kaydında değeri 0'dır; A mandalındaki eski değer etkin bir işlenen gibi görünmez.
| Geri yazma | WBSel | ALU, MEM, REGA (CMIN değeri), REGC (CMIN etiketi) |
| PC | PCSrc | PC+4, HEDEF |

## Kontrol birimi

`isa.cpp` içindeki tabloda her işlem kodunun bir **kontrol kelimesi** (`ControlWord`) vardır. `ControlUnit::next` sıradaki aşamayı, `ControlUnit::signals` o aşamanın sinyallerini üretir. `CPU::microStep` mnemonik adına değil bu sinyallere göre davranır. Yeni bir ALU komutu eklemek için tabloya satır eklemek çoğu zaman yeterlidir.

Sinyaller: IRWrite, RegRead, ALUEnable, ALUSrcA, ALUSrcB, ALUOp, FlagWrite, Branch, Jump, MemRead, MemWrite, RegWrite, WBSel, PCWrite, PCSrc.

### Örnek: `LOAD R1, [R0+8192]` (Base, adres 0)

| Döngü | Aşama | Etkin sinyaller | Olan |
|---:|---|---|---|
| 1 | FETCH | IRWrite | IR ← 0x40402000 |
| 2 | DECODE, OPREAD | RegRead | A ← R0 = 0 |
| 3 | EXEC | ALUSrcB=IMM, ALUOp=ADD | adres = 0 + 8192 = 0x2000 |
| 4 | MEM | MemRead | MDR ← Bellek[0x2000] |
| 5 | WB, PCUPD | RegWrite, WBSel=MEM, PCWrite | R1 ← MDR, PC ← 4 |

## Hata durumları

Tanımsız işlem kodu, Base'de özel komut, sıfır olmayan ayrılmış bit, hizasız veya sınır dışı erişim, Base'de program alanına yazma: işlemci hata iletisiyle durur. `CPU::run` komut sınırı sonsuz döngüyü keser. `reset` yazmaçları, bayrakları, PC'yi, tamponu ve sayaçları temizler, belleği korur. Park programı için komut sınırı problemin boyutundan hesaplanır (`instructionBudget`); doğru program buna ulaşmaz, hatalı bir program hızla durur ve hata olarak raporlanır.

## İşaretli karşılaştırma ve taşma

`CMP` ve kaynaşık dallanmalar `ra − rb` farkını hesaplar. Z = sonuç sıfır, N = sonucun işaret biti, V = işaretli taşma. Taşma olabileceği için "küçüktür" N değil **N ≠ V**, "büyük eşittir" **N = V** ile karar verilir. Örnek: `INT32_MIN − 1` taşar, sonuç pozitif görünür (N = 0, V = 1); N = V yanlış olduğundan BGE ve CBGE alınmaz, BLT ve CBLT alınır. Testler bütün koşulları INT32_MIN, INT32_MIN+1, −1, 0, 1, INT32_MAX−1, INT32_MAX çiftleriyle sınar.

## Modelin kapsamadıkları

Önbellek, boru hattı, kesme, kayan nokta ve bayt erişimi yoktur. Bellek gecikmesi sabit bir döngüdür. Özel donanımın **alan, güç ve saat periyodu bedeli modellenmemiştir**; örneğin `A×4 + imm` yolu gerçek bir devrede kritik yolu uzatabilir.

Kaynak: `src/architecture/` içindeki `isa`, `components.h`, `control_unit`, `cpu`. Testler: `tests/test_cpu.cpp`.
