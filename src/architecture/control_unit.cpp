#include "control_unit.h"

namespace pf {

const char* stageName(Stage s) {
    static const char* n[] = {"FETCH", "DECODE", "OPREAD", "EXEC", "MEM", "WB", "WB2", "PCUPD"};
    return n[static_cast<int>(s)];
}

Signals ControlUnit::signals(Stage s, const ControlWord& cw, bool take) {
    Signals g;
    switch (s) {
        case Stage::FETCH: g.irWrite = true; break;
        case Stage::DECODE: break;
        case Stage::OPREAD: g.regRead = true; break;
        case Stage::EXEC:
            g.aluEnable = cw.usesAlu;
            g.aluSrcAScaled = cw.scaleA;
            g.aluSrcBImm = cw.immB;
            g.aluSrcAUsed = cw.usesAlu && cw.portA != PortA::NONE;
            g.aluSrcBUsed = cw.usesAlu && (cw.portB != PortB::NONE || cw.immB);
            g.aluOp = cw.aluOp;
            g.flagWrite = cw.flagWrite;
            g.jump = cw.cond == Cond::ALWAYS;
            g.branch = cw.cond != Cond::NONE && !g.jump;
            break;
        case Stage::MEM: g.memRead = cw.memRead; g.memWrite = cw.memWrite; break;
        case Stage::WB:
            g.regWrite = cw.regWrite; g.wbSel = cw.wbSel;
            g.regRead = cw.condMin;          // CMIN: bosalan okuma kapisindan rs2 okunur
            break;
        case Stage::WB2: g.regWrite = true; g.wbSel = WbSel::REGC; break;
        case Stage::PCUPD:
            g.pcWrite = !cw.halt;
            g.pcSrcTarget = cw.cond != Cond::NONE && take;
            break;
    }
    return g;
}

Stage ControlUnit::next(Stage s, const ControlWord& cw, bool take) {
    switch (s) {
        case Stage::FETCH: return Stage::DECODE;
        case Stage::DECODE:
            if (cw.portA != PortA::NONE || cw.portB != PortB::NONE) return Stage::OPREAD;
            [[fallthrough]];
        case Stage::OPREAD:
            return (cw.usesAlu || cw.cond != Cond::NONE) ? Stage::EXEC : Stage::PCUPD;
        case Stage::EXEC:
            if (cw.memRead || cw.memWrite) return Stage::MEM;
            if (cw.condMin) return take ? Stage::WB : Stage::PCUPD;
            return cw.regWrite ? Stage::WB : Stage::PCUPD;
        case Stage::MEM: return cw.regWrite ? Stage::WB : Stage::PCUPD;
        case Stage::WB: return cw.condMin ? Stage::WB2 : Stage::PCUPD;
        case Stage::WB2: return Stage::PCUPD;
        case Stage::PCUPD: return Stage::FETCH;
    }
    return Stage::FETCH;
}

// DECODE ile OPREAD ayni donguyu, PCUPD ise komutun son dongusunu paylasir.
int ControlUnit::cycles(Stage s) { return (s == Stage::OPREAD || s == Stage::PCUPD) ? 0 : 1; }

bool ControlUnit::evalCond(Cond c, const Flags& f) {
    switch (c) {
        case Cond::ALWAYS: return true;
        case Cond::EQ: return f.Z;
        case Cond::NE: return !f.Z;
        case Cond::LT: return f.N != f.V;
        case Cond::GE: return f.N == f.V;
        default: return false;
    }
}

int baseCycles(Op op, bool take) {
    const ControlWord& cw = infoOf(op).cw;
    int total = 0;
    Stage s = Stage::FETCH;
    do { total += ControlUnit::cycles(s); s = ControlUnit::next(s, cw, take); } while (s != Stage::FETCH);
    return total;
}
}  // namespace pf
