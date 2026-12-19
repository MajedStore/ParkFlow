// Olcum, AI egitimi ve degerlendirmesi. Tum sayilar gercek CPU simulasyonu sayaclarindan gelir.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "optimization/models.h"
#include "parking/lot.h"
#include "simulation/pipeline.h"

namespace pf {

constexpr unsigned SEED_TRAIN = 1001, SEED_VALID = 2002, SEED_TEST = 3003;   // ayrik senaryo kumeleri

// Senaryonun kanonik parmak izi (FNV-1a 64): dugum sayisi, kaynak, SIRALANMIS kenarlar, yerler (sirasiyla).
// Cizim koordinatlari dahil edilmez; ayni yol agi + doluluk = ayni senaryo.
uint64_t fingerprint(const AllocationProblem& p);
std::string hex64(uint64_t v);

Sample measure(const AllocationProblem& p);        // 8 stratejiyi calistirip toplam donguleri olcer (bolge karari yok)

struct Split {
    std::vector<Scenario> scenarios;
    std::vector<uint64_t> fp;
    std::vector<Sample> samples;
    int rejectedFingerprint = 0, rejectedRow = 0;   // baska kumede/ayni kumede zaten bulunan senaryo ya da ozdes olcum satiri
};
// Egitim, dogrulama ve test kumeleri BIRLIKTE ve sirayla uretilir: bir parmak izi ya da ozdes olcum satiri
// yalnizca bir kumede ve bir kez bulunabilir. Ayni tohumlar her zaman ayni kumeleri verir.
std::array<Split, 3> makeSplits(int nTrain, int nValid, int nTest);

// Bir senaryonun komut bolgesi orneklemleri: her uygun strateji, her bolge, her aday gercekten calistirilir.
struct SiteRow {
    uint64_t fp = 0; int scenario = 0, strategy = 0;
    Site site; SiteFeatures x{};
    std::vector<double> exec, load, words;          // aday basina isletim dongusu, yukleme dongusu, program kelimesi (gecersiz: NaN)
    double total(int k) const { return exec[size_t(k)] + load[size_t(k)]; }
};
std::vector<SiteRow> measureSites(const AllocationProblem& p, uint64_t fp, int scenario, int& rejected);
// Satirdan goreli maliyet vektoru: her aday / en iyi gecerli aday; gecersiz aday 2.0 ile sinirlanir.
std::vector<double> relativeCosts(const SiteRow& r);

// Egitir, derinligi dogrulama kumesiyle secer, test kumesinde degerlendirir.
// models/strategy_tree.txt, models/instruction_model.txt, models/*evaluation.json, data/*.csv yazar.
void trainAndEvaluate(const std::string& root, int nTrain, int nValid, int nTest);

// Kontrollu karsilastirmada C ve D'nin kullandigi strateji: egitimde en iyi sabit strateji (uygun degilse en yakin uygun olani).
int fixedStrategyFor(const AllocationProblem& p, const DecisionTree& t);
// Kontrollu yapilandirmalar: 'A' Base, 'B' Enhanced + belirlenimci (TAM-BIT-X1), 'C' + en iyi sabit strateji,
// 'D' C ile ayni + ogrenilmis komut optimizasyonu. E = runMode(Mode::C). F = cevrimdisi en iyi (oracle).
RunConfig controlledConfig(char k, const AllocationProblem& p, const Models& m);
struct OracleRun { uint64_t total = 0; int strategy = 0; std::string how; RunResult run; };
OracleRun oracleRun(const AllocationProblem& p, const Models& m);

// Sabit senaryolar + test kumesi uzerinde kontrollu A-F karsilastirmasi ve katki ayristirmasi. JSON dondurur.
std::string runBenchmark(const Models& m, const std::string& root);
// Tek bir problem icin A-E + referans karsilastirmasi + kademeli katki (arayuz).
std::string compareProblem(const AllocationProblem& p, const Models& m);
// Acik analiz eylemi: guncel problemin her komut bolgesi icin tum adaylari ayri ayri olcer (arayuz, normal atamada yapilmaz).
std::string analyzeSites(const AllocationProblem& p, const Models& m);
}  // namespace pf
