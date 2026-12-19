# ParkFlow: Özel Komut Setli Bir İşlemci Üzerinde Akıllı Otopark Yönlendirme

Bilgisayar Organizasyonu ve Mimarisi dersi proje raporu

## Özet

Bu projede ParkISA adlı 32 bitlik bir komut seti ve iki yapılandırması tasarlanmış, döngü düzeyinde simüle edilmiş ve otoparkta en yakın boş yeri bulma problemi bu işlemcide makine koduyla çalıştırılmıştır. Görülmemiş 500 test senaryosunda, aynı arama yöntemiyle, geliştirilmiş yapılandırma geometrik ortalamada 2,34 kat daha az toplam döngü harcar (mimari yaklaşık 1,30×, komut dönüşümü yaklaşık 1,79×). Yerelde eğitilmiş iki tür model iki ayrı karar verir: program stratejisi ve assembly dönüşümünde döngü açma. Aynı mimari, strateji ve veri düzeniyle yalnızca komut kararlarını öğrenilmiş modele bırakmak %0,30 kazandırır (411 kazanç, 81 kayıp); uyarlamalı strateji seçimi buna %2,1 ekler. En büyük tek fark ise algoritmadan, erken duran aramadan gelir (2,77×) ve bir donanım hızlanması değildir.

## 1. Giriş

Genel amaçlı komutlar her programı çalıştırır, ama belirli bir iş yükünde aynı küçük kalıplar tekrar tekrar yürütülür. Komut seti, bellek düzeni ve program üretimi birlikte ele alınırsa bu kalıplar kısaltılabilir. Çalışma bu fikri tek ve anlaşılır bir problem üzerinde uygular, ölçer ve kazancın kaynaklarını birbirinden ayırır.

## 2. Problem Tanımı

Otopark yönlü ve ağırlıklı bir graftır: düğümler kavşak ve şerit noktaları, kenarlar metre cinsinden yol parçalarıdır. Her park yeri bir düğüme, giriş mesafesiyle bağlıdır. Verilen giriş için, açık yollar üzerinden ulaşılabilen boş yerler içinde toplam mesafesi en küçük olan ve rotası istenir. Eşitlikte küçük numaralı yer seçilir.

## 3. Projenin Amacı

1. Komutları, veri yolu ve kontrol yolu belgelenmiş bir işlemci tasarlamak.
2. İş yüküne uygun özel komutlar eklemek ve katkılarını tek tek ölçmek.
3. Komut ve veriyi ayrı motorlarda hazırlamak.
4. Yapay zekâyı assembly'ye dönüştürme sürecinin içine katmak; katkısını adil bir tabana karşı ve dürüstçe ölçmek.
5. Bütün akışı simülasyonla göstermek.

## 4. Sistem Tasarımı

Otopark durumu probleme çevrilir (`ParkingSystem::allocate`), girdi ve bellek ayak izi doğrulanır, strateji seçilir, veri bellek görüntüsüne dönüştürülür, algoritma ara gösterim olarak kurulur, geleneksel assembly'ye indirilir, belirlenimci geçişlerle dönüştürülür, öğrenilmiş bölge kararları uygulanır, makine koduna çevrilir ve işlemcide yürütülür. Sonuç veri belleğinden okunur. Bağımsız bir C++ çözümü yalnızca doğrulama için vardır. Altı yapılandırma karşılaştırılır (A–F, [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md)); arayüzdeki Mod A, B ve C bunların A, B ve E'sidir.

## 5. İşlemci Mimarisi

ParkISA çok döngülü, yükle-sakla düzeninde bir mimaridir; 16 yazmacı vardır ve R0 sıfırdır. Base yapılandırması 64 KB tek kapılı tümleşik bellek kullanır (veri 0x2000'den başlar). Enhanced yapılandırması 16 KB komut ve 64 KB veri belleğini ayırır, tek kelimelik öngetirme tamponu ve özel komut desteği ekler. Öngetirme, sıradaki komutu mevcut komutun son döngüsünde alır; alınan dallanma tamponu boşaltır. Ayrıntı: [ARCHITECTURE.md](ARCHITECTURE.md).

## 6. Komut Seti Tasarımı

24 temel ve 8 özel komut vardır. Bütün komutlar 32 bittir; işlem kodu ilk 6 bittir.

| Özel komut | Yerine geçtiği dizi | Döngü (Base → özel) |
|---|---|---:|
| LDX / STX | SHLI + LOAD / STORE | 9 → 5 / 8 → 4 |
| CBEQ, CBNE, CBLT, CBGE | CMP + Bxx | 6 → 3 |
| CMIN | CMP + BGE + MOV + MOV | 14 → 5, güncelleme yoksa 6 → 3 |
| BTEST | SHR + ANDI | 8 → 4 |

Değerler öngetirme etkisi olmadan verilmiştir. Hiçbir özel komut döngü veya birden çok bellek erişimi içermez; algoritma programda kalır. Özel komutların saat periyoduna etkisi modellenmemiştir. Ayrıntı: [INSTRUCTION_SET.md](INSTRUCTION_SET.md).

## 7. Veri Yolu ve Kontrol Yolu

Yürütme FETCH, DECODE, OPREAD, EXEC, MEM, WB, WB2 ve PCUPD aşamalarına ayrılır. Kontrol birimi, işlem kodunun kontrol kelimesinden her aşama için sinyal üretir (IRWrite, RegRead, ALUSrcA, ALUSrcB, ALUOp, FlagWrite, Branch, MemRead, MemWrite, RegWrite, WBSel, PCWrite, PCSrc). Kullanılmayan ALU girişi etkin gösterilmez (örneğin LDI'de ALUSrcA "–"). Her mikro işlem, okunan ve yazılan değerleriyle kaydedilir; simülasyon ekranı bu kayıtları çizer.

## 8. Assembly Dönüşümü

Ara gösterim önce yalnızca temel komutlara indirilir. Komut İşleme Motoru yedi belirlenimci geçişle bu kodu dönüştürür; geçişler canlılık çözümlemesiyle korunur (örneğin CMP ve dallanma, bayraklar daha sonra okunacaksa birleştirilmez). Gereksiz yazmaç işlemi ve ölü komut silme genel amaçlıdır ve park programında uygulanacak yer bulmaz. Ardından öğrenilmiş optimizasyon, döngü ve dallanma bölgelerinde aday dönüşümler arasından seçim yapar (bölüm 9). Veri İşleme Motoru kenar uzunluğu ile hedefini tek kelimede, yer bilgisini stratejiye göre iki biçimde (TAM: mesafe<<16 | düğüm; SINIRLI: mesafe<<10 | yer numarası) paketler ve doluluğu isteğe bağlı olarak 32 yer/kelime tutar. Ayrıntı: [DATA_AND_INSTRUCTION_FLOW.md](DATA_AND_INSTRUCTION_FLOW.md).

## 9. Yapay Zekâ Destekli Optimizasyon

İki öğrenilmiş rol vardır; ikisi de gerçek ParkISA çalıştırmalarından eğitilmiş küçük karar ağaçlarıdır. Ayrıntı: [AI_OPTIMIZATION.md](AI_OPTIMIZATION.md).

**Strateji seçimi.** Üç ikili seçim sekiz strateji verir. Sekiz öznitelikten çok çıktılı, maliyete duyarlı bir ağaç (23 düğüm) stratejiyi seçer. Görülmemiş 500 senaryoda göreli maliyet 1,0050'dir; en iyi sabit strateji 1,0259, Mod B'nin stratejisi 2,9083 verir.

**Öğrenilmiş assembly dönüşümü.** Belirlenimci geçişlerden sonra her döngü bölgesi için 1×/2×/4× açma, her kısa ileri dallanma bloğu için satır içi/dışarıda yerleşim adayları üretilir. Geçersiz adaylar (güvenlik koşulu, komut belleği sınırı) belirlenimci olarak elenir. 12 öznitelikten maliyet ağacı her adayın beklenen göreli maliyetini verir ve en iyi geçerli aday uygulanır. Eğitim verisi, her adayın gerçekten çalıştırılıp referansla doğrulanmasıyla elde edilmiştir (156.000 eğitim bölgesi; hatalı aday 0). Eğitim, doğrulama ve test kümeleri kanonik parmak iziyle ayrıktır; ortak senaryo ve ortak satır yoktur.

Taban olarak, eğitim kümesinde her (strateji, bölge türü, görev) için en iyi olan **sabit kural** kullanılır. Döngü ağacının kökü "yükleme payı"dır (veri − kod kelimesi): Harvard yüklemesi max(kod, veri) olduğundan program veri alanından küçük kaldıkça açma bedavadır. Dallanma yerleşimi için model hiçbir öznitelik bölgesinde kazanç bulamamış ve tek yapraklı kalmıştır.

| Karşılaştırma (500 test senaryosu) | Geometrik ort. | Kazanç / eşit / kayıp | En kötü |
|---|---:|---:|---:|
| C → D: yalnızca öğrenilmiş komut kararları | 1,0030× | 411 / 8 / 81 | 0,951× |
| D → E: uyarlamalı strateji eklenir | 1,0205× | 236 / 198 / 66 | 0,943× |
| E → F: çevrimdışı en iyiye kalan pay | 1,0103× | 386 / 114 / 0 | 1,000× |

Model yanlış seçse bile sonuç doğru kalır; yalnızca süre uzar.

## 10. Simülasyon

Arayüz mikro işlem, saat döngüsü ve komut düzeyinde ilerleme, çalıştırma, duraklatma, sıfırlama, hız ve kesme noktası sunar. Etkin veri, adres ve kontrol hatları, yazmaçlar, bellek, sinyaller ve sayaçlar işlemci nesnesinden okunur. Bellek görüntüleyici istenen adresten 64 kelime ve programın eriştiği bütün adresleri gösterir. Kullanıcı kendi assembly programını da yükleyebilir. Simülatör sunucuda tek bir oturum tutar.

## 11. Performans Karşılaştırması

500 test senaryosunda kademeli katkılar (geometrik ortalama toplam döngü):

| Kademe | Katkı türü | Adım | A'ya göre |
|---|---|---:|---:|
| + öngetirme, ayrı bellekler | mimari | 1,299× | 1,299× |
| + özel komutlar, 7 geçiş, sabit açma kuralı | komut dönüşümü | 1,785× | 2,319× |
| + Veri Motoru düzeni | veri gösterimi | 1,011× | 2,343× |
| + en iyi sabit strateji (erken duran arama) | algoritma | 2,766× | 6,481× |
| + öğrenilmiş komut kararları | öğrenilmiş | 1,003× | 6,501× |
| + uyarlamalı strateji seçimi | öğrenilmiş | 1,021× | 6,634× |

(Komut dönüşümü satırı, ayrıştırmadaki "özel komutlar" ve "sabit kural" kademelerinin çarpımıdır; veri düzeni kademesi ikisinin arasındadır.) Belleklerin ayrılması beklenenden az katkı verir; çünkü çok döngülü bu tasarımda kapı çakışması yalnızca STORE'da oluşur. Algoritma kazancı daha az iş yapılmasından gelir ve Base işlemcide de elde edilebilirdi. Tablolar: [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md).

## 12. Testler

Toplam 66 test ve 478.888 denetim başarılıdır. Başlıca gruplar: komut davranışı (taşmalı BGE/CBGE dahil), kodlama ve çözme, hata durumları, döngü ve yükleme maliyetleri, dönüşüm eşdeğerliği (3000 rastgele program), her öğrenilmiş adayın her bölgede referansla eşitliği, 1200 rastgele problemde bütün modların ve sekiz stratejinin referansla eşitliği, uygulama değişmezleri, bağımsız hesaplanmış öznitelik vektörleri, altın model kararları, veri kümesi ayrıklığı, bellek ayak izi, simülatör gösterimi. Her testin bir süre bütçesi vardır; aşılırsa test çalıştırıcı tanılama yazıp 3 koduyla çıkar.

Testlerin hatayı yakaladığı, `tools/mutation_test.py` ile tekrarlanabilir biçimde denenmiştir: her mutant projenin geçici bir kopyasında tek bir satırı değiştirir. Son çalıştırmada 54 mutantın 54ü de (daha önce hayatta kalan beşi dahil) en az bir denetimin başarısız olmasıyla yakalanmıştır; zaman aşımı yoktur. Sonuçlar: `data/mutation_results.json` ve [../ParkFlow_Final_Validation.md](../ParkFlow_Final_Validation.md).

## 13. Sonuç

İş yüküne göre seçilmiş birkaç küçük komut ve basit bir öngetirme, aynı algoritmayı 2,34 kat hızlandırmıştır; en büyük tek katkılar kaynaşık dallanma ve ölçekli adreslemedir. Yapay zekâ assembly'ye dönüştürme sürecinin içinde gerçek bir ödünleşimde (döngü açma ↔ program boyutu ve yükleme süresi) karar verir ve güçlü bir sabit kurala göre küçük ama ölçülebilir bir kazanç (%0,30) sağlar. Strateji seçimi ondan daha büyük bir katkı verir (%2,1). Programın nasıl kurulduğu ve hangi algoritmanın kullanıldığı, öğrenilmiş kararlardan çok daha belirleyicidir.

## 14. Sınırlılıklar

- İşlemci yazılım simülasyonudur; fiziksel donanım veya devre düzeyi model değildir.
- Özel donanımın alan, güç ve saat periyodu etkisi modellenmemiştir.
- Boru hattı, önbellek ve kesme yoktur; bellek gecikmesi sabittir.
- Motorların ve modellerin süresi simüle döngülere dahil değildir; ana bilgisayarda mikrosaniye olarak verilir.
- Eğitim ve ölçüm senaryoları sentetiktir.
- Öğrenilmiş bölge kararları açgözlüdür; programın son boyutunu birlikte planlamaz. Küçük otoparklarda bu yüzden kayıplar olur (en kötü %4,9).
- En fazla 1024 düğüm ve 1024 yer desteklenir; veri belleğine sığmayan problemler çalıştırılmadan reddedilir. En küçük düğüm doğrusal taramayla bulunur.
- Araçlar rota üzerinde birbirini engellemez; trafik yoğunluğu modellenmemiştir.
- Simülatör sunucuda tek bir oturum tutar.
- Yalnızca Windows'ta denenmiştir.
