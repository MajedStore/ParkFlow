#include "sim_session.h"
#include <algorithm>
#include <bitset>
#include <cstdio>
#include "server/json.h"

namespace pf {
namespace {
std::string hex(uint32_t v) { char b[12]; std::snprintf(b, sizeof b, "0x%08X", unsigned(v)); return b; }
}

void SimSession::loadRun(const RunResult& r) {
    cpu_ = std::make_unique<CPU>(makeLoadedCpu(r));
    prog_ = r.program; lines_ = r.lines; lineOf_.clear();
    for (const AsmInstr& a : r.finalCode) lineOf_.push_back(a.line);
    data_ = r.image.words; dataBase_ = r.image.base; symbols_ = r.image.symbols; regs_ = r.registerMap;
    title_ = r.config.enhancedData ? r.config.strategy.code() : "Geleneksel";
    breaks_.clear(); events_.clear(); touched_.clear(); hitBreak_ = false;
}
void SimSession::loadSource(const std::string& src, bool enhanced) {
    AssembledProgram p = assemble(src);
    if (p.words.empty()) throw std::runtime_error("program boş");
    auto c = std::make_unique<CPU>(enhanced ? CpuConfig::enhanced() : CpuConfig::base());
    c->loadProgram(p.words);
    cpu_ = std::move(c); prog_ = std::move(p); lines_.clear(); lineOf_.assign(prog_.words.size(), -1);
    data_.clear(); dataBase_ = enhanced ? 0 : UNIFIED_DATA_BASE; regs_.clear();
    symbols_ = {{"veri", dataBase_, 64, false, "Veri alanının ilk 64 kelimesi"}};
    title_ = "Kendi programın"; breaks_.clear(); events_.clear(); touched_.clear(); hitBreak_ = false;
}

void SimSession::reset() {
    // Calisma alanlari da dahil olmak uzere ilk duruma donulur.
    CPU fresh(cpu_->config());
    fresh.loadProgram(prog_.words); fresh.loadData(dataBase_, data_);
    *cpu_ = fresh; events_.clear(); touched_.clear(); hitBreak_ = false;
}
void SimSession::push(const MicroEvent& e) {
    if (e.stage == Stage::FETCH) events_.clear();
    events_.push_back(e);
    if (e.stage == Stage::MEM && (e.sig.memRead || e.sig.memWrite) && touched_.size() < 4096) touched_.insert(e.memAddr);
}
void SimSession::micro() { hitBreak_ = false; if (!cpu_->halted()) push(cpu_->microStep()); }
// Bir saat dongusu: ongetirmeden gelen FETCH (0 dongu) kendisini izleyen DECODE ile,
// OPREAD ve PCUPD ise paylastiklari dongu ile birlikte gosterilir.
void SimSession::cycle() {
    const uint64_t c0 = cpu_->counters().cycles;
    do micro(); while (!cpu_->halted() && (cpu_->counters().cycles == c0 || ControlUnit::cycles(cpu_->stage()) == 0));
}
void SimSession::instruction() { hitBreak_ = false; do micro(); while (!cpu_->halted() && cpu_->stage() != Stage::FETCH); }
uint64_t SimSession::run(uint64_t maxInstr) {
    uint64_t n = 0; hitBreak_ = false;
    while (!cpu_->halted() && n < maxInstr) {
        instruction(); ++n;
        if (!cpu_->halted() && breaks_.count(cpu_->pc() / 4)) { hitBreak_ = true; break; }
    }
    return n;
}
void SimSession::toggleBreakpoint(uint32_t i) {
    if (i >= prog_.words.size()) throw std::runtime_error("geçersiz kesme noktası");
    if (!breaks_.erase(i)) breaks_.insert(i);
}

std::string SimSession::programJson() const {
    Json j; j.obj().kv("title", title_).kv("enhanced", cpu_->config().customIsa).kv("harvard", cpu_->config().harvard).key("lines").arr();
    for (const auto& l : lines_) j.val(l);
    j.end().key("code").arr();
    for (size_t i = 0; i < prog_.words.size(); ++i) {
        const uint32_t w = prog_.words[i]; Instr in; std::string err; decode(w, in, err);
        const InstrInfo& f = infoOf(in.op);
        j.obj().kv("addr", i * 4).kv("hex", hex(w)).kv("bin", std::bitset<32>(w).to_string()).kv("text", prog_.lines[i].text).kv("comment", prog_.lines[i].comment)
            .kv("line", lineOf_[i]).kv("op", f.name).kv("fmt", fmtName(f.fmt)).kv("custom", f.custom()).kv("semantics", f.semantics)
            .kv("rd", in.rd).kv("rs1", in.rs1).kv("rs2", in.rs2).kv("rx", in.rx).kv("imm", in.imm);
        j.key("labels").arr(); for (const auto& l : prog_.lines[i].labels) j.val(l);
        j.end().end();
    }
    j.end().key("regs").arr(); for (const auto& r : regs_) j.obj().kv("name", r.first).kv("reg", r.second).end();
    return j.end().end().str();
}

void eventJson(Json& j, const MicroEvent& e) {
    const Signals& s = e.sig;
    j.obj().kv("stage", stageName(e.stage)).kv("cycle", e.cycle).kv("pc", e.pc).kv("ir", hex(e.ir)).kv("disasm", disassemble(e.ir));
    j.kv("regA", e.regA).kv("valA", int32_t(e.valA)).kv("regB", e.regB).kv("valB", int32_t(e.valB)).kv("regC", e.regC).kv("valC", int32_t(e.valC));
    j.kv("aluA", int32_t(e.aluA)).kv("aluB", int32_t(e.aluB)).kv("aluOut", int32_t(e.aluOut));
    j.kv("Z", e.flags.Z).kv("N", e.flags.N).kv("V", e.flags.V).kv("memAddr", e.memAddr).kv("memData", int32_t(e.memData)).kv("wbReg", e.wbReg).kv("wbVal", int32_t(e.wbVal));
    j.kv("take", e.take).kv("target", e.target).kv("nextPc", e.nextPc).kv("fromPrefetch", e.fromPrefetch).kv("prefetchIssued", e.prefetchIssued)
        .kv("prefetchFlushed", e.prefetchFlushed).kv("portConflict", e.portConflict).kv("prefetchAddr", e.prefetchAddr);
    static const char* wb[] = {"ALU", "MEM", "REGA", "REGC"};
    j.key("sig").obj().kv("IRWrite", s.irWrite).kv("RegRead", s.regRead).kv("ALUEnable", s.aluEnable).kv("ALUSrcA", s.aluEnable && s.aluSrcAUsed ? (s.aluSrcAScaled ? "A×4" : "A") : "-")
        .kv("ALUSrcB", s.aluEnable && s.aluSrcBUsed ? (s.aluSrcBImm ? "IMM" : "B") : "-").kv("ALUOp", s.aluEnable ? aluOpName(s.aluOp) : "-").kv("FlagWrite", s.flagWrite)
        .kv("Branch", s.branch).kv("Jump", s.jump).kv("MemRead", s.memRead).kv("MemWrite", s.memWrite).kv("RegWrite", s.regWrite)
        .kv("WBSel", s.regWrite ? wb[int(s.wbSel)] : "-").kv("PCWrite", s.pcWrite).kv("PCSrc", s.pcWrite ? (s.pcSrcTarget ? "HEDEF" : "PC+4") : "-").end();
    j.end();
}

std::string SimSession::stateJson() const {
    const CPU& c = *cpu_; const Counters& k = c.counters();
    Json j; j.obj().kv("pc", c.pc()).kv("ir", hex(c.ir())).kv("nextStage", stageName(c.stage())).kv("halted", c.halted()).kv("fault", c.fault()).kv("breakHit", hitBreak_);
    j.kv("Z", c.flags().Z).kv("N", c.flags().N).kv("V", c.flags().V);
    j.key("regs").arr(); for (int i = 0; i < 16; ++i) j.val(int32_t(c.reg(i)));
    j.end().key("prefetch").obj().kv("enabled", c.config().prefetch).kv("valid", c.prefetchValid()).kv("addr", c.prefetchAddr()).kv("word", hex(c.prefetchWord())).end();
    j.key("ctr").obj().kv("cycles", k.cycles).kv("executed", k.executed).kv("imemReads", k.imemReads).kv("dmemReads", k.dmemReads).kv("dmemWrites", k.dmemWrites)
        .kv("branches", k.branches).kv("taken", k.taken).kv("prefetchHits", k.prefetchHits).kv("prefetchFlushes", k.prefetchFlushes).end();
    j.key("events").arr(); for (const MicroEvent& e : events_) eventJson(j, e);
    j.end().key("breaks").arr(); for (uint32_t b : breaks_) j.val(b);
    return j.end().end().str();
}

std::string SimSession::memoryJson(long addr) const {
    const Memory& m = cpu_->dataMemory();
    Json j; j.obj().kv("size", m.size()).kv("harvard", cpu_->config().harvard);
    if (addr >= 0) {                                   // kullanicinin istedigi 64 kelimelik pencere
        if (addr % 4 || uint64_t(addr) >= m.size()) throw std::runtime_error("adres 4'ün katı ve veri belleği içinde olmalı");
        j.key("window").obj().kv("addr", addr).key("words").arr();
        for (uint64_t a = uint64_t(addr); a < std::min<uint64_t>(uint64_t(addr) + 256, m.size()); a += 4) j.val(int32_t(m.peek(uint32_t(a))));
        j.end().end();
    }
    j.key("touched").arr();                            // simulasyonda gercekten okunan/yazilan adresler
    for (uint32_t a : touched_) j.obj().kv("addr", a).kv("value", int32_t(m.peek(a))).end();
    j.end().key("symbols").arr();
    for (const Symbol& s : symbols_) {
        j.obj().kv("name", s.name).kv("addr", s.addr).kv("desc", s.desc).kv("input", s.input).kv("count", s.words).key("words").arr();
        for (uint32_t i = 0; i < std::min<uint32_t>(s.words, 512); ++i) j.val(int32_t(m.peek(s.addr + i * 4)));
        j.end().end();
    }
    return j.end().end().str();
}
}  // namespace pf
