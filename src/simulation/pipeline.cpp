#include "pipeline.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>
#include "assembly/parking_program.h"

namespace pf {
namespace {
using clk = std::chrono::steady_clock;
double us(clk::time_point a, clk::time_point b) { return std::chrono::duration<double, std::micro>(b - a).count(); }

// Sonucu yalnizca islemcinin veri bellegindeki OUT ve path alanlarindan okur.
AllocationResult readResult(const CPU& cpu, const DataImage& img, int& settled) {
    const Memory& m = cpu.dataMemory();
    const uint32_t out = img.sym("OUT").addr;
    const Symbol& path = img.sym("path");
    AllocationResult r;
    r.target = int32_t(m.peek(out + O_TARGET));
    r.distance = int32_t(m.peek(out + O_DIST));
    settled = int32_t(m.peek(out + O_SETTLED));
    const uint32_t len = m.peek(out + O_LEN);
    if (len > path.words) throw std::runtime_error("işlemci geçersiz rota uzunluğu üretti");
    for (uint32_t i = len; i-- > 0;) r.route.push_back(int32_t(m.peek(path.addr + i * 4)));
    return r;
}
}  // namespace

Mode modeFrom(const std::string& s) { return s == "B" ? Mode::B : s == "C" ? Mode::C : Mode::A; }
const char* modeName(Mode m) { return m == Mode::A ? "A" : m == Mode::B ? "B" : "C"; }

uint64_t loadCycles(const CpuConfig& cpu, uint64_t codeWords, uint64_t dataWords) {
    return cpu.harvard ? std::max(codeWords, dataWords) : codeWords + dataWords;
}
uint64_t instructionBudget(const AllocationProblem& p) {
    const uint64_t n = uint64_t(p.nodes) + 8, e = p.arcs.size(), s = p.targets.size();
    return 24 * n * n + 24 * (e + s) + 10000;
}

RunConfig configFor(Mode m, const Models* models) {
    RunConfig c;
    if (m != Mode::A) {
        c.cpu = CpuConfig::enhanced(); c.enhancedData = true; c.passes = PASS_ALL; c.strategy = MODE_B_STRATEGY;
        c.sites = m == Mode::B ? SitePolicy::FIXED : SitePolicy::LEARNED;
        c.imodel = models ? &models->instr : nullptr;
    }
    return c;
}

RunResult prepareRun(const AllocationProblem& p, const RunConfig& cfg) {
    RunResult r; r.config = cfg;
    const auto t0 = clk::now();
    DataEngine::checkProblem(p);
    if (cfg.enhancedData) if (const std::string why = ineligibleReason(p, cfg.strategy); !why.empty()) throw std::runtime_error("strateji uygun değil: " + why);
    const uint32_t base = cfg.cpu.harvard ? 0 : UNIFIED_DATA_BASE;
    r.image = cfg.enhancedData ? DataEngine::enhanced(p, base, cfg.strategy) : DataEngine::conventional(p, base);
    DataEngine::checkFits(r.image, cfg.cpu);
    const auto t1 = clk::now();
    const IrBuilder ir = cfg.enhancedData ? buildEnhancedProgram(r.image, cfg.strategy) : buildConventionalProgram(r.image);
    r.lines = ir.lines(); r.ir = ir.ops(); r.registerMap = ir.registerMap();
    r.conventional = lowerToBase(ir);
    const auto t2 = clk::now();
    r.engineCode = r.conventional;
    if (cfg.passes) {
        InstructionEngine engine(cfg.passes);
        r.engineCode = engine.run(r.conventional);
        r.transforms = engine.transforms();
    }
    const auto t3 = clk::now();
    r.finalCode = r.engineCode;
    if (cfg.sites != SitePolicy::NONE && cfg.cpu.customIsa) {
        const SiteContext ctx{&p, cfg.strategy, r.image.words.size()};
        r.finalCode = optimizeSites(r.engineCode, ctx, cfg.imodel, cfg.sites, &r.siteDecisions, &r.sitePolicy);
        for (const SiteDecision& d : r.siteDecisions) r.metrics.siteInferUs += d.inferUs;
    }
    const auto t4 = clk::now();
    r.metrics.dataPrepUs = us(t0, t1); r.metrics.codegenUs = us(t1, t2); r.metrics.optimizeUs = us(t2, t3); r.metrics.siteUs = us(t3, t4);
    return r;
}

void executeRun(RunResult& r, const AllocationProblem& p) {
    const auto t0 = clk::now();
    r.program = assemble(asmText(r.finalCode, &r.lines));
    const auto t1 = clk::now();
    CPU cpu = makeLoadedCpu(r);
    cpu.run(instructionBudget(p));
    const auto t2 = clk::now();

    r.fault = cpu.fault();
    r.result = {}; r.settledNodes = 0;
    if (r.fault.empty()) {
        try { r.result = readResult(cpu, r.image, r.settledNodes); } catch (const std::runtime_error& e) { r.fault = e.what(); }
    }
    r.profile = cpu.profile();
    for (Transform& t : r.transforms)
        for (size_t i = 0; i < r.finalCode.size(); ++i) if (r.finalCode[i].uid == t.uid) t.executions = r.profile[i];
    for (SiteDecision& d : r.siteDecisions)
        for (size_t i = 0; i < r.finalCode.size(); ++i) if (r.finalCode[i].uid == d.site.key) d.executions = r.profile[i];

    Metrics& m = r.metrics;
    m.ctr = cpu.counters();
    m.staticInstr = r.program.words.size();
    m.codeBytes = m.staticInstr * 4; m.inputBytes = r.image.words.size() * 4; m.dataBytes = uint64_t(r.image.totalWords) * 4;
    m.loadCycles = loadCycles(r.config.cpu, r.program.words.size(), r.image.words.size());
    m.dataPrepOps = r.image.prepOps;
    m.assembleUs = us(t0, t1); m.simulateUs = us(t1, t2);
    m.totalUs = m.dataPrepUs + m.codegenUs + m.optimizeUs + m.siteUs + m.assembleUs + m.simulateUs;
}

RunResult runProblem(const AllocationProblem& p, const RunConfig& cfg) {
    RunResult r = prepareRun(p, cfg);
    executeRun(r, p);
    return r;
}

void chargeFailedAttempt(RunResult& fallback, const RunResult& failed) {
    fallback.metrics.failedCycles += failed.metrics.ctr.cycles + failed.metrics.loadCycles + failed.metrics.failedCycles;
    fallback.metrics.totalUs += failed.metrics.totalUs;
}

RunResult runMode(const AllocationProblem& p, Mode m, const Models* models) {
    DataEngine::checkProblem(p);                     // oznitelik cikarmadan ONCE girdi dogrulanir
    RunConfig cfg = configFor(m, models);
    if (m != Mode::C) return runProblem(p, cfg);
    static const DecisionTree empty;
    AiDecision d = decideStrategy(models ? models->strategy : empty, p);
    cfg.strategy = Strategy::fromId(d.chosen);
    RunResult r = runProblem(p, cfg);
    if (!r.fault.empty()) {                          // beklenmeyen hata: geleneksel stratejiye, donusumsuz koda don
        d.fallback = true; d.fallbackReason = "seçilen program hata verdi: " + r.fault + " (harcanan döngüler toplama eklendi)";
        cfg.strategy = Strategy::fromId(0); d.chosen = 0; cfg.sites = SitePolicy::NONE;
        RunResult again = runProblem(p, cfg);
        chargeFailedAttempt(again, r);
        r = std::move(again);
    }
    r.ai = d; r.usedAi = true;
    r.metrics.aiUs = d.featureMicros + d.inferMicros;
    r.metrics.totalUs += r.metrics.aiUs;
    return r;
}

CPU makeLoadedCpu(const RunResult& r) {
    CPU cpu(r.config.cpu);
    cpu.loadProgram(r.program.words);
    cpu.loadData(r.image.base, r.image.words);
    return cpu;
}
}  // namespace pf
