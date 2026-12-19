// ParkISA komut seti tanimi: islem kodlari, bicimler, kodlama ve cozme.
// Tum komutlar 32 bittir. Alanlar (bit numaralari dahil):
//   op[31:26] rd[25:22] rs1[21:18] rs2[17:14] rx[13:10]   (yazmac bicimleri)
//   op[31:26] rd[25:22] rs1[21:18] imm18[17:0]            (anlik deger bicimleri)
//   op[31:26] off26[25:0]                                 (dallanma bicimi)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pf {

enum class Op : uint8_t {
    NOP = 0x00, HALT = 0x01,
    ADD = 0x02, SUB = 0x03, AND = 0x04, OR = 0x05, XOR = 0x06, NOT = 0x07, SHL = 0x08, SHR = 0x09,
    ADDI = 0x0A, ANDI = 0x0B, SHLI = 0x0C, SHRI = 0x0D,
    MOV = 0x0E, LDI = 0x0F,
    LOAD = 0x10, STORE = 0x11,
    CMP = 0x12, JMP = 0x13, BEQ = 0x14, BNE = 0x15, BLT = 0x16, BGE = 0x17,
    // --- Yalnizca ParkISA Enhanced (op >= 0x20) ---
    LDX = 0x20, STX = 0x21,
    CBEQ = 0x22, CBNE = 0x23, CBLT = 0x24, CBGE = 0x25,
    CMIN = 0x26, BTEST = 0x27
};

enum class Fmt : uint8_t {
    N,    // islenen yok
    R3,   // op rd, rs1, rs2
    R2,   // op rd, rs1
    C2,   // op rs1, rs2          (CMP)
    I,    // op rd, rs1, imm18
    LI,   // op rd, imm18
    M,    // op rd, [rs1+imm18]
    MX,   // op rd, [rs1*4+imm18]
    J,    // op etiket            (off26, kelime cinsinden, PC+4'e gore)
    CB,   // op ra, rb, etiket    (ra=rd alani, rb=rs1 alani, off18)
    CM    // op rd, rs1, rx, rs2  (CMIN)
};

enum class AluOp : uint8_t { ADD, SUB, AND, OR, XOR, NOT, SHL, SHR, PASSA, PASSB, BITX };
enum class PortA : uint8_t { NONE, RS1, RD };
enum class PortB : uint8_t { NONE, RS2, RD, RS1 };
enum class Cond : uint8_t { NONE, ALWAYS, EQ, NE, LT, GE };
enum class WbSel : uint8_t { ALU, MEM, REGA, REGC };

// Kontrol biriminin her islem kodu icin tuttugu kontrol kelimesi. CPU komutlari
// mnemonik adina gore degil, bu kelimeden uretilen sinyallere gore yurutur.
struct ControlWord {
    PortA portA = PortA::NONE;
    PortB portB = PortB::NONE;
    bool usesAlu = false;       // EXEC asamasinda ALU calisir
    bool scaleA = false;        // ALUSrcA: 0=A, 1=A*4 (olcekli indeks)
    bool immB = false;          // ALUSrcB: 0=B, 1=imm
    AluOp aluOp = AluOp::ADD;
    bool flagWrite = false;
    bool memRead = false, memWrite = false;
    bool regWrite = false;
    WbSel wbSel = WbSel::ALU;
    Cond cond = Cond::NONE;     // dallanma kosulu
    bool fused = false;         // kosul durum yazmacindan degil dogrudan ALU bayraklarindan
    bool condMin = false;       // CMIN: kosullu iki adimli geri yazma
    bool halt = false;
};

struct InstrInfo {
    Op op;
    const char* name;
    Fmt fmt;
    ControlWord cw;
    const char* semantics;
    const char* descTr;
    const char* example;
    const char* category;
    bool custom() const { return static_cast<uint8_t>(op) >= 0x20; }
};

struct Instr {                 // cozulmus (decode edilmis) komut
    Op op = Op::NOP;
    int rd = 0, rs1 = 0, rs2 = 0, rx = 0;
    int32_t imm = 0;           // imm18 / off18 / off26 (isaret genisletilmis)
    bool operator==(const Instr& o) const {
        return op == o.op && rd == o.rd && rs1 == o.rs1 && rs2 == o.rs2 && rx == o.rx && imm == o.imm;
    }
};

constexpr int32_t IMM18_MAX = (1 << 17) - 1, IMM18_MIN = -(1 << 17);
constexpr int32_t OFF26_MAX = (1 << 25) - 1, OFF26_MIN = -(1 << 25);

const std::vector<InstrInfo>& instructionSet();
const InstrInfo* findInfo(uint8_t opcode);           // tanimsiz ise nullptr
const InstrInfo& infoOf(Op op);
const InstrInfo* findByName(const std::string& upperName);

uint32_t encode(const Instr& i);                     // aralik disi alanda std::runtime_error
bool decode(uint32_t word, Instr& out, std::string& err);
std::string disassemble(uint32_t word);              // dallanmalar "PC+4+n" bicimindedir
std::string toText(const Instr& i, const std::string& target);
const char* aluOpName(AluOp a);
const char* condName(Cond c);
const char* fmtName(Fmt f);

}  // namespace pf
