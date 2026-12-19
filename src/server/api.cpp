#include "api.h"
#include <algorithm>
#include <bitset>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "architecture/control_unit.h"
#include "benchmark/benchmark.h"
#include "json.h"

namespace pf {
namespace {
std::string slurp(const std::string& f) { std::ifstream i(f, std::ios::binary); return i ? std::string(std::istreambuf_iterator<char>(i), {}) : ""; }
std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "0x%08X", unsigned(v)); return b; }

// Islem kodunun gercekten gectigi asamalar, kontrol biriminin durum makinesinden uretilir.
void stagesJson(Json& j, Op op, bool take) {
    const ControlWord& cw = infoOf(op).cw; Stage s = Stage::FETCH;
    j.arr(); do { j.val(stageName(s)); s = ControlUnit::next(s, cw, take); } while (s != Stage::FETCH); j.end();
}
void listing(Json& j, const std::vector<AsmInstr>& code, const std::vector<std::string>& lines) {
    const AssembledProgram p = assemble(asmText(code, &lines));
    j.arr();
    for (size_t i = 0; i < code.size(); ++i) {
        j.obj().kv("text", p.lines[i].text).kv("hex", hex(p.words[i])).kv("bin", std::bitset<32>(p.words[i]).to_string()).kv("line", code[i].line).kv("uid", code[i].uid)
            .kv("custom", infoOf(code[i].in.op).custom()).key("labels").arr();
        for (const auto& l : code[i].labels) j.val(l);
        j.end().end();
    }
    j.end();
}
}  // namespace

App::App(const Models& m, std::string root) : models_(m), root_(std::move(root)), parking_(m), last_(std::chrono::steady_clock::now()) {}

Response App::handle(const Request& q) {
    try { return route(q); }
    catch (const std::exception& e) { Json j; j.obj().kv("error", e.what()).end(); return {400, "application/json; charset=utf-8", j.str()}; }
}

Response App::route(const Request& q) {
    auto ok = [](const std::string& s) { Response r; r.body = s; return r; };
    const auto now = std::chrono::steady_clock::now();
    parking_.tick(std::chrono::duration<double>(now - last_).count()); last_ = now;
    const bool post = q.method == "POST";
    const std::string p = q.path.substr(5);                // "/api/" sonrasi

    if (!post) {
        if (p == "state") return ok(parking_.stateJson());
        if (p == "map") return ok(parking_.mapJson());
        if (p == "isa") return ok(isaJson());
        if (p == "program") return ok(programJson(modeFrom(q.get("mode", "C"))));
        if (p == "model") return ok(modelJson());
        if (p == "analysis") return ok(analysisJson());
        if (p == "compare") return ok(compareProblem(parking_.currentProblem(), models_));
        if (p == "benchmark") { const std::string b = slurp(root_ + "/data/benchmark.json"); return ok(b.empty() ? "null" : b); }
        if (p == "sample") {
            const std::string n = q.get("name");
            if (n.empty() || n.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) throw std::runtime_error("geçersiz örnek adı");
            const std::string s = slurp(root_ + "/programs/" + n + ".pasm");
            if (s.empty()) throw std::runtime_error("örnek program bulunamadı");
            Json j; j.obj().kv("source", s).end(); return ok(j.str());
        }
        if (p.rfind("sim/", 0) == 0) {
            if (!sim_.loaded()) sim_.loadRun(runMode(parking_.currentProblem(), Mode::C, &models_));
            if (p == "sim/program") return ok(sim_.programJson());
            if (p == "sim/state") return ok(sim_.stateJson());
            if (p == "sim/memory") return ok(sim_.memoryJson(q.get("addr").empty() ? -1 : std::stol(q.get("addr"), nullptr, 0)));
        }
        return {404, "application/json; charset=utf-8", "{\"error\":\"bilinmeyen adres\"}"};
    }

    if (p == "vehicle") { parking_.arrive(q.num("entrance")); return ok(parking_.stateJson()); }
    if (p == "space") { parking_.spaceAction(q.num("id", -1), q.get("action")); return ok(parking_.stateJson()); }
    if (p == "edge") { parking_.toggleEdge(q.num("id", -1)); return ok(parking_.stateJson()); }
    if (p == "traffic") { parking_.traffic(q.num("in"), q.num("out")); return ok(parking_.stateJson()); }
    if (p == "mode") { parking_.setMode(modeFrom(q.get("m"))); return ok(parking_.stateJson()); }
    if (p == "auto") { parking_.setAuto(q.num("on") != 0); return ok(parking_.stateJson()); }
    if (p == "speed") { parking_.setSpeed(std::atof(q.get("v", "1").c_str())); return ok(parking_.stateJson()); }
    if (p == "reset") { parking_.reset(q.get("layout", "orta"), q.num("occ", 45) / 100.0); return ok(parking_.stateJson()); }
    if (p == "benchmark") {
        const std::string b = runBenchmark(models_, root_);
        std::ofstream(root_ + "/data/benchmark.json", std::ios::binary) << b;
        return ok(b);
    }
    if (p == "sim/load") {
        const RunResult r = runMode(parking_.currentProblem(), modeFrom(q.get("mode", "C")), &models_);
        sim_.loadRun(r); return ok(sim_.programJson());
    }
    if (p == "sim/source") { sim_.loadSource(q.body, q.num("enhanced", 1) != 0); return ok(sim_.programJson()); }
    if (p.rfind("sim/", 0) == 0) {
        if (!sim_.loaded()) throw std::runtime_error("önce bir program yükleyin");
        if (p == "sim/micro") sim_.micro();
        else if (p == "sim/cycle") sim_.cycle();
        else if (p == "sim/step") sim_.instruction();
        else if (p == "sim/run") sim_.run(uint64_t(std::min(std::max(q.num("n", 1), 1), 5000000)));
        else if (p == "sim/reset") sim_.reset();
        else if (p == "sim/break") sim_.toggleBreakpoint(uint32_t(q.num("i", -1)));
        else return {404, "application/json; charset=utf-8", "{\"error\":\"bilinmeyen adres\"}"};
        return ok(sim_.stateJson());
    }
    return {404, "application/json; charset=utf-8", "{\"error\":\"bilinmeyen adres\"}"};
}

std::string App::isaJson() const {
    Json j; j.arr();
    for (const InstrInfo& i : instructionSet()) {
        std::string src = std::string(i.example);       // ornek komut gercek assembler ile kodlanir
        const size_t sp = src.find_last_of(' ');
        const bool br = i.cw.cond != Cond::NONE;
        const AssembledProgram p = assemble(br ? src + "\nNOP\n" + src.substr(sp + 1) + ": HALT" : src);
        j.obj().kv("name", i.name).kv("opcode", int(i.op)).kv("fmt", fmtName(i.fmt)).kv("custom", i.custom()).kv("category", i.category)
            .kv("semantics", i.semantics).kv("desc", i.descTr).kv("example", i.example).kv("bin", std::bitset<32>(p.words[0]).to_string()).kv("hex", hex(p.words[0]))
            .kv("cycles", baseCycles(i.op, false)).kv("cyclesTaken", baseCycles(i.op, true)).key("stages");
        stagesJson(j, i.op, true);
        const ControlWord& w = i.cw;
        static const char* pa[] = {"-", "rs1", "rd"}; static const char* pb[] = {"-", "rs2", "rd", "rs1"}; static const char* wb[] = {"ALU", "MEM", "REGA", "REGC"};
        j.key("control").obj().kv("PortA", pa[int(w.portA)]).kv("PortB", pb[int(w.portB)]).kv("ALUSrcA", !w.usesAlu || w.portA == PortA::NONE ? "-" : w.scaleA ? "A×4" : "A")
            .kv("ALUSrcB", !w.usesAlu || (w.portB == PortB::NONE && !w.immB) ? "-" : w.immB ? "IMM" : "B")
            .kv("ALUOp", w.usesAlu ? aluOpName(w.aluOp) : "-").kv("FlagWrite", w.flagWrite).kv("MemRead", w.memRead).kv("MemWrite", w.memWrite).kv("RegWrite", w.regWrite)
            .kv("WBSel", w.regWrite ? wb[int(w.wbSel)] : "-").kv("Cond", condName(w.cond)).kv("Fused", w.fused).end().end();
    }
    return j.end().str();
}

namespace {
const char* policyText(SitePolicy s) { return s == SitePolicy::NONE ? "yok" : s == SitePolicy::FIXED ? "sabit kural" : "öğrenilmiş model"; }
void siteJson(Json& j, const SiteDecision& d) {
    const SiteKind k = d.site.kind;
    j.obj().kv("kind", k == SiteKind::LOOP ? "döngü" : "dallanma").kv("role", d.site.role).kv("roleName", roleName(d.site.role)).kv("label", d.site.label).kv("key", d.site.key)
        .kv("bodyLen", d.site.bodyLen).kv("chosen", d.chosen).kv("chosenName", candidateName(k, d.chosen)).kv("fixedChoice", d.fixedChoice).kv("fixedName", candidateName(k, d.fixedChoice))
        .kv("applied", d.applied).kv("note", d.note).kv("leaf", d.leaf).kv("leafSamples", d.leafSamples).kv("inferUs", d.inferUs).kv("executions", d.executions);
    j.key("features").arr();
    for (int i = 0; i < SITE_FEATURES; ++i) j.obj().kv("name", siteFeatureNames()[size_t(i)]).kv("value", d.features[size_t(i)]).end();
    j.end().key("path").arr(); for (const auto& s : d.path) j.val(s);
    j.end().key("before").arr(); for (const auto& s : d.before) j.val(s);
    j.end().key("candidates").arr();
    for (int c = 0; c < candidateCount(k); ++c) {
        j.obj().kv("name", candidateName(k, c)).kv("desc", candidateDesc(k, c)).kv("valid", bool(d.valid[size_t(c)]));
        if (!d.expectedRel.empty()) j.kv("expectedRel", d.expectedRel[size_t(c)]);
        j.key("asm").arr(); for (const auto& s : d.candidates[size_t(c)]) j.val(s);
        j.end().end();
    }
    j.end().end();
}
}  // namespace

std::string App::programJson(Mode m) const {
    const AllocationProblem p = parking_.currentProblem();
    const RunResult r = runMode(p, m, &models_);
    Json j; j.obj().kv("mode", modeName(m)).kv("strategy", m == Mode::A ? std::string("Geleneksel") : r.config.strategy.code())
        .kv("strategyDesc", m == Mode::A ? std::string("ParkISA Base, geleneksel veri düzeni") : r.config.strategy.describe()).kv("nodes", p.nodes).kv("spaces", p.targets.size());
    j.key("lines").arr(); for (const auto& l : r.lines) j.val(l);
    j.end().key("ir").arr(); for (const IrOp& o : r.ir) j.obj().kv("text", o.text).kv("line", o.line).end();
    j.end().key("conventional"); listing(j, r.conventional, r.lines);
    j.key("engine"); listing(j, r.engineCode, r.lines);
    j.key("final"); listing(j, r.finalCode, r.lines);
    j.key("profile").arr(); for (uint64_t c : r.profile) j.val(c);
    j.end().key("registers").arr(); for (const auto& x : r.registerMap) j.obj().kv("name", x.first).kv("reg", x.second).end();
    j.end().key("transforms").arr();
    for (const Transform& t : r.transforms) {
        const PassInfo* pi = nullptr; for (const PassInfo& x : passTable()) if (x.bit == t.pass) pi = &x;
        j.obj().kv("pass", pi->name).kv("reason", pi->reason).kv("safety", pi->safety).kv("line", t.line).kv("uid", t.uid).kv("staticDelta", t.staticDelta)
            .kv("cyclesBefore", t.cyclesBefore).kv("cyclesAfter", t.cyclesAfter).kv("executions", t.executions).key("before").arr();
        for (const auto& s : t.before) j.val(s);
        j.end().key("after").arr(); for (const auto& s : t.after) j.val(s);
        j.end().end();
    }
    j.end().key("image").obj().kv("layout", r.image.layoutName).kv("base", r.image.base).kv("inputWords", r.image.words.size()).kv("totalWords", r.image.totalWords)
        .kv("prepOps", r.image.prepOps).kv("prepUs", r.image.prepMicros).key("symbols").arr();
    for (const Symbol& s : r.image.symbols) {
        j.obj().kv("name", s.name).kv("addr", s.addr).kv("words", s.words).kv("input", s.input).kv("desc", s.desc).key("sample").arr();
        if (s.input) for (uint32_t i = 0; i < std::min<uint32_t>(s.words, 24); ++i) j.val(r.image.words[(s.addr - r.image.base) / 4 + i]);
        j.end().end();
    }
    j.end().end();
    const Metrics& k = r.metrics;
    j.key("metrics").obj().kv("staticInstr", k.staticInstr).kv("executed", k.ctr.executed).kv("cycles", k.ctr.cycles).kv("loadCycles", k.loadCycles).kv("codeBytes", k.codeBytes)
        .kv("inputBytes", k.inputBytes).kv("memAccesses", k.memAccesses()).kv("dataPrepUs", k.dataPrepUs).kv("codegenUs", k.codegenUs).kv("optimizeUs", k.optimizeUs)
        .kv("siteUs", k.siteUs).kv("siteInferUs", k.siteInferUs).kv("assembleUs", k.assembleUs).kv("aiUs", k.aiUs).kv("simulateUs", k.simulateUs).kv("totalUs", k.totalUs)
        .kv("failedCycles", k.failedCycles).kv("totalCycles", k.totalCycles()).end();
    j.kv("sitePolicy", policyText(r.sitePolicy)).key("sites").arr();
    for (const SiteDecision& d : r.siteDecisions) siteJson(j, d);
    j.end();
    j.key("result").obj().kv("target", r.result.target).kv("distance", r.result.distance).kv("settled", r.settledNodes).end();
    if (r.usedAi) {
        j.key("ai").obj().key("features").arr();
        for (int i = 0; i < FEATURE_COUNT; ++i) j.obj().kv("name", featureNames()[size_t(i)]).kv("value", r.ai.features[size_t(i)]).end();
        j.end().key("path").arr(); for (const auto& s : r.ai.path) j.val(s);
        j.end().kv("leaf", r.ai.leaf).kv("chosen", r.ai.chosen).kv("ranked", r.ai.ranked).kv("fallback", r.ai.fallback).kv("fallbackReason", r.ai.fallbackReason)
            .kv("leafSamples", r.ai.leaf >= 0 && models_.strategy.ready() ? models_.strategy.nodes()[size_t(r.ai.leaf)].samples : 0).kv("featureUs", r.ai.featureMicros).kv("inferUs", r.ai.inferMicros).key("strategies").arr();
        // Adaylar burada CALISTIRILMAZ; olcum yalnizca acik "analiz" eyleminde yapilir (/api/analysis).
        for (int s = 0; s < STRATEGY_COUNT; ++s) {
            const Strategy st = Strategy::fromId(s); const std::string why = ineligibleReason(p, st);
            j.obj().kv("id", s).kv("code", st.code()).kv("desc", st.describe()).kv("eligible", why.empty()).kv("why", why).kv("rel", r.ai.expectedRel[size_t(s)]).kv("predicted", r.ai.predicted[size_t(s)]).end();
        }
        j.end().end();
    }
    return j.end().str();
}

std::string App::modelJson() const {
    const DecisionTree& t = models_.strategy; const InstructionModel& im = models_.instr;
    Json j; j.obj().kv("ready", t.ready()).kv("trainingSamples", t.trainingSamples).kv("trainingSeed", t.trainingSeed).kv("bestStatic", t.bestStatic);
    j.key("features").arr(); for (const char* f : featureNames()) j.val(f);
    j.end().key("codes").arr(); for (int i = 0; i < STRATEGY_COUNT; ++i) j.val(Strategy::fromId(i).code());
    j.end().key("nodes").arr();
    for (const TreeNode& n : t.nodes()) {
        j.obj().kv("feature", n.feature).kv("threshold", n.threshold).kv("left", n.left).kv("right", n.right).kv("samples", n.samples)
            .kv("best", int(std::min_element(n.rel.begin(), n.rel.end()) - n.rel.begin())).end();
    }
    const std::string e = slurp(root_ + "/models/evaluation.json");
    j.end().key("evaluation").raw(e.empty() ? "null" : e);
    j.key("instr").obj().kv("ready", im.ready()).kv("trainingRows", im.trainingRows).kv("trainingScenarios", im.trainingScenarios).kv("seed", im.trainingSeed);
    j.key("features").arr(); for (const char* f : siteFeatureNames()) j.val(f); j.end();
    j.key("roles").arr(); for (int r = 0; r < ROLE_COUNT; ++r) j.val(roleName(r)); j.end();
    for (SiteKind k : {SiteKind::LOOP, SiteKind::BRANCH}) {
        j.key(k == SiteKind::LOOP ? "loop" : "branch").obj().key("candidates").arr();
        for (int c = 0; c < candidateCount(k); ++c) j.val(candidateName(k, c));
        j.end().key("nodes").arr();
        for (const CostNode& n : im.tree(k).nodes())
            j.obj().kv("feature", n.feature).kv("threshold", n.threshold).kv("left", n.left).kv("right", n.right).kv("samples", n.samples)
                .kv("best", n.rel.empty() ? 0 : int(std::min_element(n.rel.begin(), n.rel.end()) - n.rel.begin())).end();
        j.end().end();
    }
    const std::string ie = slurp(root_ + "/models/instruction_evaluation.json");
    j.key("evaluation").raw(ie.empty() ? "null" : ie).end();
    return j.end().str();
}

// Acik analiz eylemi: tum stratejiler ve tum bolge adaylari gercekten calistirilir. Normal yer atamasinda yapilmaz.
std::string App::analysisJson() const {
    const AllocationProblem p = parking_.currentProblem();
    Json j; j.obj().key("strategies").arr();
    for (int s = 0; s < STRATEGY_COUNT; ++s) {
        const Strategy st = Strategy::fromId(s);
        if (!ineligibleReason(p, st).empty()) { j.raw("null"); continue; }
        RunConfig c = configFor(Mode::B); c.strategy = st; c.sites = SitePolicy::NONE;
        j.val(runProblem(p, c).metrics.totalCycles());
    }
    j.end().key("sites").raw(analyzeSites(p, models_));
    return j.end().str();
}
}  // namespace pf
