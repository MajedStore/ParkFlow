#include "isa.h"
#include <array>
#include <cstdio>
#include <stdexcept>

namespace pf {
namespace {

// Kontrol kelimesi sablonlari: ayni veri yolunu kullanan komutlar ayni sablonu paylasir.
ControlWord alu3(AluOp a) { ControlWord c; c.portA = PortA::RS1; c.portB = PortB::RS2; c.usesAlu = true; c.aluOp = a; c.regWrite = true; return c; }
ControlWord aluI(AluOp a) { ControlWord c; c.portA = PortA::RS1; c.usesAlu = true; c.immB = true; c.aluOp = a; c.regWrite = true; return c; }
ControlWord alu1(AluOp a) { ControlWord c; c.portA = PortA::RS1; c.usesAlu = true; c.aluOp = a; c.regWrite = true; return c; }
ControlWord load(bool scale) { ControlWord c = aluI(AluOp::ADD); c.scaleA = scale; c.memRead = true; c.wbSel = WbSel::MEM; return c; }
ControlWord store(bool scale) { ControlWord c; c.portA = PortA::RS1; c.portB = PortB::RD; c.usesAlu = true; c.immB = true; c.scaleA = scale; c.aluOp = AluOp::ADD; c.memWrite = true; return c; }
ControlWord branch(Cond k) { ControlWord c; c.cond = k; return c; }
ControlWord fused(Cond k) { ControlWord c; c.portA = PortA::RD; c.portB = PortB::RS1; c.usesAlu = true; c.aluOp = AluOp::SUB; c.cond = k; c.fused = true; return c; }
ControlWord ldi() { ControlWord c; c.usesAlu = true; c.immB = true; c.aluOp = AluOp::PASSB; c.regWrite = true; return c; }
ControlWord cmp() { ControlWord c; c.portA = PortA::RS1; c.portB = PortB::RS2; c.usesAlu = true; c.aluOp = AluOp::SUB; c.flagWrite = true; return c; }
ControlWord cmin() { ControlWord c; c.portA = PortA::RS1; c.portB = PortB::RD; c.usesAlu = true; c.aluOp = AluOp::SUB; c.regWrite = true; c.wbSel = WbSel::REGA; c.condMin = true; return c; }
ControlWord halt() { ControlWord c; c.halt = true; return c; }

const std::vector<InstrInfo>& table() {
    static const std::vector<InstrInfo> T = {
    {Op::NOP, "NOP", Fmt::N, {}, "—", "Hiçbir şey yapmaz.", "NOP", "Sistem"},
    {Op::HALT, "HALT", Fmt::N, halt(), "durdu ← 1", "İşlemciyi durdurur.", "HALT", "Sistem"},
    {Op::ADD, "ADD", Fmt::R3, alu3(AluOp::ADD), "rd ← rs1 + rs2", "32 bit toplama (taşma sarılır).", "ADD R1, R2, R3", "Aritmetik"},
    {Op::SUB, "SUB", Fmt::R3, alu3(AluOp::SUB), "rd ← rs1 − rs2", "32 bit çıkarma.", "SUB R1, R2, R3", "Aritmetik"},
    {Op::AND, "AND", Fmt::R3, alu3(AluOp::AND), "rd ← rs1 & rs2", "Bit düzeyinde VE.", "AND R1, R2, R3", "Mantık"},
    {Op::OR, "OR", Fmt::R3, alu3(AluOp::OR), "rd ← rs1 | rs2", "Bit düzeyinde VEYA.", "OR R1, R2, R3", "Mantık"},
    {Op::XOR, "XOR", Fmt::R3, alu3(AluOp::XOR), "rd ← rs1 ^ rs2", "Bit düzeyinde ÖZEL VEYA.", "XOR R1, R2, R3", "Mantık"},
    {Op::NOT, "NOT", Fmt::R2, alu1(AluOp::NOT), "rd ← ~rs1", "Bitlerin tersini alır.", "NOT R1, R2", "Mantık"},
    {Op::SHL, "SHL", Fmt::R3, alu3(AluOp::SHL), "rd ← rs1 << (rs2 & 31)", "Sola kaydırma.", "SHL R1, R2, R3", "Mantık"},
    {Op::SHR, "SHR", Fmt::R3, alu3(AluOp::SHR), "rd ← rs1 >> (rs2 & 31) (işaretsiz)", "Mantıksal sağa kaydırma.", "SHR R1, R2, R3", "Mantık"},
    {Op::ADDI, "ADDI", Fmt::I, aluI(AluOp::ADD), "rd ← rs1 + imm18", "Anlık değerle toplama. İşaretli 18 bit.", "ADDI R1, R1, 1", "Aritmetik"},
    {Op::ANDI, "ANDI", Fmt::I, aluI(AluOp::AND), "rd ← rs1 & imm18", "Anlık değerle VE (imm işaret genişletilir).", "ANDI R1, R2, 255", "Mantık"},
    {Op::SHLI, "SHLI", Fmt::I, aluI(AluOp::SHL), "rd ← rs1 << (imm18 & 31)", "Sabit miktarda sola kaydırma.", "SHLI R1, R2, 2", "Mantık"},
    {Op::SHRI, "SHRI", Fmt::I, aluI(AluOp::SHR), "rd ← rs1 >> (imm18 & 31)", "Sabit miktarda mantıksal sağa kaydırma.", "SHRI R1, R2, 16", "Mantık"},
    {Op::MOV, "MOV", Fmt::R2, alu1(AluOp::PASSA), "rd ← rs1", "Yazmaçlar arası kopyalama.", "MOV R1, R2", "Veri taşıma"},
    {Op::LDI, "LDI", Fmt::LI, ldi(), "rd ← imm18", "İşaretli 18 bit sabiti yazmaca yükler.", "LDI R1, 42", "Veri taşıma"},
    {Op::LOAD, "LOAD", Fmt::M, load(false), "rd ← MEM[rs1 + imm18]", "Veri belleğinden 32 bit kelime okur.", "LOAD R1, [R2+16]", "Bellek"},
    {Op::STORE, "STORE", Fmt::M, store(false), "MEM[rs1 + imm18] ← rd", "Veri belleğine 32 bit kelime yazar.", "STORE R1, [R2+16]", "Bellek"},
    {Op::CMP, "CMP", Fmt::C2, cmp(), "Z,N,V ← bayraklar(rs1 − rs2)", "İşaretli karşılaştırma; yalnız durum yazmacını günceller.", "CMP R1, R2", "Karşılaştırma"},
    {Op::JMP, "JMP", Fmt::J, branch(Cond::ALWAYS), "PC ← PC + 4 + off26·4", "Koşulsuz dallanma.", "JMP dongu", "Dallanma"},
    {Op::BEQ, "BEQ", Fmt::J, branch(Cond::EQ), "Z=1 ise PC ← PC + 4 + off26·4", "Eşitse dallan.", "BEQ esit", "Dallanma"},
    {Op::BNE, "BNE", Fmt::J, branch(Cond::NE), "Z=0 ise PC ← PC + 4 + off26·4", "Eşit değilse dallan.", "BNE farkli", "Dallanma"},
    {Op::BLT, "BLT", Fmt::J, branch(Cond::LT), "N≠V ise PC ← PC + 4 + off26·4", "İşaretli küçükse dallan.", "BLT kucuk", "Dallanma"},
    {Op::BGE, "BGE", Fmt::J, branch(Cond::GE), "N=V ise PC ← PC + 4 + off26·4", "İşaretli büyük veya eşitse dallan.", "BGE son", "Dallanma"},
    {Op::LDX, "LDX", Fmt::MX, load(true), "rd ← MEM[rs1·4 + imm18]", "Ölçekli indeksle kelime okur (dizi[i]).", "LDX R1, [R2*4+64]", "Özel: ölçekli indeks"},
    {Op::STX, "STX", Fmt::MX, store(true), "MEM[rs1·4 + imm18] ← rd", "Ölçekli indeksle kelime yazar (dizi[i] = x).", "STX R1, [R2*4+64]", "Özel: ölçekli indeks"},
    {Op::CBEQ, "CBEQ", Fmt::CB, fused(Cond::EQ), "ra = rb ise PC ← PC + 4 + off18·4", "Karşılaştır ve eşitse dallan.", "CBEQ R1, R2, esit", "Özel: kaynaşık dallanma"},
    {Op::CBNE, "CBNE", Fmt::CB, fused(Cond::NE), "ra ≠ rb ise PC ← PC + 4 + off18·4", "Karşılaştır ve farklıysa dallan.", "CBNE R1, R0, atla", "Özel: kaynaşık dallanma"},
    {Op::CBLT, "CBLT", Fmt::CB, fused(Cond::LT), "ra < rb ise PC ← PC + 4 + off18·4", "Karşılaştır ve küçükse dallan.", "CBLT R1, R2, dongu", "Özel: kaynaşık dallanma"},
    {Op::CBGE, "CBGE", Fmt::CB, fused(Cond::GE), "ra ≥ rb ise PC ← PC + 4 + off18·4", "Karşılaştır ve büyük/eşitse dallan.", "CBGE R1, R2, son", "Özel: kaynaşık dallanma"},
    {Op::CMIN, "CMIN", Fmt::CM, cmin(), "rs1 < rd ise { rd ← rs1; rx ← rs2 }", "Koşullu en küçük seçimi: aday daha iyiyse değeri ve etiketini birlikte günceller.", "CMIN R5, R7, R6, R4", "Özel: koşullu seçim"},
    {Op::BTEST, "BTEST", Fmt::R3, alu3(AluOp::BITX), "rd ← (rs1 >> (rs2 & 31)) & 1", "Paketlenmiş kelimeden tek bit çıkarır.", "BTEST R1, R2, R3", "Özel: bit testi"},
    };
    return T;
}

int32_t signExtend(uint32_t v, int bits) {
    const uint32_t m = 1u << (bits - 1);
    v &= (1u << bits) - 1;
    return static_cast<int32_t>((v ^ m) - m);
}
void checkReg(int r) { if (r < 0 || r > 15) throw std::runtime_error("yazmaç numarası 0-15 aralığında olmalı"); }
void checkImm(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo || v > hi) throw std::runtime_error("anlık değer aralık dışı: " + std::to_string(v) + " (izin verilen " + std::to_string(lo) + ".." + std::to_string(hi) + ")");
}
}  // namespace

const std::vector<InstrInfo>& instructionSet() { return table(); }

const InstrInfo* findInfo(uint8_t opcode) {
    static const std::array<const InstrInfo*, 64> index = [] {
        std::array<const InstrInfo*, 64> a{};
        for (const auto& i : table()) a[static_cast<uint8_t>(i.op)] = &i;
        return a;
    }();
    return opcode < 64 ? index[opcode] : nullptr;
}
const InstrInfo& infoOf(Op op) { return *findInfo(static_cast<uint8_t>(op)); }
const InstrInfo* findByName(const std::string& n) {
    for (const auto& i : table()) if (n == i.name) return &i;
    return nullptr;
}

uint32_t encode(const Instr& i) {
    checkReg(i.rd); checkReg(i.rs1); checkReg(i.rs2); checkReg(i.rx);
    uint32_t w = static_cast<uint32_t>(i.op) << 26;
    const uint32_t rd = uint32_t(i.rd) << 22, rs1 = uint32_t(i.rs1) << 18, rs2 = uint32_t(i.rs2) << 14, rx = uint32_t(i.rx) << 10;
    switch (infoOf(i.op).fmt) {
        case Fmt::N: break;
        case Fmt::R3: w |= rd | rs1 | rs2; break;
        case Fmt::R2: w |= rd | rs1; break;
        case Fmt::C2: w |= rs1 | rs2; break;
        case Fmt::CM: w |= rd | rs1 | rs2 | rx; break;
        case Fmt::LI: checkImm(i.imm, IMM18_MIN, IMM18_MAX); w |= rd | (uint32_t(i.imm) & 0x3FFFF); break;
        case Fmt::I: case Fmt::M: case Fmt::MX: case Fmt::CB:
            checkImm(i.imm, IMM18_MIN, IMM18_MAX); w |= rd | rs1 | (uint32_t(i.imm) & 0x3FFFF); break;
        case Fmt::J: checkImm(i.imm, OFF26_MIN, OFF26_MAX); w |= uint32_t(i.imm) & 0x3FFFFFF; break;
    }
    return w;
}

bool decode(uint32_t w, Instr& o, std::string& err) {
    const InstrInfo* inf = findInfo(uint8_t(w >> 26));
    if (!inf) { char b[64]; std::snprintf(b, sizeof b, "tanımsız işlem kodu 0x%02X", unsigned(w >> 26)); err = b; return false; }
    o = Instr{}; o.op = inf->op;
    const int rd = (w >> 22) & 15, rs1 = (w >> 18) & 15, rs2 = (w >> 14) & 15, rx = (w >> 10) & 15;
    uint32_t reserved = 0;     // sifir olmasi gereken bitler
    switch (inf->fmt) {
        case Fmt::N: reserved = w & 0x3FFFFFF; break;
        case Fmt::R3: o.rd = rd; o.rs1 = rs1; o.rs2 = rs2; reserved = w & 0x3FFF; break;
        case Fmt::R2: o.rd = rd; o.rs1 = rs1; reserved = w & 0x3FFFF; break;
        case Fmt::C2: o.rs1 = rs1; o.rs2 = rs2; reserved = w & (0x3C00000 | 0x3FFF); break;
        case Fmt::CM: o.rd = rd; o.rs1 = rs1; o.rs2 = rs2; o.rx = rx; reserved = w & 0x3FF; break;
        case Fmt::LI: o.rd = rd; o.imm = signExtend(w, 18); reserved = w & 0x3C0000; break;
        case Fmt::I: case Fmt::M: case Fmt::MX: case Fmt::CB: o.rd = rd; o.rs1 = rs1; o.imm = signExtend(w, 18); break;
        case Fmt::J: o.imm = signExtend(w, 26); break;
    }
    if (reserved) { err = std::string(inf->name) + ": ayrılmış bitler sıfır değil"; return false; }
    return true;
}

std::string toText(const Instr& i, const std::string& target) {
    const InstrInfo& f = infoOf(i.op);
    auto r = [](int n) { return "R" + std::to_string(n); };
    auto off = [](int32_t v) { return v == 0 ? std::string() : (v > 0 ? "+" : "") + std::to_string(v); };
    const std::string s = f.name;
    switch (f.fmt) {
        case Fmt::N: return s;
        case Fmt::R3: return s + " " + r(i.rd) + ", " + r(i.rs1) + ", " + r(i.rs2);
        case Fmt::R2: return s + " " + r(i.rd) + ", " + r(i.rs1);
        case Fmt::C2: return s + " " + r(i.rs1) + ", " + r(i.rs2);
        case Fmt::I: return s + " " + r(i.rd) + ", " + r(i.rs1) + ", " + std::to_string(i.imm);
        case Fmt::LI: return s + " " + r(i.rd) + ", " + std::to_string(i.imm);
        case Fmt::M: return s + " " + r(i.rd) + ", [" + r(i.rs1) + off(i.imm) + "]";
        case Fmt::MX: return s + " " + r(i.rd) + ", [" + r(i.rs1) + "*4" + off(i.imm) + "]";
        case Fmt::J: return s + " " + target;
        case Fmt::CB: return s + " " + r(i.rd) + ", " + r(i.rs1) + ", " + target;
        case Fmt::CM: return s + " " + r(i.rd) + ", " + r(i.rs1) + ", " + r(i.rx) + ", " + r(i.rs2);
    }
    return s;
}

std::string disassemble(uint32_t w) {
    Instr i; std::string err;
    if (!decode(w, i, err)) return "??? (" + err + ")";
    return toText(i, "PC+4" + std::string(i.imm >= 0 ? "+" : "") + std::to_string(i.imm * 4));
}

const char* aluOpName(AluOp a) {
    static const char* n[] = {"ADD", "SUB", "AND", "OR", "XOR", "NOT", "SHL", "SHR", "PASSA", "PASSB", "BITX"};
    return n[static_cast<int>(a)];
}
const char* condName(Cond c) {
    static const char* n[] = {"-", "ALWAYS", "EQ", "NE", "LT", "GE"};
    return n[static_cast<int>(c)];
}
const char* fmtName(Fmt f) {
    static const char* n[] = {"N", "R3", "R2", "C2", "I", "LI", "M", "MX", "J", "CB", "CM"};
    return n[static_cast<int>(f)];
}
}  // namespace pf
