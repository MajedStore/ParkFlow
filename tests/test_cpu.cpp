// Islemci ve assembler testleri.
#include <fstream>
#include <iterator>
#include <random>
#include "test_framework.h"
using namespace pf;

static std::string asmError(const std::string& s) { try { assemble(s); } catch (const AsmError& e) { return e.what(); } return ""; }
static std::string slurp(const char* f) { std::ifstream i(f); return {std::istreambuf_iterator<char>(i), {}}; }

TEST("İşlemci", "aritmetik komutlar ve taşma") {
    CPU c = runAsm("LDI R1, 7\nLDI R2, -3\nADD R3,R1,R2\nSUB R4,R1,R2\nADDI R5,R1,100\nLDI R6,1\nSHLI R6,R6,31\nADDI R7,R6,-1\nADDI R8,R7,1\nHALT");
    EQ(R(c, 3), 4); EQ(R(c, 4), 10); EQ(R(c, 5), 107); EQ(c.reg(7), 0x7FFFFFFFu); EQ(c.reg(8), 0x80000000u);
}
TEST("İşlemci", "mantık ve kaydırma komutları") {
    CPU c = runAsm("LDI R1, 0xF0\nLDI R2, 0x3C\nAND R3,R1,R2\nOR R4,R1,R2\nXOR R5,R1,R2\nNOT R6,R1\nLDI R7,4\nSHL R8,R1,R7\nSHR R9,R1,R7\nLDI R10,-1\nSHRI R11,R10,28\nANDI R12,R10,255\nLDI R13,33\nSHL R14,R7,R13\nHALT");
    EQ(R(c, 3), 0x30); EQ(R(c, 4), 0xFC); EQ(R(c, 5), 0xCC); EQ(c.reg(6), 0xFFFFFF0Fu); EQ(R(c, 8), 0xF00); EQ(R(c, 9), 0xF); EQ(R(c, 11), 15); EQ(R(c, 12), 255);
    EQ(R(c, 14), 8);   // kaydirma miktari mod 32
}
TEST("İşlemci", "R0 sıfırdır, yazılamaz; MOV ve LDI sınır değerleri") {
    CPU c = runAsm("LDI R0, 55\nMOV R1, R0\nLDI R2, 131071\nLDI R3, -131072\nMOV R4, R3\nHALT");
    EQ(R(c, 0), 0); EQ(R(c, 1), 0); EQ(R(c, 2), 131071); EQ(R(c, 4), -131072);
}
TEST("İşlemci", "bellek okuma/yazma ve little-endian düzen") {
    CPU c = runAsm("LDI R1, 0x1234\nLDI R2, 64\nSTORE R1,[R2+4]\nLOAD R3,[R2+4]\nLOAD R4,[R0+68]\nHALT");
    EQ(R(c, 3), 0x1234); EQ(R(c, 4), 0x1234); EQ(int(c.dataMemory().byteAt(68)), 0x34); EQ(int(c.dataMemory().byteAt(69)), 0x12);
    EQ(c.counters().dmemReads, uint64_t(2)); EQ(c.counters().dmemWrites, uint64_t(1));
}
TEST("İşlemci", "CMP bayrakları: Z, N, V") {
    auto f = [](const char* a, const char* b) { return runAsm(std::string("LDI R1,") + a + "\nLDI R2," + b + "\nCMP R1,R2\nHALT").flags(); };
    CHECK(f("5", "5").Z); CHECK(!f("5", "5").N); CHECK(f("3", "5").N); CHECK(!f("3", "5").Z);
    const Flags v = runAsm("LDI R1,1\nSHLI R1,R1,31\nLDI R2,1\nCMP R1,R2\nHALT").flags();   // INT_MIN - 1 tasar
    CHECK(v.V); CHECK(!v.N);
}
TEST("İşlemci", "yalnızca CMP bayrak yazar") {
    CPU c = runAsm("LDI R1,5\nCMP R1,R1\nADDI R2,R1,3\nSUB R3,R0,R1\nCBLT R3,R1,s\ns: HALT");
    CHECK(c.flags().Z); CHECK(!c.flags().N);
}
TEST("İşlemci", "koşullu dallanmalar (işaretli, tüm ikililer)") {
    const int v[] = {-131072, -5, -1, 0, 1, 7, 131071};
    for (int a : v) for (int b : v) {
        auto taken = [&](const std::string& br) {
            const std::string body = br[0] == 'C' ? br + " R1,R2,evet" : "CMP R1,R2\n" + br + " evet";
            return R(runAsm("LDI R1," + std::to_string(a) + "\nLDI R2," + std::to_string(b) + "\n" + body + "\nHALT\nevet: LDI R3,1\nHALT"), 3) == 1;
        };
        EQ(taken("BEQ"), a == b); EQ(taken("BNE"), a != b); EQ(taken("BLT"), a < b); EQ(taken("BGE"), a >= b);
        EQ(taken("CBEQ"), a == b); EQ(taken("CBNE"), a != b); EQ(taken("CBLT"), a < b); EQ(taken("CBGE"), a >= b);
    }
}
TEST("İşlemci", "taşan karşılaştırmada BLT/CBLT doğru") {
    const std::string pre = "LDI R1,1\nSHLI R1,R1,31\nLDI R2,1\n";       // INT_MIN < 1
    EQ(R(runAsm(pre + "CMP R1,R2\nBLT e\nHALT\ne: LDI R3,1\nHALT"), 3), 1);
    EQ(R(runAsm(pre + "CBLT R1,R2,e\nHALT\ne: LDI R3,1\nHALT"), 3), 1);
}
TEST("İşlemci", "JMP ve PC ilerlemesi") {
    CPU c = runAsm("JMP a\nLDI R1,1\na: LDI R2,2\nHALT");
    EQ(R(c, 1), 0); EQ(R(c, 2), 2); EQ(c.pc(), 12u); EQ(c.counters().executed, uint64_t(3));
    CPU s(CpuConfig::base()); s.loadProgram(assemble("NOP\nJMP x\nNOP\nx: HALT").words);
    s.stepInstruction(); EQ(s.pc(), 4u); s.stepInstruction(); EQ(s.pc(), 12u); s.stepInstruction(); CHECK(s.halted());
}
TEST("İşlemci", "özel komut LDX/STX") {
    CPU c = runAsm("LDI R1,3\nLDI R2,77\nSTX R2,[R1*4+100]\nLOAD R3,[R0+112]\nLDX R4,[R1*4+100]\nLDX R1,[R1*4+100]\nHALT");
    EQ(R(c, 3), 77); EQ(R(c, 4), 77); EQ(R(c, 1), 77);
}
TEST("İşlemci", "özel komut CMIN: güncelleme, eşitlik, işaret") {
    auto f = [](int best, int cand) { return runAsm("LDI R5," + std::to_string(best) + "\nLDI R7," + std::to_string(cand) + "\nLDI R6,-9\nLDI R4,3\nCMIN R5,R7,R6,R4\nHALT"); };
    CPU a = f(10, 4); EQ(R(a, 5), 4); EQ(R(a, 6), 3);
    CPU b = f(4, 4); EQ(R(b, 5), 4); EQ(R(b, 6), -9);
    CPU c = f(4, 10); EQ(R(c, 5), 4); EQ(R(c, 6), -9);
    CPU d = f(0, -2); EQ(R(d, 5), -2); EQ(R(d, 6), 3);
}
TEST("İşlemci", "özel komut BTEST: 32 bit konumu") {
    for (int i = 0; i < 40; ++i) {
        CPU c = runAsm("LDI R1,0x15A5A\nSHLI R2,R1,15\nOR R1,R1,R2\nLDI R3," + std::to_string(i) + "\nBTEST R4,R1,R3\nHALT");
        EQ(c.reg(4), (c.reg(1) >> (i & 31)) & 1u);
    }
}
TEST("İşlemci", "geçersiz komut: tanımsız kod, ayrılmış bit, Base'de özel komut") {
    CPU a(CpuConfig::enhanced()); a.loadProgram({0xFC000000u}); a.run(); CHECK(a.halted()); CHECK(has(a.fault(), "tanımsız"));
    Instr add; add.op = Op::ADD; add.rd = 1; add.rs1 = 2; add.rs2 = 3;
    CPU b(CpuConfig::enhanced()); b.loadProgram({encode(add) | 1u}); b.run(); CHECK(has(b.fault(), "ayrılmış"));
    CPU c = runAsm("BTEST R1,R2,R3\nHALT", CpuConfig::base()); CHECK(has(c.fault(), "Base")); EQ(c.counters().executed, uint64_t(0));
}
TEST("İşlemci", "bellek sınırı, hizasız erişim, program alanı koruması") {
    CHECK(has(runAsm("LDI R1,65536\nLOAD R2,[R1]\nHALT").fault(), "sınırı"));
    CHECK(has(runAsm("LDI R1,-4\nSTORE R2,[R1]\nHALT").fault(), "sınırı"));
    CHECK(has(runAsm("LOAD R2,[R0+2]\nHALT").fault(), "hizasız"));
    CHECK(runAsm("LDI R1,65532\nLOAD R2,[R1]\nHALT").fault().empty());
    CHECK(has(runAsm("STORE R0,[R0]\nHALT", CpuConfig::base()).fault(), "program alanına"));
    CHECK(has(runAsm("NOP").fault(), "getirme"));                        // HALT yok: program sonu
}
TEST("İşlemci", "sıfırlama, HALT sonrası sabitlik, sonsuz döngü sınırı") {
    CPU c = runAsm("LDI R1,5\nCMP R1,R1\nHALT");
    const uint64_t cyc = c.counters().cycles; c.microStep(); EQ(c.counters().cycles, cyc);
    c.reset(); EQ(R(c, 1), 0); EQ(c.pc(), 0u); CHECK(!c.halted()); CHECK(!c.flags().Z); EQ(c.counters().cycles, uint64_t(0));
    c.run(); EQ(c.counters().cycles, cyc);
    CPU l(CpuConfig::base()); l.loadProgram(assemble("x: JMP x").words); l.run(1000); CHECK(has(l.fault(), "sınırı"));
}
TEST("İşlemci", "döngü modeli: belgelenen komut maliyetleri") {
    auto cyc = [](const std::string& ins) {       // ongetirme kapali: maliyet dogrudan gorunur
        CPU c(CpuConfig{true, false, false}); c.loadProgram(assemble(ins + "\nson: HALT").words); c.stepInstruction(); return int(c.counters().cycles);
    };
    EQ(cyc("NOP"), 2); EQ(cyc("ADD R1,R2,R3"), 4); EQ(cyc("LDI R1,1"), 4); EQ(cyc("LOAD R1,[R0+8192]"), 5); EQ(cyc("STORE R1,[R0+8192]"), 4);
    EQ(cyc("CMP R1,R2"), 3); EQ(cyc("JMP son"), 3); EQ(cyc("BEQ son"), 3); EQ(cyc("LDX R1,[R0*4+8192]"), 5); EQ(cyc("STX R1,[R0*4+8192]"), 4);
    EQ(cyc("CBEQ R1,R0,son"), 3); EQ(cyc("BTEST R1,R2,R3"), 4); EQ(cyc("CMIN R1,R2,R3,R4"), 3);
    CPU c(CpuConfig::enhanced()); c.loadProgram(assemble("LDI R5,9\nCMIN R5,R0,R6,R4\nHALT").words);
    c.stepInstruction(); const auto a = c.counters().cycles; c.stepInstruction();
    EQ(int(c.counters().cycles - a), 4);          // guncelleme: 5 dongu - ontopcu isabeti
}
TEST("İşlemci", "öngetirme: ardışık isabet, dallanmada boşaltma, tek kapıda çakışma") {
    const std::string s = "LDI R1,1\nLDI R2,2\nSTORE R1,[R0+8192]\nJMP e\nNOP\ne: HALT";
    CPU h = runAsm(s, {true, true, true}), u = runAsm(s, {true, false, true}), n = runAsm(s, {true, true, false});
    EQ(h.counters().prefetchHits, uint64_t(3)); EQ(h.counters().prefetchFlushes, uint64_t(1)); EQ(h.counters().portConflicts, uint64_t(0));
    EQ(u.counters().portConflicts, uint64_t(1)); EQ(u.counters().cycles, h.counters().cycles + 1); EQ(n.counters().cycles, h.counters().cycles + 3);
}

TEST("Assembler", "elle hesaplanmış makine kodları") {
    auto w = [](const std::string& s) { return assemble(s).words[0]; };
    EQ(w("ADD R1, R2, R3"), 0x0848C000u); EQ(w("ADDI R1, R1, 1"), 0x28440001u); EQ(w("LDI R1, -1"), 0x3C43FFFFu); EQ(w("HALT"), 0x04000000u);
    EQ(w("LOAD R1, [R2+16]"), 0x40480010u); EQ(w("x: JMP x"), 0x4FFFFFFFu); EQ(w("CMIN R5, R7, R6, R4"), 0x995D1800u); EQ(w("CMP R1, R2"), 0x48048000u);
}
TEST("Assembler", "kodlama-çözme tutarlılığı (20000 rastgele komut)") {
    std::mt19937 g(5);
    for (int k = 0; k < 20000; ++k) {
        const InstrInfo& f = instructionSet()[g() % instructionSet().size()];
        Instr i; i.op = f.op; const int a = int(g() % 16), b = int(g() % 16), c = int(g() % 16), d = int(g() % 16), im = int(g() % 262144) - 131072;
        switch (f.fmt) {
            case Fmt::N: break; case Fmt::R3: i.rd = a; i.rs1 = b; i.rs2 = c; break; case Fmt::R2: i.rd = a; i.rs1 = b; break;
            case Fmt::C2: i.rs1 = a; i.rs2 = b; break; case Fmt::LI: i.rd = a; i.imm = im; break; case Fmt::CM: i.rd = a; i.rs1 = b; i.rs2 = c; i.rx = d; break;
            case Fmt::J: i.imm = int(g() % 67108864) - 33554432; break; default: i.rd = a; i.rs1 = b; i.imm = im;
        }
        Instr o; std::string e; CHECK(decode(encode(i), o, e)); CHECK(o == i);
        if (f.cw.cond == Cond::NONE) CHECK(assemble(toText(i, "")).words[0] == encode(i));      // metin -> kod tutarliligi
    }
}
TEST("Assembler", "ileri/geri etiketler ve yorumlar") {
    const auto p = assemble("bas: NOP ; yorum\n  BEQ son # baska yorum\n JMP bas\nson:\n HALT");
    Instr i; std::string e; decode(p.words[1], i, e); EQ(i.imm, 1); decode(p.words[2], i, e); EQ(i.imm, -3); EQ(p.labels.at("son"), 3u); EQ(p.lines[0].comment, std::string("yorum"));
}
TEST("Assembler", "hata iletileri satır numarası içerir") {
    CHECK(has(asmError("NOP\nFOO R1"), "satır 2: bilinmeyen komut 'FOO'")); CHECK(has(asmError("ADD R1,R2"), "3 işlenen")); CHECK(has(asmError("ADD R1,R2,R16"), "geçersiz yazmaç"));
    CHECK(has(asmError("LDI R1, 131072"), "aralık dışı")); CHECK(has(asmError("ADDI R1,R1,-131073"), "aralık dışı")); CHECK(has(asmError("JMP yok"), "tanımsız etiket"));
    CHECK(has(asmError("a: NOP\na: NOP"), "iki kez")); CHECK(has(asmError("LDI R1, 12x"), "geçersiz sayı")); CHECK(has(asmError("LOAD R1, R2"), "bellek işleneni"));
    CHECK(has(asmError("LOAD R1,[R2*4]"), "ölçekli")); CHECK(has(asmError("LDX R1,[R2+4]"), "ölçekli")); CHECK(has(asmError("NOP\nson:"), "etiketten sonra"));
}
TEST("Assembler", "programs/ klasöründeki örnekler") {
    CPU a = runAsm(slurp("programs/toplam.pasm"), CpuConfig::base()); CHECK(a.fault().empty()); EQ(int(a.dataMemory().peek(0x2000)), 15);
    CPU a2 = runAsm(slurp("programs/toplam.pasm")); EQ(int(a2.dataMemory().peek(0x2000)), 15);
    CPU b = runAsm(slurp("programs/enkucuk.pasm")); EQ(int(b.dataMemory().peek(16)), 2); EQ(int(b.dataMemory().peek(20)), 3);
    CPU c = runAsm(slurp("programs/bitsay.pasm")); EQ(int(c.dataMemory().peek(0)), 5);
}
TEST("CPU", "alınan dallanma öngetirme tamponunu boşaltır") {
    CPU c(CpuConfig::enhanced()); c.loadProgram(assemble("JMP x\nNOP\nx: HALT").words);
    c.stepInstruction(); EQ(c.pc(), 8u); CHECK(!c.prefetchValid()); EQ(c.counters().prefetchFlushes, uint64_t(1));
    CPU d(CpuConfig::enhanced()); d.loadProgram(assemble("NOP\nHALT").words);
    d.stepInstruction(); CHECK(d.prefetchValid()); EQ(d.prefetchAddr(), 4u);
}
