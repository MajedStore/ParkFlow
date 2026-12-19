#include "ir.h"
#include <stdexcept>

namespace pf {

void IrBuilder::line(const std::string& p, int indent) { lines_.push_back(std::string(size_t(indent) * 2, ' ') + p); }
std::string IrBuilder::nm(Var v) const { return v.reg == 0 ? "0" : names_[v.reg]; }

Var IrBuilder::var(const std::string& name) {
    for (int r = 1; r <= 13; ++r) if (!used_[r]) {
        used_[r] = true; names_[r] = name;
        const std::pair<std::string, int> m{name, r};
        bool seen = false;
        for (const auto& x : regMap_) seen = seen || x == m;
        if (!seen) regMap_.push_back(m);
        return {r};
    }
    throw std::runtime_error("yazmaç kalmadı: " + name);
}
void IrBuilder::release(Var v) { used_[v.reg] = false; }

void IrBuilder::push(IrOp op, const std::string& text) {
    op.line = int(lines_.size()) - 1; op.text = text;
    ops_.push_back(op);
}
void IrBuilder::constant(Var d, int32_t v) { IrOp o(IrKind::CONST); o.d = d.reg; o.imm = v; push(o, nm(d) + " = " + std::to_string(v)); }
void IrBuilder::move(Var d, Var a) { IrOp o(IrKind::MOVE); o.d = d.reg; o.a = a.reg; push(o, nm(d) + " = " + nm(a)); }
void IrBuilder::bin(Op op, Var d, Var a, Var b) {
    IrOp o(IrKind::BIN); o.alu = op; o.d = d.reg; o.a = a.reg; o.b = b.reg;
    push(o, nm(d) + " = " + infoOf(op).name + "(" + nm(a) + ", " + nm(b) + ")");
}
void IrBuilder::bini(Op op, Var d, Var a, int32_t imm) {
    IrOp o(IrKind::BINI); o.alu = op; o.d = d.reg; o.a = a.reg; o.imm = imm;
    push(o, nm(d) + " = " + infoOf(op).name + "(" + nm(a) + ", " + std::to_string(imm) + ")");
}
void IrBuilder::loadSym(Var d, const std::string& s, uint32_t addr) { IrOp o(IrKind::LOADSYM); o.d = d.reg; o.sym = s; o.addr = addr; push(o, nm(d) + " = " + s); }
void IrBuilder::storeSym(Var a, const std::string& s, uint32_t addr) { IrOp o(IrKind::STORESYM); o.a = a.reg; o.sym = s; o.addr = addr; push(o, s + " = " + nm(a)); }
void IrBuilder::loadArr(Var d, const std::string& s, uint32_t base, Var i) { IrOp o(IrKind::LOADARR); o.d = d.reg; o.a = i.reg; o.sym = s; o.addr = base; push(o, nm(d) + " = " + s + "[" + nm(i) + "]"); }
void IrBuilder::storeArr(const std::string& s, uint32_t base, Var i, Var v) { IrOp o(IrKind::STOREARR); o.a = i.reg; o.b = v.reg; o.sym = s; o.addr = base; push(o, s + "[" + nm(i) + "] = " + nm(v)); }
void IrBuilder::label(const std::string& n) { IrOp o(IrKind::LABEL); o.sym = n; push(o, n + ":"); }
void IrBuilder::jump(const std::string& l) { IrOp o(IrKind::JUMP); o.sym = l; push(o, "goto " + l); }
void IrBuilder::branch(Cond c, Var a, Var b, const std::string& l) {
    IrOp o(IrKind::BRANCH); o.cond = c; o.a = a.reg; o.b = b.reg; o.sym = l;
    const char* s = c == Cond::EQ ? " == " : c == Cond::NE ? " != " : c == Cond::LT ? " < " : " >= ";
    push(o, "if " + nm(a) + s + nm(b) + " goto " + l);
}
void IrBuilder::minUpdate(Var best, Var cand, Var tag, Var ct) {
    IrOp o(IrKind::MINUPDATE); o.d = best.reg; o.a = cand.reg; o.c = tag.reg; o.b = ct.reg;
    push(o, "if " + nm(cand) + " < " + nm(best) + " then {" + nm(best) + ", " + nm(tag) + "} = {" + nm(cand) + ", " + nm(ct) + "}");
}
void IrBuilder::bitTest(Var d, Var w, Var i) { IrOp o(IrKind::BITTEST); o.d = d.reg; o.a = w.reg; o.b = i.reg; push(o, nm(d) + " = bit(" + nm(w) + ", " + nm(i) + " mod 32)"); }
void IrBuilder::halt() { push(IrOp(IrKind::HALT), "halt"); }

// ---------------------------------------------------------------- indirgeme
std::vector<AsmInstr> lowerToBase(const IrBuilder& ir) {
    constexpr int T = 14;                               // dizi adresi icin gecici yazmac
    std::vector<AsmInstr> out;
    std::vector<std::string> pending;
    int uid = 0, skip = 0;
    for (size_t k = 0; k < ir.ops().size(); ++k) {
        const IrOp& o = ir.ops()[k];
        auto emit = [&](Op op, int rd, int rs1, int rs2, int32_t imm, const std::string& target = "") {
            AsmInstr a; a.in.op = op; a.in.rd = rd; a.in.rs1 = rs1; a.in.rs2 = rs2; a.in.imm = imm;
            a.target = target; a.ir = int(k); a.line = o.line; a.uid = uid++;
            a.labels.swap(pending);
            out.push_back(a);
        };
        switch (o.kind) {
            case IrKind::CONST: emit(Op::LDI, o.d, 0, 0, o.imm); break;
            case IrKind::MOVE: emit(Op::MOV, o.d, o.a, 0, 0); break;
            case IrKind::BIN: emit(o.alu, o.d, o.a, o.b, 0); break;
            case IrKind::BINI: emit(o.alu, o.d, o.a, 0, o.imm); break;
            case IrKind::LOADSYM: emit(Op::LOAD, o.d, 0, 0, int32_t(o.addr)); break;
            case IrKind::STORESYM: emit(Op::STORE, o.a, 0, 0, int32_t(o.addr)); break;
            case IrKind::LOADARR:                       // adres = i*4 + taban
                emit(Op::SHLI, T, o.a, 0, 2);
                emit(Op::LOAD, o.d, T, 0, int32_t(o.addr)); break;
            case IrKind::STOREARR:
                emit(Op::SHLI, T, o.a, 0, 2);
                emit(Op::STORE, o.b, T, 0, int32_t(o.addr)); break;
            case IrKind::LABEL: pending.push_back(o.sym); break;
            case IrKind::JUMP: emit(Op::JMP, 0, 0, 0, 0, o.sym); break;
            case IrKind::BRANCH: {
                const Op b = o.cond == Cond::EQ ? Op::BEQ : o.cond == Cond::NE ? Op::BNE : o.cond == Cond::LT ? Op::BLT : Op::BGE;
                emit(Op::CMP, 0, o.a, o.b, 0);
                emit(b, 0, 0, 0, 0, o.sym); break;
            }
            case IrKind::MINUPDATE: {
                const std::string l = "min" + std::to_string(skip++);
                emit(Op::CMP, 0, o.a, o.d, 0);
                emit(Op::BGE, 0, 0, 0, 0, l);
                emit(Op::MOV, o.d, o.a, 0, 0);
                emit(Op::MOV, o.c, o.b, 0, 0);
                pending.push_back(l); break;
            }
            case IrKind::BITTEST:
                emit(Op::SHR, o.d, o.a, o.b, 0);
                emit(Op::ANDI, o.d, o.d, 0, 1); break;
            case IrKind::HALT: emit(Op::HALT, 0, 0, 0, 0); break;
        }
    }
    return out;
}

std::string asmText(const std::vector<AsmInstr>& code, const std::vector<std::string>* lines) {
    std::string s; int last = -1;
    for (const AsmInstr& a : code) {
        for (const std::string& l : a.labels) s += l + ":\n";
        s += "    " + toText(a.in, a.target);
        if (lines && a.line != last && a.line >= 0) {
            const std::string& t = (*lines)[size_t(a.line)];
            s += "    ; " + t.substr(t.find_first_not_of(' '));
        }
        last = a.line;
        s += "\n";
    }
    return s;
}
}  // namespace pf
