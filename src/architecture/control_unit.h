// Kontrol birimi: kontrol kelimesi + asama -> o anda etkin sinyaller ve sonraki asama.
#pragma once
#include "components.h"
#include "isa.h"

namespace pf {

enum class Stage : uint8_t { FETCH, DECODE, OPREAD, EXEC, MEM, WB, WB2, PCUPD };
const char* stageName(Stage s);

// Tek bir mikro islem sirasinda etkin olan kontrol sinyalleri. CPU::microStep
// her donanim hareketini yalnizca bu sinyallere bakarak yapar.
struct Signals {
    bool irWrite = false, pcWrite = false, pcSrcTarget = false;
    bool regRead = false, regWrite = false;
    bool aluEnable = false, aluSrcAScaled = false, aluSrcBImm = false;
    bool aluSrcAUsed = false, aluSrcBUsed = false;   // ALU girisi bu komutta gercekten bir kaynaktan besleniyor mu (LDI: A kullanilmaz)
    AluOp aluOp = AluOp::ADD;
    bool flagWrite = false;
    bool memRead = false, memWrite = false;
    bool branch = false, jump = false;
    WbSel wbSel = WbSel::ALU;
};

class ControlUnit {
public:
    // take: EXEC'te hesaplanan kosul (dallanma alindi / CMIN guncellemesi gerekli)
    static Signals signals(Stage s, const ControlWord& cw, bool take);
    static Stage next(Stage s, const ControlWord& cw, bool take);
    // Asama yeni bir saat dongusu baslatir mi? (Ayni dongude gerceklesenler 0)
    static int cycles(Stage s);
    static bool evalCond(Cond c, const Flags& f);
};
// Ontopcu (prefetch) olmadan komutun harcadigi dongu sayisi.
int baseCycles(Op op, bool condTaken);
}  // namespace pf
