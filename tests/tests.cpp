// Optimizasyon, AI, park algoritmasi, uygulama, simulasyon ve olcum testleri + test calistirici.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include "assembly/parking_program.h"
#include "benchmark/benchmark.h"
#include "optimization/instruction_engine.h"
#include "parking/parking_system.h"
#include "simulation/pipeline.h"
#include "simulation/sim_session.h"
#include "test_framework.h"
#ifdef _WIN32
// windows.h CONST gibi makrolar tanimladigi icin en sonda eklenir
#include <windows.h>
#endif
using namespace pf;

std::vector<Test>& allTests() { static std::vector<Test> t; return t; }
const Models& models() { static const Models m = [] { Models x; x.load("."); return x; }(); return m; }
const DecisionTree& model() { return models().strategy; }

// ============================================================ Optimizasyon
static std::vector<AsmInstr> parse(const std::string& src) {
    const AssembledProgram p = assemble(src); std::vector<AsmInstr> v;
    for (size_t k = 0; k < p.words.size(); ++k) {
        AsmInstr a; std::string e; decode(p.words[k], a.in, e); a.labels = p.lines[k].labels; a.uid = int(k);
        if (infoOf(a.in.op).cw.cond != Cond::NONE) { for (const auto& l : p.labels) if (int(l.second) == int(k) + 1 + a.in.imm) a.target = l.first; a.in.imm = 0; }
        v.push_back(a);
    }
    return v;
}
static std::string opt(const std::string& s, unsigned passes = PASS_ALL) { InstructionEngine e(passes); return asmText(e.run(parse(s))); }

TEST("Optimizasyon", "kalıplar güvenliyse kaynaşır") {
    CHECK(has(opt("CMP R1,R2\nBLT x\nNOP\nx: HALT"), "CBLT R1, R2, x")); CHECK(has(opt("SHLI R14,R3,2\nLOAD R4,[R14+8]\nSTORE R4,[R0]\nHALT"), "LDX R4, [R3*4+8]"));
    CHECK(has(opt("SHR R4,R1,R2\nANDI R4,R4,1\nSTORE R4,[R0]\nHALT"), "BTEST R4, R1, R2"));
    CHECK(has(opt("CMP R3,R5\nBGE m\nMOV R5,R3\nMOV R6,R7\nm: STORE R5,[R0]\nSTORE R6,[R0+4]\nHALT"), "CMIN R5, R3, R6, R7"));
}
TEST("Optimizasyon", "dönüşüm kaydı iki tarafı aynı yol için karşılaştırır") {
    InstructionEngine e(PASS_CMIN);
    e.run(parse("CMP R3,R5\nBGE m\nMOV R5,R3\nMOV R6,R7\nm: STORE R5,[R0]\nSTORE R6,[R0+4]\nHALT"));
    EQ(e.transforms().size(), size_t(1)); EQ(e.transforms()[0].cyclesBefore, 14); EQ(e.transforms()[0].cyclesAfter, 5);
}
TEST("Optimizasyon", "güvenli olmayan durumda dokunulmaz") {
    CHECK(has(opt("SHLI R14,R3,2\nLOAD R4,[R14]\nSTORE R14,[R0]\nSTORE R4,[R0+4]\nHALT"), "SHLI"));            // adres yazmaci sonra kullaniliyor
    CHECK(has(opt("CMP R1,R2\nBLT x\nBEQ x\nNOP\nx: HALT"), "CMP R1, R2"));                                     // bayraklar hala canli
    CHECK(has(opt("JMP y\nCMP R1,R2\ny: BLT x\nNOP\nx: HALT", PASS_FUSE), "CMP R1, R2"));                      // araya etiketle giris var
    CHECK(!has(opt("CMP R3,R5\nBGE m\nMOV R5,R3\nMOV R6,R5\nm: STORE R6,[R0]\nHALT"), "CMIN"));                // etiket = yeni en iyi deger
    CHECK(has(opt("SHR R4,R1,R2\nANDI R4,R4,3\nSTORE R4,[R0]\nHALT"), "SHR"));
}
TEST("Optimizasyon", "ölü ve gereksiz komut silme") {
    const std::string s = opt("LDI R1,5\nLDI R2,9\nLDI R1,5\nMOV R3,R3\nADD R4,R1,R1\nSTORE R4,[R0]\nHALT");
    CHECK(!has(s, "R2")); CHECK(!has(s, "MOV")); EQ(s.find("LDI R1"), s.rfind("LDI R1"));
    CHECK(has(opt("LDI R1,5\nLDI R1,6\nSTORE R1,[R0]\nLDI R1,5\nSTORE R1,[R0+4]\nHALT"), "LDI R1, 5"));
}
TEST("Optimizasyon", "rastgele programlarda eşdeğerlik (3000 program)") {
    // Ileri dallanmali rastgele programlar; sonunda tum yazmaclar bellege yazilir ve karsilastirilir.
    std::mt19937 g(77); long fired = 0;
    auto r = [&] { return "R" + std::to_string(1 + g() % 6); };
    for (int t = 0; t < 3000; ++t) {
        std::string s; const int n = 12 + int(g() % 20);
        for (int i = 1; i <= 6; ++i) s += "LDI R" + std::to_string(i) + "," + std::to_string(int(g() % 60)) + "\n";
        for (int i = 0; i < n; ++i) {
            const std::string I = std::to_string(i), a = r(), b = r(), c = r(), d = r(), fwd = "L" + std::to_string(i + 1 + int(g() % uint32_t(n - i)));
            static const char* br[] = {"BEQ ", "BNE ", "BLT ", "BGE "};
            s += "L" + I + ": NOP\n";
            switch (g() % 9) {
                case 0: s += "CMP " + a + "," + b + "\n" + br[g() % 4] + fwd + "\n"; break;
                case 1: s += "CMP " + a + "," + b + "\nBGE M" + I + "\nMOV " + b + "," + a + "\nMOV " + c + "," + d + "\nM" + I + ": NOP\n"; break;
                case 2: s += "ANDI " + a + "," + a + ",63\nSHLI " + b + "," + a + ",2\nLOAD " + c + ",[" + b + "+256]\n"; break;
                case 3: s += "ANDI " + a + "," + a + ",63\nSHLI " + b + "," + a + ",2\nSTORE " + c + ",[" + b + "+256]\n"; break;
                case 4: s += "SHR " + a + "," + b + "," + c + "\nANDI " + d + "," + a + ",1\n"; break;
                case 5: s += "ADD " + a + "," + b + "," + c + "\nADD " + a + "," + b + "," + c + "\n"; break;
                case 6: s += "LDI " + a + "," + std::to_string(g() % 50) + "\nMOV " + a + "," + b + "\n"; break;
                case 7: s += "CMP " + a + "," + b + "\n" + br[g() % 4] + fwd + "\n" + br[g() % 4] + fwd + "\n"; break;
                default: s += "SUB " + a + "," + b + "," + c + "\n";
            }
        }
        s += "L" + std::to_string(n) + ": NOP\n";
        for (int i = 1; i <= 6; ++i) s += "STORE R" + std::to_string(i) + ",[R0+" + std::to_string(1024 + i * 4) + "]\n";
        s += "HALT\n";
        InstructionEngine e; const auto o = e.run(parse(s)); fired += long(e.transforms().size());
        const CPU x = runAsm(s), y = runAsm(asmText(o));
        CHECK(x.fault().empty() && y.fault().empty());
        bool same = true; for (uint32_t a = 0; a < 2048; a += 4) same = same && x.dataMemory().peek(a) == y.dataMemory().peek(a);
        CHECK(same); CHECK(y.counters().cycles <= x.counters().cycles);
    }
    CHECK(fired > 10000);
}
TEST("Optimizasyon", "128 geçiş birleşimi × 8 strateji park programında aynı sonuç") {
    const auto sc = namedScenarios();
    for (int si : {1, 3, 5}) for (int st = 0; st < STRATEGY_COUNT; ++st) for (unsigned m = 0; m < 128; ++m) {
        RunConfig c = configFor(Mode::B); c.strategy = Strategy::fromId(st); c.passes = m;
        const RunResult r = runProblem(sc[size_t(si)].problem, c);
        CHECK(r.fault.empty() && r.result.sameAs(solveReference(sc[size_t(si)].problem)));
    }
}
TEST("Optimizasyon", "bit paketleme ve kenar paketleme doğruluğu") {
    std::mt19937 g(9);
    for (int k = 0; k < 100; ++k) {
        const AllocationProblem p = randomScenario(g).problem;
        const DataImage a = DataEngine::conventional(p, 0), b = DataEngine::enhanced(p, 0, MODE_B_STRATEGY);
        auto at = [](const DataImage& d, const char* s, size_t i) { return d.words[d.sym(s).addr / 4 + i]; };
        for (size_t s = 0; s < p.targets.size(); ++s) {
            CHECK(((at(b, "freeBits", s / 32) >> (s % 32)) & 1) == (at(a, "occ", s) ^ 1u));
            CHECK((at(b, "spInfo", s) >> 16) == at(a, "spW", s) && (at(b, "spInfo", s) & 0xFFFF) == at(a, "spNode", s));
        }
        for (size_t e = 0; e < p.arcs.size(); ++e)
            CHECK(at(a, "edgeBlk", e) ? at(b, "edge", e) == 0 : at(b, "edge", e) == (at(a, "edgeW", e) << 16 | at(a, "edgeTo", e)));
        CHECK(b.words.size() < a.words.size());
    }
}
TEST("Optimizasyon", "geçersiz problem girdileri reddedilir") {
    AllocationProblem p; p.nodes = 2; p.source = 0; p.arcs = {{0, 1, 0, false}};
    auto bad = [](const AllocationProblem& q) { try { runMode(q, Mode::A, nullptr); } catch (const std::runtime_error&) { return true; } return false; };
    CHECK(bad(p)); p.arcs = {{0, 5, 1, false}}; CHECK(bad(p)); p.arcs.clear(); p.source = 2; CHECK(bad(p)); p.source = 0; p.targets = {{3, 1, true}}; CHECK(bad(p)); p.targets.clear(); CHECK(!bad(p));
}

// ============================================================ Yapay zeka
TEST("Yapay zekâ", "model dosyası yüklenir; kaydet-yükle aynı kararları verir") {
    CHECK(model().ready()); CHECK(model().trainingSamples >= 1000);
    CHECK(model().save("_tree.tmp")); DecisionTree t; CHECK(t.load("_tree.tmp")); std::remove("_tree.tmp"); if (!t.ready()) return;
    std::mt19937 g(4); for (int i = 0; i < 200; ++i) { const Features x = extractFeatures(randomScenario(g).problem); EQ(t.choose(x), model().choose(x)); }
    { std::ofstream("_bad.tmp") << "parkflow-tree 1\n8 8 1 1 0 2\n0 1 0 0 1"; } CHECK(!t.load("_bad.tmp")); std::remove("_bad.tmp");
}
TEST("Yapay zekâ", "eğitim algoritması bilinen kuralı öğrenir ve belirlenimcidir") {
    std::vector<Sample> d; std::mt19937 g(3);
    for (int i = 0; i < 400; ++i) { Sample s{}; s.x[3] = double(g() % 1000) / 1000; s.x[0] = 10; s.cost.fill(200); s.cost[size_t(s.x[3] < 0.4 ? 6 : 2)] = 100; d.push_back(s); }
    DecisionTree a, b; a.train(d, 3, 10); b.train(d, 3, 10);
    Features x{}; x[0] = 10; x[3] = 0.1; EQ(a.choose(x), 6); x[3] = 0.9; EQ(a.choose(x), 2); EQ(a.nodes().size(), b.nodes().size());
    EQ(a.nodes()[0].feature, 3); CHECK(std::abs(a.nodes()[0].threshold - 0.4) < 0.02);
}
TEST("Yapay zekâ", "görülmemiş senaryolarda en iyi sabit stratejiden kötü değil") {
    std::mt19937 g(987654); double ai = 0, st = 0;
    for (int i = 0; i < 150; ++i) { const Sample s = measure(randomScenario(g).problem); const double m = *std::min_element(s.cost.begin(), s.cost.end()); ai += s.cost[size_t(model().choose(s.x))] / m; st += s.cost[size_t(model().bestStatic)] / m; }
    CHECK(ai <= st);
}
TEST("Yapay zekâ", "uygunluk kuralı modelin önüne geçer, güvenli geri dönüş") {
    AllocationProblem p = namedScenarios()[3].problem;
    CHECK(Strategy::fromId(decideStrategy(model(), p).chosen).search == Search::BOUNDED);
    for (Target& t : p.targets) t.weight = 0;                        // SINIRLI arama artik guvenli degil
    const AiDecision d = decideStrategy(model(), p);
    CHECK(d.fallback); CHECK(d.chosen != d.ranked); CHECK(Strategy::fromId(d.chosen).search == Search::GLOBAL); CHECK(has(d.fallbackReason, "giriş mesafesi"));
    CHECK(runMode(p, Mode::C, &models()).result.sameAs(solveReference(p)));
    const RunResult n = runMode(p, Mode::C, nullptr); CHECK(n.ai.fallback); EQ(n.ai.chosen, 0); CHECK(n.result.sameAs(solveReference(p)));
    RunConfig c = configFor(Mode::B); c.strategy = Strategy::fromId(6); bool threw = false; try { runProblem(p, c); } catch (const std::runtime_error&) { threw = true; } CHECK(threw);
}

// ============================================================ Park algoritmasi (A/B/C + 8 strateji, referansla)
static void crossCheck(const AllocationProblem& p) {
    const AllocationResult ref = solveReference(p); CHECK(validateResult(p, ref).empty());
    auto ok = [&](const RunResult& r) { CHECK(r.fault.empty()); CHECK(r.result.sameAs(ref)); CHECK(validateResult(p, r.result).empty()); };
    for (Mode m : {Mode::A, Mode::B, Mode::C}) ok(runMode(p, m, &models()));
    for (int s = 0; s < STRATEGY_COUNT; ++s) { if (!ineligibleReason(p, Strategy::fromId(s)).empty()) continue; RunConfig c = configFor(Mode::B); c.strategy = Strategy::fromId(s); ok(runProblem(p, c)); }
}
static AllocationProblem lotProblem(const char* preset, const std::function<bool(int)>& freeFn) {
    const Lot l = Lot::preset(preset); std::vector<bool> f; for (size_t i = 0; i < l.spaces.size(); ++i) f.push_back(freeFn(int(i))); return makeProblem(l, l.entrances[0], f);
}
TEST("Park", "boş, kısmi, tam dolu, tek boş yer; üç otopark boyutu") {
    for (const char* l : {"kucuk", "orta", "buyuk"}) {
        crossCheck(lotProblem(l, [](int) { return true; })); crossCheck(lotProblem(l, [](int i) { return i % 3 == 0; })); crossCheck(lotProblem(l, [](int i) { return i == 17; }));
        const AllocationProblem full = lotProblem(l, [](int) { return false; }); crossCheck(full); EQ(runMode(full, Mode::C, &models()).result.target, -1);
        EQ(runMode(lotProblem(l, [](int i) { return i == 17; }), Mode::A, nullptr).result.target, 17);
    }
}
TEST("Park", "eşit uzaklıkta küçük numaralı yer seçilir") {
    AllocationProblem p; p.nodes = 3; p.arcs = {{0, 1, 5, false}, {0, 2, 5, false}}; p.targets = {{2, 4, false}, {2, 4, true}, {1, 4, true}, {1, 4, true}};
    crossCheck(p); EQ(runMode(p, Mode::C, &models()).result.target, 1);
    p.targets = {{2, 9, true}, {0, 14, true}, {1, 9, true}}; crossCheck(p); EQ(runMode(p, Mode::A, nullptr).result.target, 0);
}
TEST("Park", "kuş uçuşu değil sürüş mesafesi; kapalı ve ulaşılamaz yollar") {
    AllocationProblem p; p.nodes = 4; p.arcs = {{0, 1, 50, false}, {0, 2, 3, false}, {2, 3, 3, false}}; p.targets = {{1, 1, true}, {3, 1, true}};
    crossCheck(p); EQ(runMode(p, Mode::C, &models()).result.target, 1); EQ(runMode(p, Mode::C, &models()).result.distance, 7);
    p.arcs[2].blocked = true; crossCheck(p); EQ(runMode(p, Mode::C, &models()).result.target, 0);
    p.arcs[0].blocked = true; crossCheck(p); EQ(runMode(p, Mode::C, &models()).result.target, -1);
}
TEST("Park", "uç durumlar: tek düğüm, yersiz, 31-33-64-1024 yer") {
    AllocationProblem p; p.nodes = 1; crossCheck(p); p.targets = {{0, 2, true}}; crossCheck(p);
    for (int n : {31, 32, 33, 64, 1024}) { p.targets.clear(); for (int i = 0; i < n; ++i) p.targets.push_back({0, 3, i == n - 1}); crossCheck(p); EQ(runMode(p, Mode::B, nullptr).result.target, n - 1); }
}
TEST_BUDGET("Park", "600 rastgele otopark: referans = A = B = C = 8 strateji", 240) { std::mt19937 g(555); for (int i = 0; i < 600 && testOk; ++i) crossCheck(randomScenario(g).problem); }
TEST_BUDGET("Park", "600 düzensiz yönlü graf: referans = A = B = C = 8 strateji", 240) { std::mt19937 g(556); for (int i = 0; i < 600 && testOk; ++i) crossCheck(randomGraphProblem(g)); }

// ============================================================ Otopark uygulamasi
static void invariants(const ParkingSystem& s) {
    std::vector<int> owner(s.spaces().size(), 0);
    for (const Vehicle& v : s.vehicles()) if (v.state == VehicleState::ENROUTE || v.state == VehicleState::PARKED) {
        CHECK(v.space >= 0); ++owner[size_t(v.space)];
        CHECK(s.spaces()[size_t(v.space)] == (v.state == VehicleState::ENROUTE ? SpaceState::RESERVED : SpaceState::OCCUPIED));
    }
    for (size_t i = 0; i < owner.size(); ++i) { CHECK(owner[i] <= 1); if (s.spaces()[i] == SpaceState::RESERVED) EQ(owner[i], 1); }
}
TEST("Uygulama", "varış: rezervasyon, tekil atama, sürüş ve park") {
    ParkingSystem s(models()); s.reset("kucuk", 0);
    for (int i = 0; i < 5; ++i) s.arrive(0);
    EQ(s.count(SpaceState::RESERVED), 5); invariants(s);
    for (int i = 0; i < 200; ++i) { s.tick(0.5); invariants(s); }
    EQ(s.count(SpaceState::OCCUPIED), 5); EQ(s.count(SpaceState::RESERVED), 0);
}
TEST("Uygulama", "dolu otoparkta bekleme, yer açılınca atama") {
    ParkingSystem s(models()); s.reset("kucuk", 1.0); s.arrive(0); s.arrive(0); EQ(s.waiting(), 2);
    s.spaceAction(9, "release"); EQ(s.waiting(), 1); CHECK(s.spaces()[9] == SpaceState::RESERVED); invariants(s);
}
TEST("Uygulama", "yol kapanınca ve rezerve yer kaybolunca yeniden rotalama") {
    ParkingSystem s(models()); s.reset("orta", 0); s.arrive(0); const int first = s.vehicles()[0].space;
    s.spaceAction(first, "block"); CHECK(s.vehicles()[0].space != first); CHECK(s.vehicles()[0].space >= 0); invariants(s);
    s.tick(0.5); for (size_t e = 0; e < s.lot().edges.size(); ++e) s.toggleEdge(int(e));
    s.tick(5); invariants(s);
    for (size_t e = 0; e < s.lot().edges.size(); ++e) s.toggleEdge(int(e));
    for (int i = 0; i < 100; ++i) s.tick(0.5);
    EQ(s.waiting(), 0); invariants(s);
}
TEST_BUDGET("Uygulama", "rastgele işlem dizisinde değişmezler korunur (3 mod)", 240) {
    for (Mode m : {Mode::A, Mode::B, Mode::C}) {
        ParkingSystem s(models()); s.reset("orta", 0.6); s.setMode(m); std::mt19937 g(31);
        for (int i = 0; i < 400 && testOk; ++i) {
            try {
                switch (g() % 6) {
                    case 0: case 1: s.arrive(int(g() % 2)); break; case 2: s.spaceAction(int(g() % 72), "release"); break;
                    case 3: s.toggleEdge(int(g() % s.lot().edges.size())); break; case 4: s.spaceAction(int(g() % 72), g() % 2 ? "block" : "unblock"); break; default: s.spaceAction(int(g() % 72), "occupy");
                }
            } catch (const std::runtime_error&) {}      // gecersiz islem reddedilir, durum bozulmaz
            s.tick(0.4); invariants(s);
            CHECK(!has(s.stateJson(), "\"hata\""));
        }
    }
}

// ============================================================ Simulasyon ve olcum
TEST("Simülasyon", "iz kayıtları gerçek durum değişimleriyle birebir (gölge model)") {
    for (Mode m : {Mode::A, Mode::B, Mode::C}) {
        const RunResult r = runMode(namedScenarios()[1].problem, m, &models()); CPU c = makeLoadedCpu(r);
        std::vector<uint32_t> regs(16, 0), mem; for (uint32_t a = 0; a < c.dataMemory().size(); a += 4) mem.push_back(c.dataMemory().peek(a));
        uint64_t cyc = 0, rd = 0, wr = 0, alu = 0, n = 0, guard = 0;
        // Ust sinir: hatali islemcide program durmazsa zaman asimi yerine denetim basarisiz olur.
        const uint64_t cap = 8 * r.metrics.ctr.cycles + 1000;
        while (!c.halted() && ++guard < cap) {
            const uint32_t pcBefore = c.pc(); const MicroEvent e = c.microStep();
            CHECK(e.pc == pcBefore); cyc += uint64_t(ControlUnit::cycles(e.stage) && !e.fromPrefetch); EQ(cyc, c.counters().cycles);
            if (e.regA >= 0) CHECK(e.valA == regs[size_t(e.regA)]);
            if (e.regB >= 0) CHECK(e.valB == regs[size_t(e.regB)]);
            if (e.sig.aluEnable) { ++alu; CHECK(aluCompute(e.sig.aluOp, e.aluA, e.aluB).out == e.aluOut); }
            if (e.sig.memRead) { ++rd; CHECK(e.memData == mem[e.memAddr / 4]); }
            if (e.sig.memWrite) { ++wr; mem[e.memAddr / 4] = e.memData; CHECK(c.dataMemory().peek(e.memAddr) == e.memData); }
            if (e.sig.regWrite && e.wbReg) { regs[size_t(e.wbReg)] = e.wbVal; CHECK(c.reg(e.wbReg) == e.wbVal); }
            if (e.sig.pcWrite) CHECK(c.pc() == e.nextPc);
            if (e.stage == Stage::PCUPD) { ++n; for (int i = 0; i < 16; ++i) CHECK(c.reg(i) == regs[size_t(i)]); }
        }
        CHECK(c.halted());
        bool same = true; for (uint32_t a = 0; a < c.dataMemory().size(); a += 4) same = same && c.dataMemory().peek(a) == mem[a / 4];
        CHECK(same); EQ(rd, c.counters().dmemReads); EQ(wr, c.counters().dmemWrites); EQ(alu, c.counters().aluOps); EQ(n, c.counters().executed);
        EQ(c.counters().cycles, r.metrics.ctr.cycles);
    }
}
TEST("Simülasyon", "mikro/döngü/komut adımları ve kesme noktası aynı sona ulaşır") {
    const RunResult r = runMode(namedScenarios()[0].problem, Mode::C, &models());
    for (int how = 0; how < 3; ++how) {
        SimSession s; s.loadRun(r); uint64_t guard = 0;
        const uint64_t cap = 8 * r.metrics.ctr.cycles + 1000;
        while (!s.cpu().halted() && ++guard < cap) {
            const uint64_t c = s.cpu().counters().cycles;
            how == 0 ? s.micro() : how == 1 ? s.cycle() : s.instruction();
            if (how == 1 && !s.cpu().halted()) EQ(s.cpu().counters().cycles, c + 1);
        }
        CHECK(s.cpu().halted());
        EQ(s.cpu().counters().cycles, r.metrics.ctr.cycles);
    }
    SimSession s; s.loadRun(r); s.toggleBreakpoint(5); s.run(1000000); EQ(s.cpu().pc(), 20u); CHECK(!s.cpu().halted()); s.run(1); s.toggleBreakpoint(5); s.run(1000000); CHECK(s.cpu().halted());
    s.reset(); EQ(s.cpu().counters().cycles, uint64_t(0)); s.run(1000000); EQ(s.cpu().counters().cycles, r.metrics.ctr.cycles);
}
TEST("Ölçüm", "sayaçlar yürütmeden türetilir, tutarlı ve tekrarlanabilir") {
    for (const Scenario& sc : namedScenarios()) for (Mode m : {Mode::A, Mode::B, Mode::C}) {
        const RunResult a = runMode(sc.problem, m, &models()), b = runMode(sc.problem, m, &models()); const Counters& k = a.metrics.ctr;
        EQ(k.cycles, b.metrics.ctr.cycles); uint64_t ops = 0, prof = 0, expect = 0;
        for (size_t i = 0; i < 64; ++i) { ops += k.perOp[i]; if (k.perOp[i] && Op(i) != Op::CMIN) expect += k.perOp[i] * uint64_t(baseCycles(Op(i), false)); }
        for (uint64_t p : a.profile) prof += p;
        EQ(ops, k.executed); EQ(prof, k.executed); EQ(k.taken + k.notTaken, k.branches);
        EQ(k.dmemReads, k.perOp[size_t(Op::LOAD)] + k.perOp[size_t(Op::LDX)]); EQ(k.dmemWrites, k.perOp[size_t(Op::STORE)] + k.perOp[size_t(Op::STX)]);
        if (m == Mode::A) { EQ(k.cycles, expect); EQ(k.prefetchHits, uint64_t(0)); }
        else { const uint64_t cm = k.perOp[size_t(Op::CMIN)], rest = k.cycles + k.prefetchHits - expect; CHECK(rest >= 3 * cm && rest <= 5 * cm); }
        EQ(a.metrics.staticInstr, uint64_t(a.program.words.size()));
    }
}
TEST("Ölçüm", "senaryo ve mimari değişince sayaçlar değişir") {
    const auto s = namedScenarios(); const auto a = runMode(s[0].problem, Mode::B, nullptr), b = runMode(s[8].problem, Mode::B, nullptr);
    CHECK(b.metrics.ctr.cycles > 5 * a.metrics.ctr.cycles); CHECK(runMode(s[3].problem, Mode::A, nullptr).metrics.ctr.cycles > runMode(s[3].problem, Mode::B, nullptr).metrics.ctr.cycles);
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    // Istege bagli suzgec: tests.exe <grup ya da ad parcasi>
    const std::string filter = argc > 1 ? argv[1] : "";
    size_t pass = 0, ran = 0; std::string group;
    std::vector<Test> tests = allTests();
    std::stable_sort(tests.begin(), tests.end(), [](const Test& a, const Test& b) { return std::string(a.group) < b.group; });
    // Bekci is parcacigi: calisan testin butcesi asilirsa tanilama yazip 3 ile cikar.
    std::mutex mu; std::condition_variable cv; const Test* current = nullptr; uint64_t serial = 0; bool done = false;
    std::thread watchdog([&] {
        std::unique_lock<std::mutex> lk(mu);
        while (!done) {
            if (!current) { cv.wait(lk); continue; }
            const uint64_t my = serial; const Test* t = current;
            if (!cv.wait_for(lk, std::chrono::seconds(t->budget), [&] { return done || serial != my; })) {
                std::printf("\n  ZAMAN ASIMI  [%s] %s: %d sn butce asildi; son denetim %s:%d. Test calistirici durduruluyor.\n",
                            t->group, t->name, t->budget, lastFile, lastLine);
                std::fflush(stdout); std::_Exit(3);
            }
        }
    });
    for (const Test& t : tests) {
        if (!filter.empty() && std::string(t.group).find(filter) == std::string::npos && std::string(t.name).find(filter) == std::string::npos) continue;
        if (group != t.group) { group = t.group; std::printf("\n[%s]\n", t.group); }
        { std::lock_guard<std::mutex> g(mu); current = &t; ++serial; } cv.notify_all();
        testOk = true;
        const auto t0 = std::chrono::steady_clock::now();
        try { t.fn(); } catch (const std::exception& e) { testOk = false; std::printf("    ISTISNA: %s\n", e.what()); }
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  %s %s  (%.1f sn)\n", testOk ? "GECTI " : "KALDI ", t.name, sec); std::fflush(stdout); pass += testOk; ++ran;
    }
    { std::lock_guard<std::mutex> g(mu); done = true; current = nullptr; ++serial; } cv.notify_all(); watchdog.join();
    std::printf("\nSonuc: %zu/%zu test gecti, %ld denetimin %ld tanesi basarili.\n", pass, ran, checks, checks - failedChecks);
    return pass == ran ? 0 : 1;
}
TEST("Otopark algoritması", "STUDENT_GUIDE_TR.md içindeki elle çözülen örnek") {
    AllocationProblem p; p.nodes = 4; p.source = 0;
    auto road = [&](int a, int b, int w) { p.arcs.push_back({a, b, w, false}); p.arcs.push_back({b, a, w, false}); };
    road(0, 1, 4); road(0, 2, 1); road(2, 1, 2); road(1, 3, 5);
    p.targets = {{3, 1, true}, {1, 3, true}, {2, 4, false}};
    for (Mode m : {Mode::A, Mode::B, Mode::C}) {
        const RunResult r = runMode(p, m, &models());
        EQ(r.result.target, 1); EQ(r.result.distance, 6); CHECK((r.result.route == std::vector<int>{0, 2, 1}));
    }
}
