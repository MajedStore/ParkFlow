// ParkISA islemcisi: cok donguli (multi-cycle) yurutme yapan simule makine.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "components.h"
#include "control_unit.h"
#include "isa.h"

namespace pf {

struct CpuConfig {
    bool customIsa = false;   // LDX, STX, CBxx, CMIN, BTEST cozulur mu?
    bool harvard = false;     // komut ve veri bellegi ayri kapili mi?
    bool prefetch = false;    // tek girisli ontopcu tampon var mi?
    static CpuConfig base() { return {}; }
    static CpuConfig enhanced() { return {true, true, true}; }
};

constexpr uint32_t IMEM_BYTES = 16 * 1024;       // Enhanced komut bellegi
constexpr uint32_t DMEM_BYTES = 64 * 1024;       // Enhanced veri bellegi / Base tumlesik bellek
constexpr uint32_t UNIFIED_DATA_BASE = 0x2000;   // Base'de verinin basladigi adres

struct Counters {
    uint64_t cycles = 0, executed = 0;
    uint64_t imemReads = 0, dmemReads = 0, dmemWrites = 0;
    uint64_t branches = 0, taken = 0, notTaken = 0;
    uint64_t prefetchHits = 0, prefetchFlushes = 0, portConflicts = 0;
    uint64_t aluOps = 0, regReads = 0, regWrites = 0;
    std::array<uint64_t, 64> perOp{};
};

// Bir mikro islemin gercek yurutme kaydi. Simulator arayuzu yalnizca bunu gosterir.
struct MicroEvent {
    Stage stage = Stage::FETCH;
    Signals sig;
    uint64_t cycle = 0;          // bu mikro islemin ait oldugu dongu (1'den baslar)
    uint32_t pc = 0, ir = 0;
    int regA = -1, regB = -1, regC = -1;
    uint32_t valA = 0, valB = 0, valC = 0;
    uint32_t aluA = 0, aluB = 0, aluOut = 0;
    Flags flags;
    uint32_t memAddr = 0, memData = 0;
    int wbReg = -1;
    uint32_t wbVal = 0;
    bool take = false;           // dallanma alindi / CMIN kosulu saglandi
    uint32_t target = 0, nextPc = 0;
    bool fromPrefetch = false, prefetchIssued = false, prefetchFlushed = false, portConflict = false;
    uint32_t prefetchAddr = 0;
};

class CPU {
public:
    explicit CPU(CpuConfig cfg = {});

    void loadProgram(const std::vector<uint32_t>& words);      // adres 0'dan baslar
    void loadData(uint32_t base, const std::vector<uint32_t>& words);
    void reset();                                              // bellek korunur

    const MicroEvent& microStep();
    void stepInstruction() { do microStep(); while (stage_ != Stage::FETCH && !halted_); }
    uint64_t run(uint64_t maxInstr = 50'000'000);              // HALT/hata/limit

    bool halted() const { return halted_; }
    const std::string& fault() const { return fault_; }
    uint32_t pc() const { return pc_; }
    uint32_t ir() const { return ir_; }
    Stage stage() const { return stage_; }                     // siradaki asama
    const Flags& flags() const { return flags_; }
    uint32_t reg(int i) const { return rf_.read(i); }
    const Counters& counters() const { return ctr_; }
    const CpuConfig& config() const { return cfg_; }
    const std::vector<uint64_t>& profile() const { return profile_; }   // komut basina yurutme sayisi
    const Memory& dataMemory() const { return cfg_.harvard ? dmem_ : imem_; }
    Memory& dataMemory() { return cfg_.harvard ? dmem_ : imem_; }
    const Memory& instrMemory() const { return imem_; }
    bool prefetchValid() const { return pfValid_; }
    uint32_t prefetchAddr() const { return pfAddr_; }
    uint32_t prefetchWord() const { return pfWord_; }

private:
    void raise(const std::string& msg) { fault_ = msg; halted_ = true; }

    CpuConfig cfg_;
    Memory imem_, dmem_;         // Base'de yalnizca imem_ (tumlesik) kullanilir
    RegisterFile rf_;
    uint32_t pc_ = 0, ir_ = 0;
    Flags flags_;
    Instr cur_;                  // cozulmus komut
    const InstrInfo* info_ = nullptr;
    uint32_t A_ = 0, B_ = 0, C_ = 0, aluOut_ = 0, mdr_ = 0, target_ = 0;   // ara mandallar
    bool take_ = false;
    Stage stage_ = Stage::FETCH, lastTimed_ = Stage::FETCH;
    bool pfValid_ = false; uint32_t pfAddr_ = 0, pfWord_ = 0;
    bool halted_ = false;
    std::string fault_;
    Counters ctr_;
    std::vector<uint64_t> profile_;
    uint32_t programBytes_ = 0;
    MicroEvent ev_;
};
}  // namespace pf
