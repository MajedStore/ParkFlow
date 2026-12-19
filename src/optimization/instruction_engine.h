// Komut Isleme Motoru: Base komut dizisini Enhanced mimariye uygun hale getirir.
// Her donusum, kontrol akisi ve canlilik (liveness) analiziyle guvenli oldugu gosterilirse uygulanir.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "assembly/ir.h"

namespace pf {

enum PassBit : unsigned {
    PASS_CMIN = 1, PASS_INDEX = 2, PASS_BTEST = 4, PASS_FUSE = 8,
    PASS_REDUNDANT = 16, PASS_DEAD = 32, PASS_LOOP = 64,
    PASS_ALL = 127
};
struct PassInfo { unsigned bit; const char* name; const char* reason; const char* safety; };
const std::vector<PassInfo>& passTable();

struct Transform {
    unsigned pass = 0;
    int line = -1;                              // ust duzey algoritma satiri
    std::vector<std::string> before, after;
    int uid = -1;                               // donusum sonrasi ilk komutun kimligi
    int staticDelta = 0;                        // komut sayisi farki
    int cyclesBefore = 0, cyclesAfter = 0;      // bir gecisteki dongu (ontopcu haric, dallanma alinmadan)
    uint64_t executions = 0;                    // calistirmadan sonra profilden doldurulur
};

class InstructionEngine {
public:
    explicit InstructionEngine(unsigned passes = PASS_ALL) : passes_(passes) {}
    std::vector<AsmInstr> run(const std::vector<AsmInstr>& code);
    const std::vector<Transform>& transforms() const { return log_; }
private:
    void fusePatterns(std::vector<AsmInstr>& c, unsigned pass);
    void removeRedundant(std::vector<AsmInstr>& c);
    bool removeDead(std::vector<AsmInstr>& c);
    void invertLoops(std::vector<AsmInstr>& c);
    void record(unsigned pass, const std::vector<AsmInstr>& before, const std::vector<AsmInstr>& after);
    unsigned passes_;
    std::vector<Transform> log_;
};

// Yazmac bit maskeleri: bit 1-15 = R1-R15, bit 16 = durum bayraklari.
constexpr uint32_t FLAG_BIT = 1u << 16;
uint32_t usesOf(const Instr& i);
uint32_t defsOf(const Instr& i);
// Her komuttan sonra canli olan yazmaclar. HALT'ta hicbir yazmac canli degildir
// (program ciktisi yalnizca bellektedir).
std::vector<uint32_t> liveOut(const std::vector<AsmInstr>& code);
}  // namespace pf
