// Anlamca esdeger program uretim stratejileri. AI modeli bunlar arasindan secim yapar.
#pragma once
#include <string>

namespace pf {

enum class Search { GLOBAL, BOUNDED };   // once tum mesafeler sonra tarama | yer bulununca erken durma
enum class OccLayout { WORD, BIT };      // yer basina bir kelime | 32 yer tek kelimede

struct Strategy {
    Search search = Search::GLOBAL;
    OccLayout occ = OccLayout::WORD;
    bool unroll4 = false;                // dugum tarama dongusu 4 kez acilir
    int id() const { return (search == Search::BOUNDED ? 4 : 0) + (occ == OccLayout::BIT ? 2 : 0) + (unroll4 ? 1 : 0); }
    static Strategy fromId(int i) {
        return {i & 4 ? Search::BOUNDED : Search::GLOBAL, i & 2 ? OccLayout::BIT : OccLayout::WORD, (i & 1) != 0};
    }
    std::string code() const {
        return std::string(search == Search::BOUNDED ? "SINIRLI" : "TAM") + "-" + (occ == OccLayout::BIT ? "BIT" : "KELIME") + (unroll4 ? "-X4" : "-X1");
    }
    std::string describe() const {
        return std::string(search == Search::BOUNDED ? "Sınırlı arama (erken durma)" : "Tam arama + son tarama") + ", " +
               (occ == OccLayout::BIT ? "bit paketli doluluk" : "kelime başına doluluk") + ", " +
               (unroll4 ? "4 kat açılmış tarama döngüsü" : "açılmamış tarama döngüsü");
    }
};
constexpr int STRATEGY_COUNT = 8;
}  // namespace pf
