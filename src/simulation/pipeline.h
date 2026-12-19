// Uctan uca yurutme hatti: problem -> veri goruntusu -> IR -> assembly -> makine kodu -> CPU -> sonuc.
#pragma once
#include <string>
#include <vector>
#include "architecture/cpu.h"
#include "assembly/assembler.h"
#include "assembly/ir.h"
#include "optimization/data_engine.h"
#include "optimization/instruction_engine.h"
#include "optimization/models.h"
#include "parking/problem.h"

namespace pf {

enum class Mode { A, B, C };
Mode modeFrom(const std::string& s);
const char* modeName(Mode m);

struct Metrics {
    Counters ctr;                         // dogrudan CPU sayaclari
    uint64_t staticInstr = 0;
    uint64_t codeBytes = 0, inputBytes = 0, dataBytes = 0;     // program / aktarilan girdi / toplam veri alani
    uint64_t loadCycles = 0;              // program ve verinin belleklere aktarimi (1 kelime/dongu/kapi)
    uint64_t failedCycles = 0;            // hata veren ilk denemenin harcadigi isletim + yukleme dongusu (geri donuste)
    uint64_t dataPrepOps = 0;
    double dataPrepUs = 0, codegenUs = 0, optimizeUs = 0, siteUs = 0, siteInferUs = 0, assembleUs = 0, aiUs = 0, simulateUs = 0, totalUs = 0;
    uint64_t totalCycles() const { return ctr.cycles + loadCycles + failedCycles; }
    uint64_t memAccesses() const { return ctr.dmemReads + ctr.dmemWrites; }
    uint64_t bytesTransferred() const { return inputBytes + memAccesses() * 4; }
    double cpi() const { return ctr.executed ? double(ctr.cycles) / double(ctr.executed) : 0; }
};

// Tek kapili bellekte program ve veri sirayla, ayri belleklerde iki hat uzerinden paralel yuklenir.
uint64_t loadCycles(const CpuConfig& cpu, uint64_t codeWords, uint64_t dataWords);

struct RunConfig {
    CpuConfig cpu = CpuConfig::base();
    bool enhancedData = false;            // false: geleneksel veri duzeni ve program
    Strategy strategy;
    unsigned passes = 0;                  // InstructionEngine gecisleri (0 = kapali)
    SitePolicy sites = SitePolicy::NONE;  // dongu acma / dallanma yerlesimi kararlari
    const InstructionModel* imodel = nullptr;
};

struct RunResult {
    RunConfig config;
    AllocationResult result;
    Metrics metrics;
    int settledNodes = 0;
    std::string fault;                    // bos degilse CPU hata ile durdu
    AiDecision ai; bool usedAi = false;
    SitePolicy sitePolicy = SitePolicy::NONE;       // gercekte uygulanan bolge politikasi
    std::vector<SiteDecision> siteDecisions;
    DataImage image;
    std::vector<std::string> lines;       // ust duzey algoritma
    std::vector<IrOp> ir;
    std::vector<std::pair<std::string, int>> registerMap;
    std::vector<AsmInstr> conventional, engineCode, finalCode;   // Base | belirlenimci gecisler sonrasi | bolge kararlari sonrasi
    std::vector<Transform> transforms;
    AssembledProgram program;
    std::vector<uint64_t> profile;
};

// Mod B'nin sabit stratejisi: Mod A ile AYNI arama duzeni (tam arama + son tarama), gelismis veri ve komutlar.
// Boylece A-B farki yalnizca mimari, komut donusumu ve veri gosteriminden gelir.
const Strategy MODE_B_STRATEGY = {Search::GLOBAL, OccLayout::BIT, false};

// Mod A: Base. Mod B: Enhanced + belirlenimci komut optimizasyonu (7 gecis + egitimden secilmis sabit bolge kurali).
// Mod C: Enhanced + strateji secici + ogrenilmis komut optimizasyonu.
RunConfig configFor(Mode m, const Models* models = nullptr);
// Problem -> veri goruntusu -> IR -> assembly -> belirlenimci gecisler -> bolge kararlari (CPU calismaz).
RunResult prepareRun(const AllocationProblem& p, const RunConfig& cfg);
// r.finalCode'u birlestirir, islemcide calistirir, sonucu ve sayaclari doldurur.
void executeRun(RunResult& r, const AllocationProblem& p);
RunResult runProblem(const AllocationProblem& p, const RunConfig& cfg);
RunResult runMode(const AllocationProblem& p, Mode m, const Models* models);
// Hata veren denemenin dongulerini geri donus calistirmasina ekler.
void chargeFailedAttempt(RunResult& fallback, const RunResult& failed);
// Problemin buyuklugune gore komut siniri: dogru program bu sinira asla ulasmaz, hatali program hizla durur.
uint64_t instructionBudget(const AllocationProblem& p);
// Derlenmis programi ve veriyi yuklu bir CPU kurar (adim adim simulator icin).
CPU makeLoadedCpu(const RunResult& r);
}  // namespace pf
