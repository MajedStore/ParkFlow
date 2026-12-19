# Projeye Genel Bakış

## Problem

Büyük otoparklarda sürücü boş yer ararken zaman ve yakıt harcar. Kuş uçuşu en yakın yer çoğu zaman sürüş mesafesi olarak en yakın yer değildir; yollar kapanabilir, yerler dolabilir. ParkFlow her araç için şu soruyu çözer: *Girişten, açık yollar üzerinden gidildiğinde en kısa mesafedeki boş yer hangisi ve oraya nasıl gidilir?*

## Bir araç geldiğinde ne olur?

1. `ParkingSystem::allocate` otoparkın anlık durumundan bir `AllocationProblem` oluşturur: düğümler, yönlü yol parçaları, yerler, boşluk bilgisi.
2. `DataEngine::checkProblem` girdiyi ve bellek ayak izini doğrular; sığmayan problem çalıştırılmadan reddedilir. Mod C'de `decideStrategy` sekiz öznitelik çıkarır ve karar ağacıyla bir strateji seçer. Mod A ve B'de strateji sabittir.
3. **Veri İşleme Motoru** (`DataEngine`) problemi bellek görüntüsüne çevirir.
4. `buildConventionalProgram` veya `buildEnhancedProgram` algoritmayı ara gösterim (IR) olarak kurar; `lowerToBase` bunu geleneksel assembly'ye indirir.
5. **Komut İşleme Motoru** (`InstructionEngine`, yalnızca B ve C) kalıpları yedi belirlenimci geçişle özel komutlarla değiştirir. Ardından `optimizeSites` döngü ve dallanma bölgelerinde aday dönüşümler arasından seçer: Mod B'de eğitimden seçilmiş sabit kural, Mod C'de öğrenilmiş maliyet modeli.
6. `assemble` metni 32 bitlik makine koduna çevirir.
7. `CPU` makine kodunu yürütür; seçilen yer, mesafe ve rota veri belleğindeki `OUT` ve `path` alanlarına yazılır.
8. Sonuç bellekten okunur ve bağımsız C++ çözümü (`solveReference`) ile karşılaştırılır. C++ çözümü atamada **kullanılmaz**.
9. Yer rezerve edilir, araç rotayı izler, yer dolu olur. Yol kapanır ya da rezerve yer kaybolursa rezervasyon bırakılır ve araç bulunduğu noktadan **yeniden yer ataması** yapılır (`reroute`); yeni atama farklı bir yer seçebilir.

Eşit mesafede küçük numaralı yer seçilir. Ulaşılabilir boş yer yoksa araç bekler.

## Klasörler

| Klasör | İçerik |
|---|---|
| `src/architecture` | Komut seti, ALU, yazmaçlar, bellek, kontrol birimi, CPU |
| `src/assembly` | Assembler, ara gösterim, park programı üreticisi |
| `src/optimization` | Komut Motoru, Veri Motoru, yapay zekâ, strateji tanımı |
| `src/parking` | Problem ve referans çözüm, otopark planları, uygulama durumu |
| `src/simulation` | Uçtan uca çalıştırma hattı, adım adım simülatör |
| `src/benchmark` | Ölçüm, eğitim ve değerlendirme |
| `src/server` | Yerel HTTP sunucusu ve JSON arayüzü |
| `web` | Arayüz: HTML, CSS, çerçevesiz JavaScript |
| `tests` | Otomatik testler |
| `programs` | Örnek assembly programları |
| `models`, `data` | Eğitilmiş strateji ağacı ve komut modeli, değerlendirmeler, eğitim/doğrulama/test verisi, ölçümler |
| `tools` | Tekrarlanabilir mutasyon testi betiği |

## Bileşenlerin rolü

İşlemci yalnızca makine kodunu görür; hangi modda olduğunu bilmez. Arayüz de hesap yapmaz, sunucudan gelen kayıtları çizer. Bu ayrım sayesinde ekrandaki her yazmaç, sinyal ve sayaç değeri yürütmenin kendisinden gelir.
