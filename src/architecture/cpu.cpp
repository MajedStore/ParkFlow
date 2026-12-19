#include "cpu.h"
#include <stdexcept>

namespace pf {

CPU::CPU(CpuConfig cfg)
    : cfg_(cfg), imem_(cfg.harvard ? IMEM_BYTES : DMEM_BYTES), dmem_(cfg.harvard ? DMEM_BYTES : 0) {}

void CPU::loadProgram(const std::vector<uint32_t>& w) {
    const uint32_t limit = cfg_.harvard ? IMEM_BYTES : UNIFIED_DATA_BASE;
    if (w.size() * 4 > limit) throw std::runtime_error("program komut belleğine sığmıyor");
    for (size_t i = 0; i < w.size(); ++i) imem_.poke(uint32_t(i * 4), w[i]);
    programBytes_ = uint32_t(w.size() * 4);
    reset();
}

void CPU::loadData(uint32_t base, const std::vector<uint32_t>& w) {
    Memory& m = dataMemory();
    if (base + w.size() * 4ull > m.size()) throw std::runtime_error("veri belleğe sığmıyor");
    for (size_t i = 0; i < w.size(); ++i) m.poke(base + uint32_t(i * 4), w[i]);
}

void CPU::reset() {
    rf_.clear(); flags_ = {}; pc_ = ir_ = 0;
    A_ = B_ = C_ = aluOut_ = mdr_ = target_ = 0; take_ = false;
    stage_ = lastTimed_ = Stage::FETCH; pfValid_ = false; pfAddr_ = pfWord_ = 0;
    halted_ = false; fault_.clear();
    ctr_ = {}; ev_ = {}; cur_ = {}; info_ = nullptr;
    profile_.assign(programBytes_ / 4, 0);
}

uint64_t CPU::run(uint64_t maxInstr) {
    uint64_t n = 0;
    while (!halted_ && n < maxInstr) { stepInstruction(); ++n; }
    if (!halted_) raise("komut sınırı aşıldı (sonsuz döngü koruması)");
    return n;
}

// Tek bir mikro islem yurutur. Siralama ControlUnit::next(), yapilacak is
// ControlUnit::signals() tarafindan belirlenir.
const MicroEvent& CPU::microStep() {
    if (halted_) return ev_;
    const Stage s = stage_;
    static const ControlWord none;
    const ControlWord& cw = (s == Stage::FETCH || s == Stage::DECODE || !info_) ? none : info_->cw;
    const Signals sig = ControlUnit::signals(s, cw, take_);
    ev_ = MicroEvent{};
    ev_.stage = s; ev_.sig = sig; ev_.pc = pc_;
    int cost = ControlUnit::cycles(s);
    std::string err;

    switch (s) {
        case Stage::FETCH:
            if (pfValid_ && pfAddr_ == pc_) {            // kelime onceki komutun son dongusunde alindi
                ir_ = pfWord_; pfValid_ = false; cost = 0;
                ev_.fromPrefetch = true; ++ctr_.prefetchHits;
            } else {
                if (!imem_.check(pc_, err) || pc_ >= programBytes_) {
                    raise("komut getirme hatası: PC=" + std::to_string(pc_) + " program dışında"); break;
                }
                ir_ = imem_.peek(pc_); ++ctr_.imemReads;
            }
            ev_.memAddr = pc_; ev_.memData = ir_;
            break;

        case Stage::DECODE:
            if (!decode(ir_, cur_, err)) { raise("geçersiz komut: " + err); break; }
            info_ = &infoOf(cur_.op);
            if (info_->custom() && !cfg_.customIsa) {
                raise(std::string("geçersiz komut: ") + info_->name + " ParkISA Base'de tanımlı değil"); break;
            }
            take_ = false;
            ++ctr_.executed; ++ctr_.perOp[size_t(cur_.op)];
            ++profile_[pc_ / 4];
            break;

        case Stage::OPREAD:
            if (cw.portA != PortA::NONE) {
                ev_.regA = cw.portA == PortA::RS1 ? cur_.rs1 : cur_.rd;
                A_ = ev_.valA = rf_.read(ev_.regA); ++ctr_.regReads;
            }
            if (cw.portB != PortB::NONE) {
                ev_.regB = cw.portB == PortB::RS2 ? cur_.rs2 : cw.portB == PortB::RD ? cur_.rd : cur_.rs1;
                B_ = ev_.valB = rf_.read(ev_.regB); ++ctr_.regReads;
            }
            break;

        case Stage::EXEC: {
            Flags f = flags_;
            if (sig.aluEnable) {
                // Kullanilmayan giris 0 kabul edilir: eski mandal degeri etkin bir islenen gibi gosterilmez.
                ev_.aluA = !sig.aluSrcAUsed ? 0 : sig.aluSrcAScaled ? A_ << 2 : A_;
                ev_.aluB = !sig.aluSrcBUsed ? 0 : sig.aluSrcBImm ? uint32_t(cur_.imm) : B_;
                const AluResult r = aluCompute(sig.aluOp, ev_.aluA, ev_.aluB);
                aluOut_ = ev_.aluOut = r.out; f = r.flags; ++ctr_.aluOps;
                if (sig.flagWrite) flags_ = r.flags;
            }
            ev_.flags = f;
            if (sig.branch || sig.jump) {                // ayri dallanma toplayicisi
                target_ = ev_.target = pc_ + 4 + uint32_t(cur_.imm) * 4;
                take_ = ControlUnit::evalCond(cw.cond, cw.fused ? f : flags_);
                ++ctr_.branches; ++(take_ ? ctr_.taken : ctr_.notTaken);
            }
            if (cw.condMin) take_ = ControlUnit::evalCond(Cond::LT, f);
            ev_.take = take_;
            break;
        }

        case Stage::MEM: {
            Memory& m = dataMemory();
            ev_.memAddr = aluOut_;
            if (!m.check(aluOut_, err)) { raise("veri belleği hatası: " + err); break; }
            if (!cfg_.harvard && sig.memWrite && aluOut_ < programBytes_) { raise("program alanına yazma girişimi"); break; }
            if (sig.memRead) { mdr_ = ev_.memData = m.peek(aluOut_); ++ctr_.dmemReads; }
            if (sig.memWrite) { m.poke(aluOut_, B_); ev_.memData = B_; ++ctr_.dmemWrites; }
            break;
        }

        case Stage::WB:
            if (sig.regRead) { ev_.regC = cur_.rs2; C_ = ev_.valC = rf_.read(cur_.rs2); ++ctr_.regReads; }
            ev_.wbReg = cur_.rd;
            ev_.wbVal = sig.wbSel == WbSel::MEM ? mdr_ : sig.wbSel == WbSel::REGA ? A_ : aluOut_;
            rf_.write(ev_.wbReg, ev_.wbVal); ++ctr_.regWrites;
            break;

        case Stage::WB2:
            ev_.wbReg = cur_.rx; ev_.wbVal = C_;
            rf_.write(ev_.wbReg, ev_.wbVal); ++ctr_.regWrites;
            break;

        case Stage::PCUPD: {
            if (cw.halt) { halted_ = true; ev_.nextPc = pc_; break; }
            ev_.take = take_; ev_.target = target_;
            const uint32_t seq = pc_ + 4;
            const uint32_t nextPc = sig.pcSrcTarget ? target_ : seq;
            if (cfg_.prefetch && seq < programBytes_) {
                // Ontopcu, komutun son dongusunde siradaki adresi okumaya calisir.
                if (!cfg_.harvard && lastTimed_ == Stage::MEM) {
                    ev_.portConflict = true; ++ctr_.portConflicts;   // tek kapi STORE tarafindan mesgul
                } else {
                    pfWord_ = imem_.peek(seq); pfAddr_ = seq; pfValid_ = true; ++ctr_.imemReads;
                    ev_.prefetchIssued = true; ev_.prefetchAddr = seq;
                    if (nextPc != seq) { pfValid_ = false; ev_.prefetchFlushed = true; ++ctr_.prefetchFlushes; }
                }
            }
            pc_ = ev_.nextPc = nextPc;
            break;
        }
    }

    if (cost) lastTimed_ = s;
    ctr_.cycles += uint64_t(cost);
    ev_.cycle = ctr_.cycles ? ctr_.cycles : 1;
    ev_.ir = ir_;
    if (!halted_) stage_ = ControlUnit::next(s, s == Stage::DECODE ? info_->cw : cw, take_);
    return ev_;
}
}  // namespace pf
