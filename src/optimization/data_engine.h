// Veri Isleme Motoru: uygulama verisini islemcinin okuyacagi bellek goruntusune donusturur.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "architecture/cpu.h"
#include "parking/problem.h"
#include "strategy.h"

namespace pf {

constexpr int INF_DIST = 131071;          // LDI ile tek komutta yuklenebilen en buyuk deger
constexpr int SID_BITS = 10;              // SINIRLI arama anahtari: (mesafe << 10) | yer numarasi
constexpr int MAX_TARGETS = 1 << SID_BITS;
constexpr int MAX_NODES = 1024;

struct Symbol { std::string name; uint32_t addr = 0, words = 0; bool input = true; std::string desc; };

struct DataImage {
    uint32_t base = 0;
    std::vector<uint32_t> words;          // yalnizca aktarilan girdi alani
    uint32_t totalWords = 0;              // girdi + calisma + cikti
    std::vector<Symbol> symbols;
    std::string layoutName;
    uint64_t prepOps = 0;                 // ana bilgisayarda yapilan eleman donusturme sayisi
    double prepMicros = 0;
    int scanNodes = 0;                    // dolgu dahil taranacak dugum sayisi
    const Symbol& sym(const std::string& n) const;
};

// Ortak parametre blogu ve cikti blogu kaymalari (bayt)
constexpr int P_NODES = 0, P_TARGETS = 4, P_SOURCE = 8;
constexpr int O_TARGET = 0, O_DIST = 4, O_LEN = 8, O_SETTLED = 12;

class DataEngine {
public:
    // Geleneksel gosterim: her alan icin ayri, kelime genislikli dizi.
    static DataImage conventional(const AllocationProblem& p, uint32_t base);
    // Gelismis gosterim: paketlenmis kenar ve yer bilgisi; doluluk stratejiye gore kelime/bit.
    static DataImage enhanced(const AllocationProblem& p, uint32_t base, const Strategy& s);
    // Gecersiz girdi ya da islemci bellegine sigmayan problem icin std::runtime_error (calistirmadan ONCE).
    // Bellek denetimi en buyuk duzene (geleneksel, Base) gore yapilir; boylece uc mod ayni problemleri kabul eder.
    static void checkProblem(const AllocationProblem& p);
    static uint64_t conventionalWords(const AllocationProblem& p);   // girdi + calisma + cikti alani (kelime)
    // Kurulan goruntunun tamami (girdi, calisma alanlari, rota) veri bellegine ve 18 bitlik adres sabitine sigmali.
    static void checkFits(const DataImage& img, const CpuConfig& cpu);
};
}  // namespace pf
