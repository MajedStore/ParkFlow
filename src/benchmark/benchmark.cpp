#include "benchmark.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <numeric>
#include <set>
#include <thread>
#include "server/json.h"

namespace pf {
namespace {

double geo(const std::vector<double>& v) { double s = 0; for (double x : v) s += std::log(x); return v.empty() ? 0 : std::exp(s / double(v.size())); }
double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2;
}
double mean(const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / double(v.size()); }

// Bagimsiz isleri tum cekirdeklere dagitir. Sonuclar indekse gore yazildigi icin cikti belirlenimcidir.
void parallelFor(size_t n, const std::function<void(size_t)>& f) {
    const unsigned t = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), 16));
    std::atomic<size_t> next{0}; std::mutex mu; std::string err;
    std::vector<std::thread> th;
    for (unsigned i = 0; i < t; ++i) th.emplace_back([&] {
        for (size_t k; (k = next++) < n;) {
            try { f(k); } catch (const std::exception& e) { std::lock_guard<std::mutex> g(mu); if (err.empty()) err = e.what(); }
        }
    });
    for (auto& x : th) x.join();
    if (!err.empty()) throw std::runtime_error(err);
}

void metricsJson(Json& j, const Metrics& m) {
    j.obj().kv("staticInstr", m.staticInstr).kv("executed", m.ctr.executed).kv("cycles", m.ctr.cycles).kv("loadCycles", m.loadCycles).kv("failedCycles", m.failedCycles)
        .kv("totalCycles", m.totalCycles()).kv("cpi", m.cpi()).kv("memReads", m.ctr.dmemReads).kv("memWrites", m.ctr.dmemWrites)
        .kv("memAccesses", m.memAccesses()).kv("imemReads", m.ctr.imemReads).kv("codeBytes", m.codeBytes).kv("inputBytes", m.inputBytes)
        .kv("dataBytes", m.dataBytes).kv("bytesTransferred", m.bytesTransferred()).kv("branches", m.ctr.branches).kv("taken", m.ctr.taken)
        .kv("notTaken", m.ctr.notTaken).kv("prefetchHits", m.ctr.prefetchHits).kv("prefetchFlushes", m.ctr.prefetchFlushes)
        .kv("portConflicts", m.ctr.portConflicts).kv("dataPrepOps", m.dataPrepOps).kv("dataPrepUs", m.dataPrepUs).kv("codegenUs", m.codegenUs)
        .kv("optimizeUs", m.optimizeUs).kv("siteUs", m.siteUs).kv("siteInferUs", m.siteInferUs).kv("assembleUs", m.assembleUs).kv("aiUs", m.aiUs)
        .kv("simulateUs", m.simulateUs).kv("totalUs", m.totalUs).end();
}
void resultJson(Json& j, const AllocationProblem& p, const AllocationResult& r, const AllocationResult& ref) {
    j.obj().kv("target", r.target).kv("distance", r.distance).kv("matches", r.sameAs(ref)).kv("validation", validateResult(p, r)).end();
}
const char* policyName(SitePolicy s) { return s == SitePolicy::NONE ? "yok" : s == SitePolicy::FIXED ? "sabit kural" : "öğrenilmiş"; }
int changedSites(const RunResult& r) { int n = 0; for (const SiteDecision& d : r.siteDecisions) n += d.applied; return n; }
void runJson(Json& j, const AllocationProblem& p, const RunResult& r, const AllocationResult& ref, const std::string& strategy) {
    j.obj().kv("strategy", strategy).kv("sitePolicy", policyName(r.sitePolicy)).kv("sitesChanged", changedSites(r)).kv("fault", r.fault).kv("settled", r.settledNodes);
    j.key("result"); resultJson(j, p, r.result, ref);
    j.key("metrics"); metricsJson(j, r.metrics);
    j.end();
}
std::string strategyLabel(const RunResult& r) { return r.config.enhancedData ? r.config.strategy.code() : std::string("Geleneksel"); }

// Ana bilgisayar sureleri gurultulu oldugu icin 5 tekrarin ortancasi alinir; dongu sayilari her tekrarda aynidir.
RunResult medianRun(const std::function<RunResult()>& f) {
    std::vector<RunResult> v;
    for (int i = 0; i < 5; ++i) v.push_back(f());
    std::sort(v.begin(), v.end(), [](const RunResult& a, const RunResult& b) { return a.metrics.totalUs < b.metrics.totalUs; });
    return v[2];
}

// ------------------------------------------------------------------ katki ayristirmasi (kademeler)
struct Step { const char* name; const char* category; std::function<RunResult(const AllocationProblem&)> run; };
std::vector<Step> ladder(const Models& m) {
    auto cfg = [](bool pre, bool harv, bool custom) { RunConfig c = configFor(Mode::A); c.cpu.prefetch = pre; c.cpu.harvard = harv; if (custom) { c.cpu = CpuConfig::enhanced(); c.passes = PASS_ALL; } return c; };
    return {
        {"Mod A: ParkISA Base", "taban", [=](const AllocationProblem& p) { return runProblem(p, cfg(false, false, false)); }},
        {"+ öngetirme tamponu (tek kapılı bellek)", "mimari", [=](const AllocationProblem& p) { return runProblem(p, cfg(true, false, false)); }},
        {"+ ayrı komut/veri belleği", "mimari", [=](const AllocationProblem& p) { return runProblem(p, cfg(true, true, false)); }},
        {"+ özel komutlar ve Komut Motoru'nun 7 geçişi", "komut dönüşümü", [=](const AllocationProblem& p) { return runProblem(p, cfg(true, true, true)); }},
        {"+ Veri Motoru düzeni (TAM-BIT-X1)", "veri gösterimi", [&m](const AllocationProblem& p) { RunConfig c = configFor(Mode::B, &m); c.sites = SitePolicy::NONE; return runProblem(p, c); }},
        {"+ eğitimden seçilmiş sabit döngü/dallanma kuralı = B", "komut dönüşümü", [&m](const AllocationProblem& p) { return runProblem(p, controlledConfig('B', p, m)); }},
        {"+ en iyi sabit strateji (erken durma, düzen, açma) = C", "algoritma", [&m](const AllocationProblem& p) { return runProblem(p, controlledConfig('C', p, m)); }},
        {"+ öğrenilmiş komut optimizasyonu = D", "öğrenilmiş", [&m](const AllocationProblem& p) { return runProblem(p, controlledConfig('D', p, m)); }},
        {"+ uyarlamalı strateji seçici = E (Mod C)", "öğrenilmiş", [&m](const AllocationProblem& p) { return runMode(p, Mode::C, &m); }},
    };
}

// ------------------------------------------------------------------ veri kumeleri
void writeCsv(const std::string& file, const Split& d) {
    std::ofstream f(file);
    f << "parmak_izi,N,S,derece,bos_oran,bos_sayi,kapali_oran,S_N,arama_derinligi";
    for (int k = 0; k < STRATEGY_COUNT; ++k) f << ',' << Strategy::fromId(k).code();
    f << '\n';
    for (size_t i = 0; i < d.samples.size(); ++i) {
        const Sample& s = d.samples[i];
        f << hex64(d.fp[i]);
        for (int k = 0; k < FEATURE_COUNT; ++k) f << ',' << s.x[size_t(k)];
        for (double c : s.cost) f << ',' << (long long)(c);
        f << '\n';
    }
}
std::string rowKey(const Sample& s) {
    std::string k;
    char b[40];
    for (double v : s.x) { std::snprintf(b, sizeof b, "%.17g,", v); k += b; }
    for (double v : s.cost) { std::snprintf(b, sizeof b, "%.0f,", v); k += b; }
    return k;
}

struct Eval { double accuracy = 0, within2 = 0, relModel = 0, relStatic = 0, relB = 0, mape = 0; int better = 0, same = 0, worse = 0; };
Eval evaluate(const DecisionTree& t, const std::vector<Sample>& d) {
    Eval e; const double n = double(d.size());
    std::vector<double> rm, rs, rb;
    for (const Sample& s : d) {
        const double best = *std::min_element(s.cost.begin(), s.cost.end());
        const double m = s.cost[size_t(t.choose(s.x))], st = s.cost[size_t(t.bestStatic)], b = s.cost[size_t(MODE_B_STRATEGY.id())];
        e.accuracy += m == best; e.within2 += m <= best * 1.02;
        rm.push_back(m / best); rs.push_back(st / best); rb.push_back(b / best);
        e.mape += std::abs(t.predict(s.x)[size_t(t.choose(s.x))] - m) / m;
        ++(m < st ? e.better : m > st ? e.worse : e.same);
    }
    e.accuracy /= n; e.within2 /= n; e.mape /= n; e.relModel = geo(rm); e.relStatic = geo(rs); e.relB = geo(rb);
    return e;
}
void evalJson(Json& j, const Eval& e) {
    j.obj().kv("accuracy", e.accuracy).kv("within2", e.within2).kv("relModel", e.relModel).kv("relStatic", e.relStatic).kv("relB", e.relB)
        .kv("mape", e.mape).kv("better", e.better).kv("same", e.same).kv("worse", e.worse).end();
}

void writeSiteCsv(const std::string& file, const std::vector<SiteRow>& rows) {
    std::ofstream f(file);
    f << "parmak_izi,senaryo,strateji,tur,gorev,etiket";
    for (const char* n : siteFeatureNames()) { std::string s = n; for (char& c : s) if (c == ',' || c == ' ') c = '_'; f << ',' << s; }
    for (int k = 0; k < MAX_CANDIDATES; ++k) f << ",dongu_" << k << ",yukleme_" << k << ",kelime_" << k;
    f << '\n';
    for (const SiteRow& r : rows) {
        f << hex64(r.fp) << ',' << r.scenario << ',' << Strategy::fromId(r.strategy).code() << ',' << (r.site.kind == SiteKind::LOOP ? "dongu" : "dallanma") << ','
          << r.site.role << ',' << r.site.label;
        for (double v : r.x) f << ',' << v;
        for (int k = 0; k < MAX_CANDIDATES; ++k) {
            if (k < int(r.exec.size()) && std::isfinite(r.exec[size_t(k)])) f << ',' << (long long)r.exec[size_t(k)] << ',' << (long long)r.load[size_t(k)] << ',' << (long long)r.words[size_t(k)];
            else f << ",,,";
        }
        f << '\n';
    }
}

// ------------------------------------------------------------------ komut modeli egitimi
struct SiteEval { double accuracy = 0, relModel = 0, relFixed = 0, relDefault = 0; int rows = 0, better = 0, same = 0, worse = 0; };
SiteEval evalSites(const InstructionModel& m, const std::vector<SiteRow>& rows, SiteKind kind) {
    SiteEval e; std::vector<double> rm, rf, rd;
    for (const SiteRow& r : rows) {
        if (r.site.kind != kind) continue;
        const auto rel = relativeCosts(r);
        int c = m.tree(kind).choose(r.x);
        if (!std::isfinite(r.exec[size_t(c)])) c = 0;                 // uygulamada gecersiz aday secilmez
        int fx = m.fixed[size_t(r.strategy)][size_t(kind)][size_t(r.site.role)];
        if (!std::isfinite(r.exec[size_t(fx)])) fx = 0;
        rm.push_back(rel[size_t(c)]); rf.push_back(rel[size_t(fx)]); rd.push_back(rel[0]);
        e.accuracy += rel[size_t(c)] <= 1.0 + 1e-12;
        ++(rel[size_t(c)] < rel[size_t(fx)] - 1e-12 ? e.better : rel[size_t(c)] > rel[size_t(fx)] + 1e-12 ? e.worse : e.same);
        ++e.rows;
    }
    if (e.rows) e.accuracy /= e.rows;
    e.relModel = geo(rm); e.relFixed = geo(rf); e.relDefault = geo(rd);
    return e;
}
void siteEvalJson(Json& j, const SiteEval& e) {
    j.obj().kv("rows", e.rows).kv("accuracy", e.accuracy).kv("relModel", e.relModel).kv("relFixed", e.relFixed).kv("relDefault", e.relDefault)
        .kv("better", e.better).kv("same", e.same).kv("worse", e.worse).end();
}

InstructionModel trainInstructionModel(const std::vector<SiteRow>& tr, const std::vector<SiteRow>& va, Json& j) {
    InstructionModel m;
    // 1) Sabit kural: her (strateji, tur, gorev) icin egitim kumesinde toplam goreli maliyeti en dusuk aday.
    std::map<std::tuple<int, int, int>, std::vector<double>> sum;
    for (const SiteRow& r : tr) {
        auto& s = sum[{r.strategy, int(r.site.kind), r.site.role}];
        const auto rel = relativeCosts(r);
        if (s.empty()) s.assign(rel.size(), 0.0);
        for (size_t k = 0; k < rel.size(); ++k) s[k] += rel[k];
    }
    for (const auto& [key, s] : sum) m.fixed[size_t(std::get<0>(key))][size_t(std::get<1>(key))][size_t(std::get<2>(key))] = int(std::min_element(s.begin(), s.end()) - s.begin());
    // 2) Iki agac (dongu, dallanma): derinlik ve yaprak dogrulama kumesiyle secilir.
    j.key("grid").arr();
    for (SiteKind kind : {SiteKind::LOOP, SiteKind::BRANCH}) {
        std::vector<SiteFeatures> x; std::vector<std::vector<double>> rel;
        for (const SiteRow& r : tr) if (r.site.kind == kind) { x.push_back(r.x); rel.push_back(relativeCosts(r)); }
        struct Cand { CostTree t; int depth, leaf; double loss; };
        std::vector<Cand> cand;
        for (int depth = 1; depth <= 6; ++depth) for (int leaf : {20, 50, 100}) {
            InstructionModel probe = m; CostTree t; t.train(x, rel, depth, leaf);
            (kind == SiteKind::LOOP ? probe.loop : probe.branch) = t;          // degerlendirme yalnizca bu turun agacini kullanir
            const SiteEval e = evalSites(probe, va, kind);
            j.obj().kv("kind", kind == SiteKind::LOOP ? "döngü" : "dallanma").kv("depth", depth).kv("minLeaf", leaf).kv("relModel", e.relModel).kv("accuracy", e.accuracy).end();
            cand.push_back({t, depth, leaf, e.relModel});
        }
        double lowest = 1e18; for (const Cand& c : cand) lowest = std::min(lowest, c.loss);
        const Cand* pick = nullptr;          // en iyi dogrulama kaybinin 0.0001 yakinindaki EN BASIT agac
        for (const Cand& c : cand) if (c.loss <= lowest + 1e-4 && (!pick || c.depth < pick->depth || (c.depth == pick->depth && c.leaf > pick->leaf))) pick = &c;
        if (kind == SiteKind::LOOP) { m.loop = pick->t; m.loopDepth = pick->depth; m.loopLeaf = pick->leaf; }
        else { m.branch = pick->t; m.branchDepth = pick->depth; m.branchLeaf = pick->leaf; }
    }
    j.end();
    m.trainingRows = int(tr.size()); m.trainingSeed = SEED_TRAIN;
    std::set<uint64_t> sc; for (const SiteRow& r : tr) sc.insert(r.fp);
    m.trainingScenarios = int(sc.size());
    return m;
}

void datasetJson(Json& j, const std::array<Split, 3>& s) {
    std::set<uint64_t> a(s[0].fp.begin(), s[0].fp.end()), b(s[1].fp.begin(), s[1].fp.end()), c(s[2].fp.begin(), s[2].fp.end());
    auto inter = [](const std::set<uint64_t>& x, const std::set<uint64_t>& y) { int n = 0; for (uint64_t v : x) n += int(y.count(v)); return n; };
    std::set<std::string> ra, rc; for (const Sample& x : s[0].samples) ra.insert(rowKey(x)); for (const Sample& x : s[2].samples) rc.insert(rowKey(x));
    int rowOverlap = 0; for (const auto& k : rc) rowOverlap += int(ra.count(k));
    std::set<std::vector<double>> fa; for (const Sample& x : s[0].samples) fa.insert(std::vector<double>(x.x.begin(), x.x.end()));
    int featOverlap = 0; for (const Sample& x : s[2].samples) featOverlap += int(fa.count(std::vector<double>(x.x.begin(), x.x.end())));
    j.key("dataset").obj().kv("train", s[0].fp.size()).kv("valid", s[1].fp.size()).kv("test", s[2].fp.size())
        .kv("uniqueTrain", a.size()).kv("uniqueValid", b.size()).kv("uniqueTest", c.size())
        .kv("overlapTrainValid", inter(a, b)).kv("overlapTrainTest", inter(a, c)).kv("overlapValidTest", inter(b, c)).kv("rowOverlapTrainTest", rowOverlap)
        .kv("sameFeatureVectorTrainTest", featOverlap)
        .kv("rejectedFingerprint", s[0].rejectedFingerprint + s[1].rejectedFingerprint + s[2].rejectedFingerprint)
        .kv("rejectedRow", s[0].rejectedRow + s[1].rejectedRow + s[2].rejectedRow).end();
}
}  // namespace

// ------------------------------------------------------------------ genel islevler
uint64_t fingerprint(const AllocationProblem& p) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](int64_t v) { for (int i = 0; i < 8; ++i) { h ^= uint64_t(v >> (8 * i)) & 0xFF; h *= 1099511628211ull; } };
    mix(p.nodes); mix(p.source);
    std::vector<std::tuple<int, int, int, int>> arcs;
    for (const Arc& a : p.arcs) arcs.emplace_back(a.from, a.to, a.weight, a.blocked);
    std::sort(arcs.begin(), arcs.end());
    mix(int64_t(arcs.size()));
    for (const auto& [f, t, w, b] : arcs) { mix(f); mix(t); mix(w); mix(b); }
    mix(int64_t(p.targets.size()));
    for (const Target& t : p.targets) { mix(t.node); mix(t.weight); mix(t.free); }
    return h;
}
std::string hex64(uint64_t v) { char b[20]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)v); return b; }

Sample measure(const AllocationProblem& p) {
    Sample s; s.x = extractFeatures(p);
    for (int k = 0; k < STRATEGY_COUNT; ++k) {
        RunConfig c = configFor(Mode::B); c.strategy = Strategy::fromId(k); c.sites = SitePolicy::NONE;
        s.cost[size_t(k)] = ineligibleReason(p, c.strategy).empty() ? double(runProblem(p, c).metrics.totalCycles()) : 1e15;
    }
    return s;
}

std::array<Split, 3> makeSplits(int nTrain, int nValid, int nTest) {
    std::array<Split, 3> out;
    const unsigned seeds[3] = {SEED_TRAIN, SEED_VALID, SEED_TEST};
    const int want[3] = {nTrain, nValid, nTest};
    std::set<uint64_t> seenFp; std::set<std::string> seenRow;
    for (int s = 0; s < 3; ++s) {
        Split& d = out[size_t(s)];
        std::mt19937 g(seeds[s]);
        while (int(d.samples.size()) < want[s]) {
            std::vector<Scenario> batch; std::vector<uint64_t> fps;
            while (int(d.samples.size() + batch.size()) < want[s]) {           // parmak izi tekil adaylar
                Scenario sc = randomScenario(g);
                const uint64_t fp = fingerprint(sc.problem);
                if (!seenFp.insert(fp).second) { ++d.rejectedFingerprint; continue; }
                batch.push_back(std::move(sc)); fps.push_back(fp);
            }
            std::vector<Sample> m(batch.size());
            parallelFor(batch.size(), [&](size_t i) { m[i] = measure(batch[i].problem); });
            for (size_t i = 0; i < batch.size(); ++i) {                        // ozdes olcum satiri da tek kez
                if (!seenRow.insert(rowKey(m[i])).second) { ++d.rejectedRow; continue; }
                d.scenarios.push_back(batch[i]); d.fp.push_back(fps[i]); d.samples.push_back(m[i]);
            }
        }
    }
    return out;
}

std::vector<SiteRow> measureSites(const AllocationProblem& p, uint64_t fp, int scenario, int& rejected) {
    std::vector<SiteRow> rows;
    const AllocationResult ref = solveReference(p);
    for (int st = 0; st < STRATEGY_COUNT; ++st) {
        RunConfig cfg = configFor(Mode::B); cfg.strategy = Strategy::fromId(st); cfg.sites = SitePolicy::NONE;
        if (!ineligibleReason(p, cfg.strategy).empty()) continue;
        const RunResult base = runProblem(p, cfg);
        if (!base.fault.empty() || !base.result.sameAs(ref)) throw std::runtime_error("ölçüm: belirlenimci program referansla uyuşmuyor");
        const SiteContext ctx{&p, cfg.strategy, base.image.words.size()};
        // Bolgeler cikarimdaki SIRAYLA islenir; her bolge, onceki bolgelerde olculen en iyi aday uygulanmis
        // GUNCEL program uzerinde olculur. Boylece kod buyumesinin yukleme suresine birlikte etkisi gorulur.
        std::vector<AsmInstr> cur = base.engineCode; RunResult curRun = base;
        for (const Site& s : findSites(base.engineCode)) {
            SiteRow r; r.fp = fp; r.scenario = scenario; r.strategy = st; r.site = s; r.x = siteFeatures(s, cur, ctx);
            const int n = candidateCount(s.kind);
            r.exec.assign(size_t(n), NAN); r.load.assign(size_t(n), NAN); r.words.assign(size_t(n), NAN);
            RunResult bestRun = curRun; std::vector<AsmInstr> bestCode = cur;
            for (int k = 0; k < n; ++k) {
                RunResult t = curRun; std::vector<AsmInstr> code = cur;
                if (k > 0) {
                    if (!applyCandidate(code, s, k)) continue;                // aday bu programda uygulanamaz
                    t.finalCode = code;
                    executeRun(t, p);
                    // Hatali, erken duran ya da farkli sonuc veren aday olcum olarak KULLANILMAZ.
                    if (!t.fault.empty() || !t.result.sameAs(ref) || !validateResult(p, t.result).empty()) { ++rejected; continue; }
                }
                r.exec[size_t(k)] = double(t.metrics.ctr.cycles); r.load[size_t(k)] = double(t.metrics.loadCycles); r.words[size_t(k)] = double(t.metrics.staticInstr);
                if (t.metrics.totalCycles() < bestRun.metrics.totalCycles()) { bestRun = std::move(t); bestCode = std::move(code); }
            }
            cur = std::move(bestCode); curRun = std::move(bestRun);
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

std::vector<double> relativeCosts(const SiteRow& r) {
    double best = 1e300;
    for (size_t k = 0; k < r.exec.size(); ++k) if (std::isfinite(r.exec[k])) best = std::min(best, r.total(int(k)));
    std::vector<double> rel(r.exec.size(), 2.0);
    for (size_t k = 0; k < r.exec.size(); ++k) if (std::isfinite(r.exec[k])) rel[k] = std::min(2.0, r.total(int(k)) / best);
    return rel;
}

void trainAndEvaluate(const std::string& root, int nTrain, int nValid, int nTest) {
    std::cout << "Senaryo kumeleri uretiliyor ve 8 stratejiyle olculuyor: " << nTrain << " / " << nValid << " / " << nTest << " ...\n" << std::flush;
    const auto sp = makeSplits(nTrain, nValid, nTest);
    const Split &tr = sp[0], &va = sp[1], &te = sp[2];
    writeCsv(root + "/data/training.csv", tr); writeCsv(root + "/data/validation.csv", va); writeCsv(root + "/data/test.csv", te);

    // ---------------- 1) strateji secici (onceki surumle ayni algoritma)
    Json j; j.obj().kv("nTrain", nTrain).kv("nValid", nValid).kv("nTest", nTest).kv("seedTrain", SEED_TRAIN).kv("seedValid", SEED_VALID).kv("seedTest", SEED_TEST);
    datasetJson(j, sp);
    struct Candidate { DecisionTree tree; int depth, leaf; double loss; };
    std::vector<Candidate> cand;
    j.key("validation").arr();
    for (int depth = 1; depth <= 6; ++depth) for (int leaf : {10, 25, 50}) {
        DecisionTree t; t.train(tr.samples, depth, leaf);
        const Eval e = evaluate(t, va.samples);
        std::printf("  strateji agaci: derinlik %d  yaprak>=%-3d  dogrulama goreli maliyet %.4f\n", depth, leaf, e.relModel);
        j.obj().kv("depth", depth).kv("minLeaf", leaf).kv("relModel", e.relModel).kv("accuracy", e.accuracy).end();
        cand.push_back({t, depth, leaf, e.relModel});
    }
    j.end();
    double lowest = 1e18; for (const Candidate& c : cand) lowest = std::min(lowest, c.loss);
    const Candidate* pick = nullptr;
    for (const Candidate& c : cand) if (c.loss <= lowest + 0.001 && (!pick || c.depth < pick->depth || (c.depth == pick->depth && c.leaf > pick->leaf))) pick = &c;
    DecisionTree best = pick->tree; const int bestDepth = pick->depth, bestLeaf = pick->leaf;
    best.trainingSeed = SEED_TRAIN;
    const Eval etr = evaluate(best, tr.samples), ete = evaluate(best, te.samples);
    j.kv("depth", bestDepth).kv("minLeaf", bestLeaf).kv("bestStatic", Strategy::fromId(best.bestStatic).code()).kv("modeB", MODE_B_STRATEGY.code());
    j.key("train"); evalJson(j, etr);
    j.key("test"); evalJson(j, ete);
    j.key("strategies").arr();
    for (int k = 0; k < STRATEGY_COUNT; ++k) {
        std::vector<double> rel; int wins = 0, chosen = 0;
        for (const Sample& s : te.samples) {
            const double m = *std::min_element(s.cost.begin(), s.cost.end());
            rel.push_back(std::min(s.cost[size_t(k)] / m, 1e3)); wins += s.cost[size_t(k)] == m; chosen += best.choose(s.x) == k;
        }
        j.obj().kv("code", Strategy::fromId(k).code()).kv("describe", Strategy::fromId(k).describe()).kv("rel", geo(rel)).kv("wins", wins).kv("chosen", chosen).end();
    }
    j.end().key("points").arr();
    for (const Sample& s : te.samples) {
        const int c = best.choose(s.x);
        j.arr().val(best.predict(s.x)[size_t(c)]).val(s.cost[size_t(c)]).val(*std::min_element(s.cost.begin(), s.cost.end())).val(s.cost[size_t(best.bestStatic)]).end();
    }
    j.end();
    std::vector<size_t> ord(te.samples.size());
    for (size_t i = 0; i < ord.size(); ++i) ord[i] = i;
    auto gain = [&](size_t i) { const Sample& s = te.samples[i]; return s.cost[size_t(best.bestStatic)] / s.cost[size_t(best.choose(s.x))]; };
    std::sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return gain(a) < gain(b); });
    j.key("cases").arr();
    auto put = [&](size_t i, const char* kind) {
        const Sample& s = te.samples[i]; const Scenario& sc = te.scenarios[i]; const int c = best.choose(s.x);
        const int o = int(std::min_element(s.cost.begin(), s.cost.end()) - s.cost.begin());
        j.obj().kv("kind", kind).kv("nodes", sc.problem.nodes).kv("spaces", sc.problem.targets.size()).kv("occupancy", sc.occupancy).kv("pattern", sc.pattern)
            .kv("chosen", Strategy::fromId(c).code()).kv("best", Strategy::fromId(o).code()).kv("cost", s.cost[size_t(c)]).kv("bestCost", s.cost[size_t(o)])
            .kv("staticCost", s.cost[size_t(best.bestStatic)]).end();
    };
    for (size_t k = 0; k < 4 && k < ord.size(); ++k) put(ord[k], "kayıp");
    for (size_t k = 0; k < 4 && k < ord.size(); ++k) put(ord[ord.size() - 1 - k], "kazanç");
    j.end().end();
    if (!best.save(root + "/models/strategy_tree.txt")) std::cerr << "model yazilamadi\n";
    std::ofstream(root + "/models/evaluation.json") << j.str();
    std::printf("Strateji agaci: derinlik %d, yaprak>=%d, %zu dugum. En iyi sabit strateji: %s\n", bestDepth, bestLeaf, best.nodes().size(), Strategy::fromId(best.bestStatic).code().c_str());
    std::printf("  test: dogruluk %.1f%%, goreli maliyet AI %.4f | en iyi sabit %.4f | Mod B %.4f; sabite gore %d iyi, %d ayni, %d kotu\n",
                ete.accuracy * 100, ete.relModel, ete.relStatic, ete.relB, ete.better, ete.same, ete.worse);

    // ---------------- 2) ogrenilmis komut optimizasyonu: bolge orneklemleri gercek calistirmalardan
    std::cout << "Komut bolgeleri olculuyor (her uygun strateji x bolge x aday)...\n" << std::flush;
    std::array<std::vector<SiteRow>, 3> rows; int rejected = 0;
    for (int s = 0; s < 3; ++s) {
        std::vector<std::vector<SiteRow>> per(sp[size_t(s)].scenarios.size());
        std::vector<int> rej(per.size(), 0);
        parallelFor(per.size(), [&](size_t i) { per[i] = measureSites(sp[size_t(s)].scenarios[i].problem, sp[size_t(s)].fp[i], int(i), rej[i]); });
        for (size_t i = 0; i < per.size(); ++i) { rows[size_t(s)].insert(rows[size_t(s)].end(), per[i].begin(), per[i].end()); rejected += rej[i]; }
    }
    writeSiteCsv(root + "/data/instr_training.csv", rows[0]); writeSiteCsv(root + "/data/instr_validation.csv", rows[1]); writeSiteCsv(root + "/data/instr_test.csv", rows[2]);
    Json k; k.obj().kv("trainRows", rows[0].size()).kv("validRows", rows[1].size()).kv("testRows", rows[2].size()).kv("rejectedCandidates", rejected);
    InstructionModel im = trainInstructionModel(rows[0], rows[1], k);
    k.kv("loopDepth", im.loopDepth).kv("loopLeaf", im.loopLeaf).kv("branchDepth", im.branchDepth).kv("branchLeaf", im.branchLeaf)
     .kv("loopNodes", im.loop.nodes().size()).kv("branchNodes", im.branch.nodes().size());
    for (SiteKind kind : {SiteKind::LOOP, SiteKind::BRANCH}) {
        const char* nm = kind == SiteKind::LOOP ? "loop" : "branch";
        k.key(std::string(nm) + "Train"); siteEvalJson(k, evalSites(im, rows[0], kind));
        k.key(std::string(nm) + "Test"); siteEvalJson(k, evalSites(im, rows[2], kind));
    }
    // Gorev bazinda test ozetleri: bolge sayisi, modelin varsayilan disi secim orani, goreli maliyetler
    k.key("roles").arr();
    for (SiteKind kind : {SiteKind::LOOP, SiteKind::BRANCH}) for (int role = 0; role < ROLE_COUNT; ++role) {
        std::vector<double> rm, rf, rd; int nonDefault = 0, n = 0; std::vector<int> best(size_t(candidateCount(kind)), 0);
        for (const SiteRow& r : rows[2]) {
            if (r.site.kind != kind || r.site.role != role) continue;
            const auto rel = relativeCosts(r); int c = im.tree(kind).choose(r.x); if (!std::isfinite(r.exec[size_t(c)])) c = 0;
            int fx = im.fixed[size_t(r.strategy)][size_t(kind)][size_t(role)]; if (!std::isfinite(r.exec[size_t(fx)])) fx = 0;
            rm.push_back(rel[size_t(c)]); rf.push_back(rel[size_t(fx)]); rd.push_back(rel[0]); nonDefault += c != 0; ++n;
            ++best[size_t(std::min_element(rel.begin(), rel.end()) - rel.begin())];
        }
        if (!n) continue;
        k.obj().kv("kind", kind == SiteKind::LOOP ? "döngü" : "dallanma").kv("role", roleName(role)).kv("rows", n).kv("nonDefault", nonDefault)
            .kv("relModel", geo(rm)).kv("relFixed", geo(rf)).kv("relDefault", geo(rd)).key("bestCounts").arr();
        for (int b : best) k.val(b);
        k.end().end();
    }
    k.end().key("fixed").arr();
    for (int st = 0; st < STRATEGY_COUNT; ++st) for (SiteKind kind : {SiteKind::LOOP, SiteKind::BRANCH}) for (int role = 0; role < ROLE_COUNT; ++role) {
        bool seen = false; for (const SiteRow& r : rows[0]) seen = seen || (r.strategy == st && r.site.kind == kind && r.site.role == role);
        if (seen) k.obj().kv("strategy", Strategy::fromId(st).code()).kv("kind", kind == SiteKind::LOOP ? "döngü" : "dallanma").kv("role", roleName(role))
                       .kv("choice", candidateName(kind, im.fixed[size_t(st)][size_t(kind)][size_t(role)])).end();
    }
    k.end().end();
    if (!im.save(root + "/models/instruction_model.txt")) std::cerr << "komut modeli yazilamadi\n";
    std::ofstream(root + "/models/instruction_evaluation.json") << k.str();
    for (SiteKind kind : {SiteKind::LOOP, SiteKind::BRANCH}) {
        const SiteEval e = evalSites(im, rows[2], kind);
        std::printf("Komut modeli (%s): %zu dugum; test %d bolge, dogru aday %.1f%%, goreli maliyet model %.5f | sabit kural %.5f | donusumsuz %.5f; sabite gore %d iyi %d ayni %d kotu\n",
                    kind == SiteKind::LOOP ? "dongu" : "dallanma", im.tree(kind).nodes().size(), e.rows, e.accuracy * 100, e.relModel, e.relFixed, e.relDefault, e.better, e.same, e.worse);
    }
    std::printf("Reddedilen (hatali/farkli sonuc veren) aday olcumu: %d\n", rejected);
}

// ------------------------------------------------------------------ kontrollu karsilastirma
int fixedStrategyFor(const AllocationProblem& p, const DecisionTree& t) {
    const int s = t.ready() ? t.bestStatic : MODE_B_STRATEGY.id();
    for (int c : {s, s & ~4, s & ~1, s & ~5, 0}) if (ineligibleReason(p, Strategy::fromId(c)).empty()) return c;
    return 0;
}
RunConfig controlledConfig(char k, const AllocationProblem& p, const Models& m) {
    if (k == 'A') return configFor(Mode::A);
    RunConfig c = configFor(Mode::B, &m);              // Enhanced, 7 gecis, sabit bolge kurali, TAM-BIT-X1
    if (k == 'C' || k == 'D') c.strategy = Strategy::fromId(fixedStrategyFor(p, m.strategy));
    if (k == 'D') c.sites = SitePolicy::LEARNED;
    return c;
}
OracleRun oracleRun(const AllocationProblem& p, const Models& m) {
    OracleRun best; best.total = UINT64_MAX;
    const AllocationResult ref = solveReference(p);
    auto consider = [&](RunResult&& r, int st, const std::string& how) {
        if (!r.fault.empty() || !r.result.sameAs(ref)) return;
        if (r.metrics.totalCycles() < best.total) { best.total = r.metrics.totalCycles(); best.strategy = st; best.how = how; best.run = std::move(r); }
    };
    for (int st = 0; st < STRATEGY_COUNT; ++st) {
        if (!ineligibleReason(p, Strategy::fromId(st)).empty()) continue;
        RunConfig cfg = configFor(Mode::B, &m); cfg.strategy = Strategy::fromId(st);
        for (SitePolicy pol : {SitePolicy::NONE, SitePolicy::FIXED, SitePolicy::LEARNED}) { cfg.sites = pol; consider(runProblem(p, cfg), st, policyName(pol)); }
        // Her bolge icin ayri ayri olculen en iyi aday, sonra birlesimi olculur.
        cfg.sites = SitePolicy::NONE;
        const RunResult base = runProblem(p, cfg);
        const auto sites = findSites(base.engineCode);
        std::vector<int> choice(sites.size(), 0);
        for (size_t i = 0; i < sites.size(); ++i) {
            uint64_t bc = base.metrics.totalCycles();
            for (int k = 1; k < candidateCount(sites[i].kind); ++k) {
                RunResult t = base; t.finalCode = base.engineCode;
                if (!applyCandidate(t.finalCode, sites[i], k)) continue;
                executeRun(t, p);
                if (t.fault.empty() && t.result.sameAs(ref) && t.metrics.totalCycles() < bc) { bc = t.metrics.totalCycles(); choice[i] = k; }
            }
        }
        RunResult t = base; t.finalCode = applyChoices(base.engineCode, sites, choice); executeRun(t, p);
        consider(std::move(t), st, "bölge başına ölçülen en iyi");
    }
    return best;
}

namespace {
struct Rec { Metrics m; std::string strategy; bool ok = false; int changed = 0; };
Rec rec(const AllocationProblem& p, const RunResult& r, const AllocationResult& ref) {
    return {r.metrics, strategyLabel(r), r.fault.empty() && r.result.sameAs(ref) && validateResult(p, r.result).empty(), changedSites(r)};
}
void aggregateJson(Json& j, const std::vector<Rec>& v) {
    auto col = [&](const std::function<double(const Metrics&)>& f) { std::vector<double> x; for (const Rec& r : v) x.push_back(f(r.m)); return x; };
    auto put = [&](const char* name, const std::function<double(const Metrics&)>& f) { const auto x = col(f); j.key(name).obj().kv("mean", mean(x)).kv("median", median(x)).kv("sum", std::accumulate(x.begin(), x.end(), 0.0)).end(); };
    int ok = 0, changed = 0; for (const Rec& r : v) { ok += r.ok; changed += r.changed; }
    j.obj().kv("n", v.size()).kv("correct", ok).kv("sitesChanged", changed);
    put("executed", [](const Metrics& m) { return double(m.ctr.executed); }); put("staticInstr", [](const Metrics& m) { return double(m.staticInstr); });
    put("cycles", [](const Metrics& m) { return double(m.ctr.cycles); }); put("loadCycles", [](const Metrics& m) { return double(m.loadCycles); });
    put("totalCycles", [](const Metrics& m) { return double(m.totalCycles()); }); put("memAccesses", [](const Metrics& m) { return double(m.memAccesses()); });
    put("branches", [](const Metrics& m) { return double(m.ctr.branches); }); put("taken", [](const Metrics& m) { return double(m.ctr.taken); });
    put("prefetchHits", [](const Metrics& m) { return double(m.ctr.prefetchHits); }); put("prefetchFlushes", [](const Metrics& m) { return double(m.ctr.prefetchFlushes); });
    put("codeBytes", [](const Metrics& m) { return double(m.codeBytes); }); put("inputBytes", [](const Metrics& m) { return double(m.inputBytes); });
    put("optimizeUs", [](const Metrics& m) { return m.optimizeUs; }); put("siteUs", [](const Metrics& m) { return m.siteUs; });
    put("siteInferUs", [](const Metrics& m) { return m.siteInferUs; }); put("aiUs", [](const Metrics& m) { return m.aiUs; }); put("totalUs", [](const Metrics& m) { return m.totalUs; });
    j.end();
}
// x'e gore y'nin hizlanmasi (x/y > 1: y daha az dongu)
void pairJson(Json& j, const std::vector<Rec>& x, const std::vector<Rec>& y) {
    std::vector<double> r; int win = 0, tie = 0, loss = 0; double sx = 0, sy = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double a = double(x[i].m.totalCycles()), b = double(y[i].m.totalCycles());
        r.push_back(a / b); sx += a; sy += b; ++(b < a ? win : b > a ? loss : tie);
    }
    j.obj().kv("geoSpeedup", geo(r)).kv("meanSpeedup", mean(r)).kv("medianSpeedup", median(r)).kv("totalRatio", sx / sy)
        .kv("worst", r.empty() ? 0 : *std::min_element(r.begin(), r.end())).kv("best", r.empty() ? 0 : *std::max_element(r.begin(), r.end()))
        .kv("wins", win).kv("ties", tie).kv("losses", loss).end();
}
}  // namespace

std::string runBenchmark(const Models& m, const std::string& root) {
    Json j; j.obj();
    j.key("configs").arr();
    const char* CFG[][2] = {{"A", "ParkISA Base, geleneksel assembly ve veri (Mod A)"},
                            {"B", "Enhanced + belirlenimci komut optimizasyonu (7 geçiş + eğitimden seçilmiş sabit döngü/dallanma kuralı), A ile aynı arama: TAM-BIT-X1 (Mod B)"},
                            {"C", "B + eğitimde en iyi sabit strateji (gelişmiş arama ve veri düzeni), sabit kural"},
                            {"D", "C ile aynı mimari, arama, veri düzeni ve bellek; yalnızca döngü/dallanma kararlarını öğrenilmiş model verir"},
                            {"E", "Tam uyarlamalı sistem: strateji seçici + öğrenilmiş komut optimizasyonu (Mod C)"},
                            {"F", "Çevrimdışı en iyi (oracle): 8 strateji × {dönüşümsüz, sabit kural, öğrenilmiş, bölge başına ölçülen en iyi} arasından ölçülen en düşük"}};
    for (auto& c : CFG) j.obj().kv("key", c[0]).kv("desc", c[1]).end();
    j.end();

    // ---------------- sabit senaryolar
    const std::vector<Scenario> sc = namedScenarios();
    std::vector<std::vector<double>> tot(6);
    j.key("scenarios").arr();
    for (const Scenario& s : sc) {
        const AllocationProblem& p = s.problem;
        const AllocationResult ref = solveReference(p);
        std::vector<RunResult> runs;
        for (char k : {'A', 'B', 'C', 'D'}) runs.push_back(medianRun([&] { return runProblem(p, controlledConfig(k, p, m)); }));
        runs.push_back(medianRun([&] { return runMode(p, Mode::C, &m); }));
        OracleRun o = oracleRun(p, m);
        runs.push_back(o.run);
        j.obj().kv("name", s.name).kv("nodes", p.nodes).kv("arcs", p.arcs.size()).kv("spaces", p.targets.size()).kv("occupancy", s.occupancy).kv("pattern", s.pattern);
        j.key("reference").obj().kv("target", ref.target).kv("distance", ref.distance).end();
        j.key("runs").obj();
        for (size_t i = 0; i < runs.size(); ++i) {
            j.key(std::string(1, char('A' + i)));
            runJson(j, p, runs[i], ref, i == 5 ? strategyLabel(runs[i]) + " (" + o.how + ")" : strategyLabel(runs[i]));
            tot[i].push_back(double(runs[i].metrics.totalCycles()));
        }
        j.end().kv("aiPredicted", runs[4].ai.predicted[size_t(runs[4].ai.chosen)]).end();
    }
    j.end();
    auto sp = [&](size_t a, size_t b) { std::vector<double> r; for (size_t i = 0; i < tot[a].size(); ++i) r.push_back(tot[a][i] / tot[b][i]); return geo(r); };
    j.key("summary").obj().kv("AB", sp(0, 1)).kv("BC", sp(1, 2)).kv("CD", sp(2, 3)).kv("DE", sp(3, 4)).kv("CE", sp(2, 4)).kv("BE", sp(1, 4)).kv("AE", sp(0, 4))
        .kv("EF", sp(4, 5)).kv("DF", sp(3, 5)).kv("staticStrategy", Strategy::fromId(m.strategy.bestStatic).code()).end();

    // ---------------- kademeli katki: sabit senaryolar
    auto ladderJson = [&](const std::vector<const AllocationProblem*>& probs) {
        j.arr();
        std::vector<double> prev, base;
        for (const Step& st : ladder(m)) {
            std::vector<double> t(probs.size()), c(probs.size()); std::vector<int> ok(probs.size(), 0); std::vector<uint64_t> conf(probs.size(), 0);
            parallelFor(probs.size(), [&](size_t i) {
                const RunResult r = st.run(*probs[i]);
                t[i] = double(r.metrics.totalCycles()); c[i] = double(r.metrics.ctr.cycles); conf[i] = r.metrics.ctr.portConflicts;
                ok[i] = r.fault.empty() && r.result.sameAs(solveReference(*probs[i]));
            });
            if (base.empty()) base = t;
            std::vector<double> fromA, fromPrev;
            for (size_t i = 0; i < t.size(); ++i) { fromA.push_back(base[i] / t[i]); fromPrev.push_back((prev.empty() ? base[i] : prev[i]) / t[i]); }
            j.obj().kv("name", st.name).kv("category", st.category).kv("geoCycles", geo(c)).kv("geoTotal", geo(t)).kv("fromA", geo(fromA)).kv("step", geo(fromPrev))
                .kv("portConflicts", std::accumulate(conf.begin(), conf.end(), uint64_t(0))).kv("correct", std::accumulate(ok.begin(), ok.end(), 0)).end();
            prev = t;
        }
        j.end();
    };
    { std::vector<const AllocationProblem*> v; for (const Scenario& s : sc) v.push_back(&s.problem); j.key("ladder"); ladderJson(v); }

    // ---------------- kontrollu karsilastirma: gorulmemis test kumesi (egitimle ayni ureteç, ayrik parmak izleri)
    std::cout << "Test kumesi yeniden uretiliyor...\n" << std::flush;
    const auto splits = makeSplits(2000, 500, 500);
    const Split& te = splits[2];
    const size_t n = te.scenarios.size();
    std::array<std::vector<Rec>, 6> R; for (auto& v : R) v.resize(n);
    std::vector<std::string> fStrategy(n);
    std::cout << "Kontrollu A-F karsilastirmasi: " << n << " senaryo...\n" << std::flush;
    parallelFor(n, [&](size_t i) {
        const AllocationProblem& p = te.scenarios[i].problem; const AllocationResult ref = solveReference(p);
        int k = 0;
        for (char c : {'A', 'B', 'C', 'D'}) R[size_t(k++)][i] = rec(p, runProblem(p, controlledConfig(c, p, m)), ref);
        R[4][i] = rec(p, runMode(p, Mode::C, &m), ref);
        OracleRun o = oracleRun(p, m);
        R[5][i] = rec(p, o.run, ref); fStrategy[i] = o.run.config.strategy.code() + " / " + o.how;
    });
    {
        std::ofstream f(root + "/data/controlled_test.csv");
        f << "parmak_izi,N,S,doluluk,A,B,C,D,E,F,C_strateji,E_strateji,F_secim,D_degisen_bolge\n";
        for (size_t i = 0; i < n; ++i) {
            f << hex64(te.fp[i]) << ',' << te.scenarios[i].problem.nodes << ',' << te.scenarios[i].problem.targets.size() << ',' << te.scenarios[i].occupancy;
            for (int c = 0; c < 6; ++c) f << ',' << R[size_t(c)][i].m.totalCycles();
            f << ',' << R[2][i].strategy << ',' << R[4][i].strategy << ',' << fStrategy[i] << ',' << R[3][i].changed << '\n';
        }
    }
    j.key("controlled").obj().kv("n", n).kv("seed", SEED_TEST).key("configs").obj();
    for (int c = 0; c < 6; ++c) { j.key(std::string(1, char('A' + c))); aggregateJson(j, R[size_t(c)]); }
    j.end().key("pairs").obj();
    const std::pair<int, int> P[] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 4}, {0, 4}, {3, 5}, {2, 5}, {4, 5}};
    for (const auto& [a, b] : P) { j.key(std::string(1, char('A' + a)) + std::string(1, char('A' + b))); pairJson(j, R[size_t(a)], R[size_t(b)]); }
    j.end();
    {   // D'nin en cok kazandigi / kaybettigi senaryolar (C'ye gore)
        std::vector<size_t> ord(n); for (size_t i = 0; i < n; ++i) ord[i] = i;
        auto g = [&](size_t i) { return double(R[2][i].m.totalCycles()) / double(R[3][i].m.totalCycles()); };
        std::sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return g(a) < g(b); });
        j.key("cdCases").arr();
        auto put = [&](size_t i, const char* kind) {
            const Scenario& s = te.scenarios[i];
            j.obj().kv("kind", kind).kv("nodes", s.problem.nodes).kv("spaces", s.problem.targets.size()).kv("occupancy", s.occupancy).kv("pattern", s.pattern)
                .kv("C", R[2][i].m.totalCycles()).kv("D", R[3][i].m.totalCycles()).kv("F", R[5][i].m.totalCycles()).kv("strategy", R[2][i].strategy).end();
        };
        for (size_t k = 0; k < 3 && k < n; ++k) put(ord[k], "kayıp");
        for (size_t k = 0; k < 3 && k < n; ++k) put(ord[n - 1 - k], "kazanç");
        j.end();
    }
    j.end();
    { std::vector<const AllocationProblem*> v; for (const Scenario& s : te.scenarios) v.push_back(&s.problem); j.key("ladderTest"); ladderJson(v); }

    // ---------------- gecis cikarma deneyi: Mod B'den tek bir gecis kaldirilinca dongu artisi
    j.key("passAblation").arr();
    std::vector<double> full; for (const Scenario& s : sc) full.push_back(double(runProblem(s.problem, configFor(Mode::B, &m)).metrics.ctr.cycles));
    for (const PassInfo& pi : passTable()) {
        RunConfig c = configFor(Mode::B, &m); c.passes &= ~pi.bit;
        std::vector<double> rel; int applied = 0;
        for (size_t i = 0; i < sc.size(); ++i) {
            rel.push_back(double(runProblem(sc[i].problem, c).metrics.ctr.cycles) / full[i]);
            for (const Transform& t : runProblem(sc[i].problem, configFor(Mode::B, &m)).transforms) applied += t.pass == pi.bit;
        }
        j.obj().kv("name", pi.name).kv("slowdown", geo(rel)).kv("applied", applied).end();
    }
    return j.end().end().str();
}

std::string compareProblem(const AllocationProblem& p, const Models& m) {
    const AllocationResult ref = solveReference(p);
    Json j; j.obj().kv("nodes", p.nodes).kv("arcs", p.arcs.size()).kv("spaces", p.targets.size());
    j.key("reference").obj().kv("target", ref.target).kv("distance", ref.distance).end();
    j.key("runs").obj();
    for (char k : {'A', 'B', 'C', 'D'}) { const RunResult r = medianRun([&] { return runProblem(p, controlledConfig(k, p, m)); }); j.key(std::string(1, k)); runJson(j, p, r, ref, strategyLabel(r)); }
    { const RunResult r = medianRun([&] { return runMode(p, Mode::C, &m); }); j.key("E"); runJson(j, p, r, ref, strategyLabel(r)); }
    j.end().key("ladder").arr();
    for (const Step& s : ladder(m)) {
        const RunResult r = s.run(p);
        j.obj().kv("name", s.name).kv("category", s.category).kv("cycles", r.metrics.ctr.cycles).kv("totalCycles", r.metrics.totalCycles()).kv("matches", r.result.sameAs(ref)).end();
    }
    return j.end().end().str();
}

std::string analyzeSites(const AllocationProblem& p, const Models& m) {
    const AllocationResult ref = solveReference(p);
    const RunResult chosen = runMode(p, Mode::C, &m);
    RunConfig cfg = chosen.config; cfg.sites = SitePolicy::NONE;
    const RunResult base = runProblem(p, cfg);
    Json j; j.obj().kv("strategy", cfg.strategy.code()).kv("baseTotal", base.metrics.totalCycles()).kv("chosenTotal", chosen.metrics.totalCycles())
        .kv("chosenCorrect", chosen.fault.empty() && chosen.result.sameAs(ref)).key("sites").arr();
    for (const SiteDecision& d : chosen.siteDecisions) {
        j.obj().kv("key", d.site.key).kv("label", d.site.label).kv("chosen", d.chosen).key("measured").arr();
        for (int k = 0; k < candidateCount(d.site.kind); ++k) {
            RunResult t = base; t.finalCode = base.engineCode;
            if (!applyCandidate(t.finalCode, d.site, k)) { j.raw("null"); continue; }
            executeRun(t, p);
            if (!t.fault.empty() || !t.result.sameAs(ref)) { j.raw("null"); continue; }
            j.obj().kv("total", t.metrics.totalCycles()).kv("cycles", t.metrics.ctr.cycles).kv("load", t.metrics.loadCycles).kv("words", t.metrics.staticInstr).end();
        }
        j.end().end();
    }
    return j.end().end().str();
}
}  // namespace pf
