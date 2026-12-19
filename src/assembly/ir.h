// Ara gosterim (IR) ve ParkISA Base komutlarina belirlenimci indirgeme.
// Park algoritmasi bu arayuzle BIR KEZ ifade edilir; assembly bundan uretilir.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "architecture/isa.h"

namespace pf {

enum class IrKind { CONST, MOVE, BIN, BINI, LOADSYM, STORESYM, LOADARR, STOREARR, LABEL, JUMP, BRANCH, MINUPDATE, BITTEST, HALT };

struct IrOp {
    IrKind kind = IrKind::HALT;
    Op alu = Op::NOP;                   // BIN/BINI icin islem
    Cond cond = Cond::NONE;             // BRANCH icin kosul
    int d = 0, a = 0, b = 0, c = 0;     // yazmac numaralari
    int32_t imm = 0;
    std::string sym;                    // dizi ya da etiket adi
    uint32_t addr = 0;                  // sembolun mutlak adresi
    int line = 0;                       // ait oldugu ust duzey satir
    std::string text;                   // okunabilir IR metni
    explicit IrOp(IrKind k) : kind(k) {}
};

struct AsmInstr {                       // etiketli, yazmaclari belli assembly komutu
    Instr in;
    std::string target;                 // dallanma etiketi
    std::vector<std::string> labels;
    int ir = -1, line = -1;             // kaynak IR islemi ve ust duzey satir
    int uid = 0;                        // donusum kayitlarini eslemek icin kalici kimlik
};

struct Var { int reg = 0; };            // R0 = sabit sifir

class IrBuilder {
public:
    void line(const std::string& pseudo, int indent = 0);          // yeni ust duzey satir
    Var var(const std::string& name);                              // R1-R13'ten bos yazmac ayirir
    void release(Var v);
    void constant(Var d, int32_t v);
    void move(Var d, Var a);
    void bin(Op op, Var d, Var a, Var b);
    void bini(Op op, Var d, Var a, int32_t imm);
    void loadSym(Var d, const std::string& sym, uint32_t addr);
    void storeSym(Var s, const std::string& sym, uint32_t addr);
    void loadArr(Var d, const std::string& sym, uint32_t base, Var i);   // d = sym[i]
    void storeArr(const std::string& sym, uint32_t base, Var i, Var s);  // sym[i] = s
    void label(const std::string& name);
    void jump(const std::string& label);
    void branch(Cond c, Var a, Var b, const std::string& label);
    void minUpdate(Var best, Var cand, Var tag, Var candTag);      // cand<best ise ikisini guncelle
    void bitTest(Var d, Var word, Var index);
    void halt();

    const std::vector<IrOp>& ops() const { return ops_; }
    const std::vector<std::string>& lines() const { return lines_; }
    const std::vector<std::pair<std::string, int>>& registerMap() const { return regMap_; }
private:
    std::string nm(Var v) const;
    void push(IrOp op, const std::string& text);
    std::vector<IrOp> ops_;
    std::vector<std::string> lines_;
    std::vector<std::pair<std::string, int>> regMap_;
    std::string names_[16];
    bool used_[16] = {true};
};

// Her IR islemini sabit bir Base komut kalibina cevirir (AI ve ozel komut yok).
std::vector<AsmInstr> lowerToBase(const IrBuilder& ir);
// Assembler'in kabul ettigi metin. lines verilirse ust duzey satirlar yorum olur.
std::string asmText(const std::vector<AsmInstr>& code, const std::vector<std::string>* lines = nullptr);
}  // namespace pf
