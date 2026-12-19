# Yapay Zekâ Destekli Optimizasyon

Yapay zekâ ParkFlow'da **iki ayrı yerde** karar verir. İkisi de bu bilgisayarda, gerçek ParkISA çalıştırmalarından öğrenilmiş küçük karar ağaçlarıdır. Dış bir model, servis, LLM ya da ML kütüphanesi kullanılmaz. Kararlar her zaman program çalıştırılmadan **önce**, yalnızca o anda bilinen özniteliklerden verilir.

| Karar | Veren | Neden |
|---|---|---|
| **1. Strateji seçimi**: arama türü, doluluk düzeni, tarama açma | öğrenilmiş karar ağacı (`DecisionTree`) | En iyi strateji senaryoya göre değişir |
| **2. Assembly dönüşümü**: en iç döngüyü 1/2/4 kat açma; kısa dallanma bloğunu satır içinde ya da program sonunda tutma | öğrenilmiş iki maliyet ağacı (`InstructionModel`) | Açma yürütülen komutu azaltır ama programı büyütür; Harvard yüklemesi max(kod, veri) olduğundan sonuç senaryoya göre artı ya da eksidir |
| CMIN, LDX/STX, BTEST, kaynaşık dallanma, döngü ters çevirme | belirlenimci kural | Güvenlik koşulu sağlandığında her zaman kazandırır |
| Gereksiz yazmaç işlemi, ölü komut silme | belirlenimci kural (genel amaçlı) | Park programında uygulanacak yer bulmaz; elle yazılan programlar için tutulur |
| Bağımlılık, canlılık, dallanma hedefi, bellek ve komut belleği sınırı; strateji uygunluğu | belirlenimci kural | Model bu denetimleri atlayamaz; geçersiz bir aday seçilemez |

Her iki rolde de model yanlış seçerse sonuç **doğru kalır**; yalnızca döngü sayısı artar. Bu, testlerle ve her çalıştırmada referans çözümle karşılaştırılarak doğrulanır.

## Rol 1: Strateji seçimi

Üç ikili seçim sekiz strateji verir:

| Seçim | 0 | 1 |
|---|---|---|
| Arama | **TAM**: bütün düğümler kesinleşir, sonra yerler taranır | **SINIRLI**: yerler düğüm kesinleşince denetlenir; daha iyisi olamayınca durur |
| Doluluk | **KELIME**: yer başına bir kelime | **BIT**: 32 yer/kelime, BTEST ile okunur |
| Tarama döngüsü | **X1**: açılmamış | **X4**: dört kat açılmış |

**Öznitelikler (8):** düğüm sayısı, yer sayısı, ortalama derece, boş yer oranı, boş yer sayısı, kapalı kenar oranı, düğüm başına yer, tahmini arama derinliği (girişe Manhattan uzaklığı en yakın boş yerden küçük olan düğümlerin oranı). Son öznitelik yalnızca bir ipucudur; yer seçimini ve rotayı etkilemez.

**Model:** çok çıktılı, maliyete duyarlı karar ağacı. Yaprakta sekiz stratejinin ortalama göreli maliyeti durur; en düşük olan seçilir. Bölme ölçütü: iki tarafta en iyi tek stratejinin toplam göreli maliyeti **artı** `0,05 × log(maliyet / iş ölçeği)` değerinin ortalama varyansı (`ai_optimizer.cpp`, `Stat::loss`). Varyans terimi, yaprağın döngü tahminini de kararlı tutar.

**Çalışma anı:** `decideStrategy` öznitelik çıkarır → ağaçta iner → göreli maliyete göre sıralar → uygun olan ilk stratejiyi alır. Adaylar denenmez. SINIRLI arama giriş mesafesi 0 olan yer varken güvenli değildir; bu durumda belirlenimci uygunluk kuralı modeli geçersiz kılar ve nedeni gösterilir. Model dosyası yoksa geleneksel stratejiye dönülür.

## Rol 2: Öğrenilmiş assembly dönüşümü

Komut Motoru'nun yedi belirlenimci geçişinden sonra `findSites` programdaki **karar bölgelerini** bulur:

- **Döngü bölgesi:** tek girişli, içinde başka döngü olmayan, kaynaşık geri dallanmayla biten döngü. Adaylar: açma yok (1×), 2× açma, 4× açma. Açılan kopyalar arasına çıkış denetimi (`CBxx` tersi) konur; kopyalardaki etiketler yeniden adlandırılır.
- **Dallanma bölgesi:** ileri kaynaşık dallanmanın atladığı, en çok 8 komutluk, etiketsiz ve dallanmasız blok. Adaylar: satır içi (0), program sonuna taşıma ve `JMP` ile dönüş (1).

Her bölge için (`optimizeSites`):

1. **Adaylar** belirlenimci olarak üretilir; uygulanamayan (güvenlik koşulu, 4096 kelimelik komut belleği sınırı) aday *geçersiz* işaretlenir.
2. **Öznitelikler (12)** çalıştırmadan önce çıkarılır: bölge görevi (ilkleme, en küçük düğüm taraması, yer taraması, kenar gevşetme, rota çıkarma, doluluk kelimesi, diğer), gövde uzunluğu, **yükleme payı** (veri kelimesi − o andaki kod kelimesi), girdi kelimesi, N, S, E/N, boş oran, kapalı oran, arama derinliği, sınırlı arama, 4 kat açık tarama.
3. **Model** yaprağındaki her adayın beklenen göreli maliyetini verir.
4. **Seçim:** beklenen maliyeti en düşük *geçerli* aday. Modelin ilk tercihi geçersizse not düşülür.
5. **Uygulama**, sonra bir sonraki bölge (öznitelikler değişmiş programdan yeniden hesaplanır), sonra assembler ve işlemci.
6. **Kayıt:** öznitelikler, karar yolu, beklenen maliyetler, geçerlilik, sabit kuralın seçimi, önce/sonra assembly, çıkarım süresi ve bölgenin yürütülme sayısı arayüzde gösterilir.

**Karşılaştırma tabanı (sabit kural):** eğitim kümesinde her (strateji, bölge türü, görev) üçlüsü için ortalama en iyi olan tek aday. C yapılandırması bunu kullanır; D yapılandırması aynı her şeyi kullanıp yalnızca bu kararı modele bırakır.

## Eğitim verisi

| Küme | Senaryo | Tohum | Strateji satırı | Komut bölgesi satırı |
|---|---:|---:|---:|---:|
| Eğitim | 2000 | 1001 | 2000 | 156.000 |
| Doğrulama | 500 | 2002 | 500 | 39.000 |
| Test | 500 | 3003 | 500 | 39.000 |

1. `randomScenario` rastgele otopark, doluluk ve kapalı yol üretir. Her senaryonun **kanonik parmak izi** (FNV-1a 64: düğüm sayısı, kaynak, sıralanmış kenarlar, yerler; çizim koordinatları hariç) hesaplanır. Üç küme birlikte ve sırayla üretilir: bir parmak izi ya da birebir aynı ölçüm satırı yalnızca **bir** kümede ve **bir** kez bulunabilir. Bu çalıştırmada 33 tekrar eden parmak izi ve 12 tekrar eden satır reddedildi.
2. Strateji verisi: her senaryo sekiz stratejiyle ParkISA'da çalıştırılır; toplam döngü kaydedilir (`data/training.csv`, `validation.csv`, `test.csv`; ilk sütun parmak izi).
3. Komut verisi: her senaryo ve her uygun strateji için bölgeler çıkarımdaki **sırayla** işlenir. Her aday, önceki bölgelerde ölçülen en iyi aday uygulanmış **güncel** program üzerinde gerçekten çalıştırılır; sonuç referansla ve geçerlilik denetimiyle karşılaştırılır. Hatalı ya da farklı sonuç veren aday ölçüm olarak kullanılmaz (bu çalıştırmada 0). Uygulanamayan adayın göreli maliyeti 2,0 ile sınırlanır (`data/instr_*.csv`).
4. Ağaç derinliği ve en küçük yaprak **doğrulama** kümesinde seçilir; en iyiye çok yakın olanların en basiti alınır. Test kümesi hiçbir seçimde kullanılmaz.

Tekrar üretmek için: `build\parkflow.exe train` (12 çekirdekte yaklaşık 70 saniye). Aynı tohumlar aynı kümeleri ve aynı ağaçları verir.

> **Açıklama:** İlk eğitimde bölgeler, diğer bölgeler dönüştürülmemiş program üzerinde tek tek ölçülüyordu. Kontrollü karşılaştırmada bu model sabit kuraldan biraz kötü çıktı (C → D 0,9993×), çünkü birden fazla açmanın birlikte programı veri boyutunun üzerine çıkarıp yükleme süresini artırdığını göremiyordu. Ölçüm sıralı hâle getirildi ve "program boyutu" özniteliği "yükleme payı" ile değiştirildi. Bu, test sonucunu gördükten sonra yapılmış tek tasarım değişikliğidir; sabit kural da aynı yeni veriden öğrenildiği için karşılaştırma adil kalmıştır.

## Sonuçlar (görülmemiş test kümesi)

**Strateji seçici** (derinlik 4, yaprak ≥ 50, 23 düğüm):

| Ölçüm | Değer |
|---|---:|
| Tam en iyi stratejiyi seçme | %81,0 |
| En iyiye %2'den yakın seçim | %91,0 |
| Göreli maliyet, yapay zekâ | **1,0050** |
| Göreli maliyet, en iyi sabit strateji (`SINIRLI-KELIME-X4`) | 1,0259 |
| Göreli maliyet, Mod B stratejisi (`TAM-BIT-X1`) | 2,9083 |
| Döngü tahmininin ortalama mutlak yüzde hatası | %23,6 |
| En iyi sabite göre daha iyi / aynı / daha kötü | 257 / 197 / 46 |

**Komut modeli** (döngü ağacı derinlik 4, yaprak ≥ 100, 17 düğüm; dallanma ağacı tek yaprak). Göreli maliyet = seçilen adayın toplam döngüsü ÷ o bölgedeki en iyi adayınki:

| Bölge türü | Test bölgesi | En iyi aday | Model | Sabit kural | Dönüşümsüz | Sabite göre iyi / aynı / kötü |
|---|---:|---:|---:|---:|---:|---:|
| Döngü açma | 21.000 | %88,0 | **1,00022** | 1,00078 | 1,00464 | 8.857 / 10.492 / 1.651 |
| Dallanma yerleşimi | 18.000 | %92,3 | 1,00023 | 1,00023 | 1,00023 | 0 / 18.000 / 0 |

- Döngü ağacının kökü **yükleme payıdır** (eşik 18,5 kelime): program hâlâ veri alanından küçükse büyümek yükleme süresini artırmaz ve 4× açma kazandırır. Bu, Harvard yüklemesinin max(kod, veri) kuralının modelce yeniden bulunmuş hâlidir.
- Dallanma ağacı tek yapraktır: bölgelerin %7,7'sinde dışarı taşıma daha iyidir, ama hiçbir öznitelik bölgesinde ortalamada kazandırmaz. Model ve sabit kural bu yüzden her zaman satır içini seçer. Bu karar türü öğrenilebilir bir ödünleşim olarak denendi ve **kazanç bulunmadı**.

**Bütün programdaki etki** (500 test senaryosu, toplam döngü; ayrıntı [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md)):

| Karşılaştırma | Geometrik ort. | Ortanca | Kazanç / eşit / kayıp | En kötü |
|---|---:|---:|---:|---:|
| C → D (yalnızca öğrenilmiş komut kararları) | **1,0030×** | 1,0037× | 411 / 8 / 81 | 0,951× |
| D → E (uyarlamalı strateji eklenir) | 1,0205× | 1,0000× | 236 / 198 / 66 | 0,943× |
| C → F (sabit kuraldan çevrimdışı en iyiye kalan pay) | 1,0342× | 1,0178× | 469 / 31 / 0 | 1,000× |

## Nasıl okunmalı?

- Öğrenilmiş komut kararlarının katkısı **gerçek ama küçüktür**: %0,30. Sabit kuraldan en iyiye kalan %3,4'lük payın küçük bir bölümünü kapatır.
- Kayıplar küçük otoparklarda toplanır: ilk bölgelerde yükleme payı büyük göründüğü için 4× açılır; sonraki bölgelerle birlikte program veri boyutunu aşar ve yükleme süresi artar (örnek: 12 düğüm, 36 yer; C 784, D 824 döngü). Kararlar bölge bölge açgözlüdür; bütün programı birlikte planlamaz.
- Model çıkarımı bölge başına birkaç mikrosaniyedir (senaryo başına ortalama 21–31 µs). Bölge kararlarının toplam ana bilgisayar süresi 1,3–2,1 ms'dir; bunun çoğu adayların geçerlilik denetimi ve açıklama metnidir.
- Strateji seçiminde modelin kendi katkısı en iyi sabit stratejiye göre farktır (1,0259 → 1,0050); B → C farkının büyük bölümü erken duran aramanın kendisindendir.

## Kaynak

`src/optimization/ai_optimizer.*` (strateji), `src/optimization/learned_optimizer.*` (bölgeler, adaylar, maliyet ağacı, `optimizeSites`), `src/optimization/models.h`, `src/benchmark/benchmark.cpp` (`makeSplits`, `measureSites`, `trainAndEvaluate`, `oracleRun`). Model dosyaları: `models/strategy_tree.txt`, `models/instruction_model.txt`; değerlendirmeler `models/evaluation.json`, `models/instruction_evaluation.json`.

Bu projenin kaynak kodu yazılırken bir yapay zekâ aracı da kullanılmıştır; bu, yukarıdaki çalışma anı modellerinden ayrı bir konudur ve gereksinimi karşılamak için sayılmaz.
