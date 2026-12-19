// Son duzeltmelerin regresyon testleri: tasmali BGE/CBGE, yukleme maliyeti, bagimsiz hesaplanmis oznitelikler,
// altin (golden) AI kararlari, ogrenilmis komut optimizasyonu, veri kumesi ayrikligi, bellek ayak izi, simulator gosterimi.
#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <random>
#include <set>
#include <sstream>
#include "architecture/control_unit.h"
#include "assembly/parking_program.h"
#include "benchmark/benchmark.h"
#include "optimization/data_engine.h"
#include "optimization/learned_optimizer.h"
#include "parking/lot.h"
#include "simulation/pipeline.h"
#include "simulation/sim_session.h"
#include "test_framework.h"
using namespace pf;

namespace {
std::vector<AsmInstr> parseAsm(const std::string& src) {
    const AssembledProgram p = assemble(src); std::vector<AsmInstr> v;
    for (size_t k = 0; k < p.words.size(); ++k) {
        AsmInstr a; std::string e; decode(p.words[k], a.in, e); a.labels = p.lines[k].labels; a.uid = int(k);
        if (infoOf(a.in.op).cw.cond != Cond::NONE) { for (const auto& l : p.labels) if (int(l.second) == int(k) + 1 + a.in.imm) a.target = l.first; a.in.imm = 0; }
        v.push_back(a);
    }
    return v;
}
// 32 bitlik herhangi bir sabiti yazmaca yukleyen Base komut dizisi
std::string load32(int reg, int32_t v) {
    const uint32_t u = uint32_t(v); const std::string r = "R" + std::to_string(reg);
    return "LDI " + r + "," + std::to_string(int32_t(u >> 16) & 0xFFFF) + "\nSHLI " + r + "," + r + ",16\nLDI R13," + std::to_string(u & 0xFFFF) + "\nOR " + r + "," + r + ",R13\n";
}
std::vector<std::string> csvColumn0(const std::string& file) {
    std::ifstream f(file); std::string line; std::vector<std::string> v;
    std::getline(f, line);
    while (std::getline(f, line)) if (!line.empty()) v.push_back(line.substr(0, line.find(',')));
    return v;
}
int count(const std::string& s, const std::string& t) { int n = 0; for (size_t p = s.find(t); p != std::string::npos; p = s.find(t, p + 1)) ++n; return n; }
}  // namespace

// ------------------------------------------------------------ BGE / CBGE tasma (N != V)
TEST("İşlemci", "BGE/CBGE taşmalı karşılaştırma: INT32_MIN/MAX, alınan ve alınmayan") {
    const int32_t v[] = {INT32_MIN, INT32_MIN + 1, -1, 0, 1, INT32_MAX - 1, INT32_MAX};
    int overflowCases = 0;
    for (int32_t a : v) for (int32_t b : v) {
        const int64_t diff = int64_t(a) - int64_t(b);
        overflowCases += diff > INT32_MAX || diff < INT32_MIN;          // burada N != V olur
        for (const char* br : {"BGE", "CBGE", "BLT", "CBLT"}) {
            const std::string body = br[0] == 'C' ? std::string(br) + " R1,R2,evet" : std::string("CMP R1,R2\n") + br + " evet";
            const CPU c = runAsm(load32(1, a) + load32(2, b) + body + "\nHALT\nevet: LDI R3,1\nHALT");
            EQ(R(c, 1), a); EQ(R(c, 2), b);
            const bool ge = a >= b;
            EQ(R(c, 3) == 1, (br[1] == 'G' || br[2] == 'G') ? ge : !ge);
        }
    }
    CHECK(overflowCases >= 8);
    // Bayraklar dogrudan: INT_MIN - 1 tasar (N=0, V=1): GE yanlis, LT dogru
    const CPU c = runAsm(load32(1, INT32_MIN) + "LDI R2,1\nCMP R1,R2\nHALT");
    CHECK(!c.flags().N); CHECK(c.flags().V);
    CHECK(!ControlUnit::evalCond(Cond::GE, c.flags())); CHECK(ControlUnit::evalCond(Cond::LT, c.flags()));
    const CPU d = runAsm(load32(1, INT32_MAX) + "LDI R2,-1\nCMP R1,R2\nHALT");     // MAX - (-1) tasar: N=1, V=1, GE dogru
    CHECK(d.flags().N); CHECK(d.flags().V); CHECK(ControlUnit::evalCond(Cond::GE, d.flags()));
}

// ------------------------------------------------------------ yukleme maliyeti
TEST("Ölçüm", "yükleme maliyeti: Base = kod + veri, Harvard = en büyüğü") {
    const CpuConfig base = CpuConfig::base(), enh = CpuConfig::enhanced();
    const uint64_t pairs[][2] = {{10, 3}, {3, 10}, {500, 4000}, {4000, 500}, {7, 7}, {0, 9}, {1234, 1233}};
    for (const auto& p : pairs) {
        EQ(loadCycles(base, p[0], p[1]), p[0] + p[1]);
        EQ(loadCycles(enh, p[0], p[1]), std::max(p[0], p[1]));
    }
    for (const Scenario& s : {namedScenarios()[0], namedScenarios()[6]}) for (Mode m : {Mode::A, Mode::B, Mode::C}) {
        const RunResult r = runMode(s.problem, m, &models());
        const uint64_t cw = r.program.words.size(), dw = r.image.words.size();
        CHECK(cw != dw);
        EQ(r.metrics.loadCycles, m == Mode::A ? cw + dw : std::max(cw, dw));
        EQ(r.metrics.totalCycles(), r.metrics.ctr.cycles + r.metrics.loadCycles + r.metrics.failedCycles);
    }
}
TEST("Ölçüm", "başarısız deneme döngüleri geri dönüş sonucuna eklenir") {
    RunResult ok, bad;
    ok.metrics.ctr.cycles = 1000; ok.metrics.loadCycles = 50;
    bad.metrics.ctr.cycles = 300; bad.metrics.loadCycles = 40; bad.metrics.totalUs = 7;
    chargeFailedAttempt(ok, bad);
    EQ(ok.metrics.failedCycles, uint64_t(340)); EQ(ok.metrics.totalCycles(), uint64_t(1390)); CHECK(ok.metrics.totalUs >= 7);
}

// ------------------------------------------------------------ AI oznitelikleri: elle hesaplanmis beklenen vektor
TEST("Yapay zekâ", "öznitelik vektörü bağımsız elle hesaplanan değerlerle aynı") {
    AllocationProblem p; p.nodes = 5; p.source = 0;
    p.pos = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {3, 3}};
    p.arcs = {{0, 1, 2, false}, {1, 2, 2, false}, {0, 3, 1, true}, {3, 4, 5, false}, {1, 0, 2, false}, {2, 4, 1, true}};
    p.targets = {{2, 1, true}, {4, 0, false}, {4, 2, true}, {1, 3, false}};
    const Features f = extractFeatures(p);
    // N=5, S=4, E/N=6/5, bos oran 2/4, bos sayi 2, kapali oran 2/6, S/N 4/5,
    // arama derinligi: en yakin bos yer dugum 2 (Manhattan 2); 2'den yakin dugumler 0,1,3 -> 3/5
    const double expect[FEATURE_COUNT] = {5, 4, 1.2, 0.5, 2, 2.0 / 6, 0.8, 0.6};
    for (int i = 0; i < FEATURE_COUNT; ++i) CHECK(std::abs(f[size_t(i)] - expect[i]) < 1e-12);
    p.targets[0].free = false;                                       // bos yer azalinca oran ve derinlik degisir
    const Features g = extractFeatures(p);
    CHECK(std::abs(g[3] - 0.25) < 1e-12); EQ(g[4], 1.0); CHECK(std::abs(g[7] - 0.8) < 1e-12);   // en yakin bos: dugum 4 (6), daha yakin 4 dugum
    // Komut bolgesi oznitelikleri: ilk 4 alan bolgeden, kalan 8'in 6'si yukaridaki vektorden
    const RunResult r = runMode(namedScenarios()[2].problem, Mode::C, &models());
    CHECK(!r.siteDecisions.empty());
    const Features h = extractFeatures(namedScenarios()[2].problem);
    for (const SiteDecision& d : r.siteDecisions) {
        EQ(d.features[0], double(d.site.role)); EQ(d.features[1], double(d.site.bodyLen)); EQ(d.features[3], double(r.image.words.size()));
        EQ(d.features[4], h[0]); EQ(d.features[5], h[1]); EQ(d.features[6], h[2]); EQ(d.features[7], h[3]); EQ(d.features[8], h[5]); EQ(d.features[9], h[7]);
        EQ(d.features[10], r.config.strategy.search == Search::BOUNDED ? 1.0 : 0.0); EQ(d.features[11], r.config.strategy.unroll4 ? 1.0 : 0.0);
    }
    EQ(r.siteDecisions[0].features[2], double(r.image.words.size()) - double(r.engineCode.size()));   // ilk bolgede kod henuz degismedi
}

// ------------------------------------------------------------ altin AI kararlari (models/ altindaki egitilmis modeller)
// Modeller yeniden egitilirse bu tablo 'parkflow train' sonrasi guncellenmelidir (STUDENT_GUIDE_TR.md, 'Testler').
TEST("Yapay zekâ", "altın kararlar: strateji yaprağı, seçim ve komut bölgesi seçimleri") {
    struct G { int leaf, ranked, chosen; const char* sites; uint64_t total; };
    const G gold[] = {
        {14, 5, 5, "22110000000", 1869}, {14, 5, 5, "22110000000", 3785}, {5, 7, 7, "22210000000", 2801}, {5, 7, 7, "22210000000", 2793},
        {14, 5, 5, "22222000000", 13716}, {15, 7, 7, "22210000000", 9531}, {14, 5, 5, "22222000000", 23517}, {14, 5, 5, "22222000000", 48163},
        {21, 3, 3, "222222000000", 62565}, {21, 3, 3, "222222000000", 61637}};
    const auto sc = namedScenarios();
    EQ(sc.size(), sizeof gold / sizeof gold[0]);
    for (size_t i = 0; i < sc.size(); ++i) {
        const AiDecision d = decideStrategy(model(), sc[i].problem);
        EQ(d.leaf, gold[i].leaf); EQ(d.ranked, gold[i].ranked); EQ(d.chosen, gold[i].chosen);
        CHECK(!d.path.empty());
        const RunResult r = runMode(sc[i].problem, Mode::C, &models());
        std::string s; for (const SiteDecision& x : r.siteDecisions) s += char('0' + x.chosen);
        EQ(s, std::string(gold[i].sites)); EQ(r.metrics.totalCycles(), gold[i].total);
        CHECK(r.result.sameAs(solveReference(sc[i].problem)));
        for (const SiteDecision& x : r.siteDecisions) { CHECK(!x.path.empty() || x.site.kind == SiteKind::BRANCH); CHECK(x.leaf >= 0); CHECK(x.valid[size_t(x.chosen)]); }
    }
}

// ------------------------------------------------------------ ogrenilmis komut optimizasyonu
TEST_BUDGET("Komut optimizasyonu", "her aday her bölgede referansla aynı sonucu verir (40 senaryo × 8 strateji)", 300) {
    std::mt19937 g(4242); int checked = 0, applied = 0;
    for (int i = 0; i < 40 && testOk; ++i) {
        const AllocationProblem p = (i % 4 == 3) ? randomGraphProblem(g) : randomScenario(g).problem;
        const AllocationResult ref = solveReference(p);
        for (int st = 0; st < STRATEGY_COUNT; ++st) {
            RunConfig c = configFor(Mode::B, &models()); c.strategy = Strategy::fromId(st); c.sites = SitePolicy::NONE;
            if (!ineligibleReason(p, c.strategy).empty()) continue;
            const RunResult base = runProblem(p, c);
            for (const Site& s : findSites(base.engineCode)) for (int k = 1; k < candidateCount(s.kind); ++k) {
                RunResult t = base; t.finalCode = base.engineCode;
                if (!applyCandidate(t.finalCode, s, k)) continue;
                ++applied; executeRun(t, p);
                CHECK(t.fault.empty()); CHECK(t.result.sameAs(ref)); CHECK(validateResult(p, t.result).empty());
            }
            ++checked;
        }
    }
    CHECK(checked > 100); CHECK(applied > 500);
}
TEST("Komut optimizasyonu", "uygunluk: yalnızca en iç döngü; ileri dallanma bloğu; aday 0 kodu değiştirmez") {
    const auto code = parseAsm("LDI R1,0\nLDI R2,4\nLDI R4,0\ndis: LDI R3,0\nic: ADDI R3,R3,1\nADD R4,R4,R3\nCBLT R3,R2,ic\nADDI R1,R1,1\nCBLT R1,R2,dis\nSTORE R4,[R0]\nHALT");
    const auto sites = findSites(code);
    int loops = 0; for (const Site& s : sites) loops += s.kind == SiteKind::LOOP;
    EQ(loops, 1);                                                    // dis dongu (ic dongu iceren) aday degil
    for (const Site& s : sites) {
        auto c = code; CHECK(applyCandidate(c, s, 0)); EQ(asmText(c), asmText(code));
        for (int k = 1; k < candidateCount(s.kind); ++k) {
            auto t = code;
            if (!applyCandidate(t, s, k)) { EQ(asmText(t), asmText(code)); continue; }   // basarisiz aday kodu degistirmez
            const CPU a = runAsm(asmText(code)), b = runAsm(asmText(t));
            EQ(b.dataMemory().peek(0), a.dataMemory().peek(0)); EQ(a.dataMemory().peek(0), 40u);
        }
    }
}
TEST("Komut optimizasyonu", "komut belleği sınırı: sığmayan açma reddedilir") {
    std::string src = "LDI R1,0\nLDI R2,9\nL: ADDI R1,R1,1\nADD R5,R5,R1\nCBLT R1,R2,L\n";
    auto small = parseAsm(src + "HALT");
    std::string pad; for (int i = 0; i < 4088; ++i) pad += "NOP\n";
    auto big = parseAsm(src + pad + "HALT");
    const auto ss = findSites(small), bs = findSites(big);
    CHECK(!ss.empty()); CHECK(!bs.empty()); if (ss.empty() || bs.empty()) return;
    auto a = small; CHECK(applyCandidate(a, ss[0], 2));
    auto b = big; CHECK(!applyCandidate(b, bs[0], 2)); EQ(b.size(), big.size());
    CHECK(applyCandidate(b, bs[0], 1) == (big.size() + 3 <= 4096));
}
TEST("Komut optimizasyonu", "uygulanamayan kural adayı: raporlanan seçim her zaman geçerli ve açıklamalı") {
    // Sabit kural 4x acma diyor, ama 4088 NOP ile program 4096 kelimelik komut bellegine sigmiyor.
    std::string src = "LDI R1,0\nLDI R2,9\nL: ADDI R1,R1,1\nADD R5,R5,R1\nCBLT R1,R2,L\n";
    std::string pad; for (int i = 0; i < 4088; ++i) pad += "NOP\n";
    const auto big = parseAsm(src + pad + "HALT");
    InstructionModel m = models().instr; CHECK(m.ready());
    for (auto& st : m.fixed) for (auto& role : st[size_t(SiteKind::LOOP)]) role = 2;
    const AllocationProblem prob = namedScenarios()[0].problem;
    SiteContext ctx; ctx.problem = &prob; ctx.strategy = Strategy::fromId(0); ctx.inputWords = 200;
    for (SitePolicy pol : {SitePolicy::FIXED, SitePolicy::LEARNED}) {
        std::vector<SiteDecision> log;
        const auto out = optimizeSites(big, ctx, &m, pol, &log);
        CHECK(!log.empty());
        for (const SiteDecision& d : log) {
            CHECK(d.chosen >= 0 && d.chosen < int(d.valid.size()));
            CHECK(d.valid[size_t(d.chosen)]);                   // arayuz asla uygulanamayan adayi "secildi" gostermez
            CHECK(d.applied == (d.chosen != 0));
            if (pol == SitePolicy::FIXED && d.site.kind == SiteKind::LOOP) {
                EQ(d.fixedChoice, 2); CHECK(!d.valid[2]); EQ(d.chosen, 0); CHECK(!d.note.empty());
            }
        }
        CHECK(out.size() <= 4096);
    }
}
TEST("Komut optimizasyonu", "belirlenimci karar, kaydet-yükle aynı model, bozuk dosya reddi, modelsiz geri dönüş") {
    const InstructionModel& m = models().instr;
    CHECK(m.ready()); CHECK(m.trainingRows > 1000); EQ(m.trainingSeed, int(SEED_TRAIN));
    CHECK(m.save("_im.tmp")); InstructionModel n; CHECK(n.load("_im.tmp")); std::remove("_im.tmp");
    const AllocationProblem p = namedScenarios()[4].problem;
    RunConfig c = configFor(Mode::C, &models()); c.strategy = Strategy::fromId(5);
    Models copy = models(); copy.instr = n;
    RunConfig c2 = c; c2.imodel = &copy.instr;
    const RunResult a = runProblem(p, c), b = runProblem(p, c), d = runProblem(p, c2);
    EQ(asmText(a.finalCode), asmText(b.finalCode)); EQ(asmText(a.finalCode), asmText(d.finalCode)); EQ(a.metrics.ctr.cycles, d.metrics.ctr.cycles);
    for (const char* bad : {"parkflow-instr 1\n12 7 8 1 1 1 1 1 1 1\n", "parkflow-instr 9\n", "", "parkflow-instr 1\n12 7 8 156000 2000 1001 4 100 1 100\n2 2 2 2 0 0 0 0 0 0 0 0 0 0\n"}) {
        { std::ofstream("_bad.tmp") << bad; } InstructionModel x; CHECK(!x.load("_bad.tmp")); CHECK(!x.ready());
    }
    std::remove("_bad.tmp");
    RunConfig none = c; none.imodel = nullptr;                       // model yok: donusum yapilmaz, not yazilir
    const RunResult e = runProblem(p, none);
    EQ(int(e.sitePolicy), int(SitePolicy::NONE)); EQ(asmText(e.finalCode), asmText(e.engineCode)); CHECK(e.result.sameAs(a.result));
    for (const SiteDecision& s : e.siteDecisions) { EQ(s.chosen, 0); CHECK(has(s.note, "bulunamadı")); }
    Models empty; CHECK(!empty.load("_olmayan_klasor_").empty());   // eksik model dosyalari uyari verir
    const RunResult f = runMode(p, Mode::C, &empty);
    CHECK(f.result.sameAs(solveReference(p)));
}

// ------------------------------------------------------------ veri kumesi ayrikligi (kati)
TEST("Yapay zekâ", "eğitim/doğrulama/test: parmak izleri ayrık, tekrarsız ve üreteçle tutarlı") {
    const auto tr = csvColumn0("data/training.csv"), va = csvColumn0("data/validation.csv"), te = csvColumn0("data/test.csv");
    EQ(tr.size(), size_t(2000)); EQ(va.size(), size_t(500)); EQ(te.size(), size_t(500));
    const std::set<std::string> a(tr.begin(), tr.end()), b(va.begin(), va.end()), c(te.begin(), te.end());
    EQ(a.size(), tr.size()); EQ(b.size(), va.size()); EQ(c.size(), te.size());            // kume icinde tekrar yok
    for (const auto& x : b) CHECK(!a.count(x));
    for (const auto& x : c) { CHECK(!a.count(x)); CHECK(!b.count(x)); }                  // kumeler arasinda ortak senaryo yok
    // Parmak izleri tohumlardan yeniden uretilebilir: egitim kumesinin ilk 40 senaryosu
    std::mt19937 g(SEED_TRAIN); std::set<std::string> gen;
    for (int i = 0; i < 60; ++i) gen.insert(hex64(fingerprint(randomScenario(g).problem)));
    int found = 0; for (int i = 0; i < 40; ++i) found += int(gen.count(tr[size_t(i)]));
    EQ(found, 40);
    // Komut bolgesi kumeleri ayni senaryo ayrimini kullanir
    for (const auto& [file, set] : {std::pair<const char*, const std::set<std::string>*>{"data/instr_training.csv", &a}, {"data/instr_validation.csv", &b}, {"data/instr_test.csv", &c}}) {
        const auto rows = csvColumn0(file); CHECK(rows.size() > 1000);
        bool inside = true; for (const auto& x : rows) inside = inside && set->count(x);
        CHECK(inside);
    }
    // Parmak izi cizim koordinatlarindan ve kenar sirasindan bagimsiz, icerige duyarli
    AllocationProblem p = namedScenarios()[1].problem; const uint64_t f0 = fingerprint(p);
    std::reverse(p.arcs.begin(), p.arcs.end()); for (auto& q : p.pos) q.first += 7; EQ(fingerprint(p), f0);
    p.targets[0].free = !p.targets[0].free; CHECK(fingerprint(p) != f0);
}

// ------------------------------------------------------------ bellek ayak izi
TEST("Optimizasyon", "bellek ayak izi: sığmayan problem çalıştırmadan önce reddedilir") {
    AllocationProblem p; p.nodes = 1024; p.source = 0;
    for (int i = 0; i < 3000; ++i) p.arcs.push_back({i % 1024, (i * 7 + 1) % 1024, 1, false});
    for (int i = 0; i < 1024; ++i) p.targets.push_back({i, 0, i % 2 == 0});
    CHECK(DataEngine::conventionalWords(p) > (DMEM_BYTES - UNIFIED_DATA_BASE) / 4);
    bool threw = false;
    try { runMode(p, Mode::C, &models()); } catch (const std::exception& e) { threw = has(e.what(), "sığmıyor"); }
    CHECK(threw);
    p.arcs.resize(1500); EQ(validateResult(p, runMode(p, Mode::C, &models()).result), std::string());   // sinirin altinda calisir
    DataImage img; img.base = 0x2000; img.totalWords = (DMEM_BYTES - 0x2000) / 4 + 1;
    threw = false; try { DataEngine::checkFits(img, CpuConfig::base()); } catch (const std::exception&) { threw = true; } CHECK(threw);
    img.base = 0; img.totalWords = 16; threw = false; try { DataEngine::checkFits(img, CpuConfig::base()); } catch (const std::exception&) { threw = true; } CHECK(threw);
    DataEngine::checkFits(img, CpuConfig::enhanced());
}

// ------------------------------------------------------------ simulator gosterimi
TEST("Simülasyon", "son komutun olayları: her komutta tek FETCH (eski olaylar temizlenir)") {
    SimSession s; s.loadSource("LDI R1,3\nLDI R2,4\nADD R3,R1,R2\nSTORE R3,[R0]\nHALT", true);
    for (int i = 0; i < 4; ++i) {
        s.instruction();
        const std::string j = s.stateJson();
        EQ(count(j, "\"stage\":\"FETCH\""), 1); EQ(count(j, "\"stage\":\"PCUPD\""), 1);
    }
    s.micro(); EQ(count(s.stateJson(), "\"stage\":\"DECODE\""), 0);
}
TEST("Simülasyon", "döngü adımı: 0 maliyetli aşamalar aynı döngüye katılır") {
    const RunResult r = runMode(namedScenarios()[0].problem, Mode::B, &models());
    SimSession s; s.loadRun(r); uint64_t steps = 0;
    // Ust sinir: hatali bir islemcide program durmazsa test zaman asimina degil, denetime takilir.
    const uint64_t cap = r.metrics.ctr.cycles + 1000;
    while (!s.cpu().halted() && steps < cap) {
        s.cycle(); ++steps;
        CHECK(s.cpu().halted() || ControlUnit::cycles(s.cpu().stage()) != 0);
    }
    CHECK(s.cpu().halted());
    EQ(steps, r.metrics.ctr.cycles);
}
TEST("Simülasyon", "kullanılmayan ALU girişi etkin görünmez (LDI A kapısını kullanmaz)") {
    CPU c(CpuConfig::enhanced()); c.loadProgram(assemble("LDI R2,77\nADD R3,R2,R2\nLDI R1,5\nADDI R4,R2,1\nHALT").words);
    int seen = 0, guard = 0;
    while (!c.halted() && ++guard < 200) {
        const MicroEvent e = c.microStep();
        if (e.stage != Stage::EXEC) continue;
        const Op op = Op(e.ir >> 26);
        if (op == Op::LDI) { ++seen; EQ(e.aluA, 0u); CHECK(!e.sig.aluSrcAUsed); CHECK(e.sig.aluSrcBUsed); EQ(e.aluB, e.aluOut); }
        if (op == Op::ADD) { CHECK(e.sig.aluSrcAUsed && e.sig.aluSrcBUsed); EQ(e.aluA, 77u); EQ(e.aluB, 77u); }
        if (op == Op::ADDI) { CHECK(e.sig.aluSrcAUsed); EQ(e.aluA, 77u); EQ(e.aluB, 1u); }
    }
    CHECK(c.halted());
    EQ(seen, 2);
    CHECK(!ControlUnit::signals(Stage::EXEC, infoOf(Op::LDI).cw, false).aluSrcAUsed);
    CHECK(!ControlUnit::signals(Stage::EXEC, infoOf(Op::JMP).cw, false).aluSrcAUsed);
}
TEST("Simülasyon", "bellek görüntüleyici: istenen adres penceresi ve erişilen adresler (Enhanced 0x2000)") {
    std::ifstream f("programs/toplam.pasm"); std::stringstream ss; ss << f.rdbuf();
    for (bool enh : {false, true}) {
        SimSession s; s.loadSource(ss.str(), enh); s.run(100000); CHECK(s.cpu().halted());
        const std::string j = s.memoryJson(0x2000);
        CHECK(has(j, "\"window\":{\"addr\":8192,\"words\":[15,")); CHECK(has(j, "\"touched\":[{\"addr\":8192,\"value\":15}"));
    }
    SimSession s; s.loadSource("HALT", true); bool threw = false;
    try { s.memoryJson(3); } catch (const std::exception&) { threw = true; } CHECK(threw);
}
