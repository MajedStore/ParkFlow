#include "assembler.h"
#include <cctype>

namespace pf {
namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string upper(std::string s) { for (char& c : s) c = char(std::toupper((unsigned char)c)); return s; }
bool isIdent(const std::string& s) {
    if (s.empty() || std::isdigit((unsigned char)s[0])) return false;
    for (char c : s) if (!(std::isalnum((unsigned char)c) || c == '_' || c == '.')) return false;
    return true;
}

struct Pending { const InstrInfo* info; std::vector<std::string> ops; int line; };

int parseReg(const std::string& t, int line) {
    if (t.size() >= 2 && t.size() <= 3 && (t[0] == 'R' || t[0] == 'r')) {
        int n = 0; bool ok = true;
        for (size_t i = 1; i < t.size(); ++i) { ok = ok && std::isdigit((unsigned char)t[i]); n = n * 10 + (t[i] - '0'); }
        if (ok && n <= 15) return n;
    }
    throw AsmError(line, "geçersiz yazmaç '" + t + "' (R0-R15 bekleniyordu)");
}
int32_t parseImm(const std::string& t, int line) {
    try {
        size_t used = 0;
        long long v = std::stoll(t, &used, 0);
        if (used != t.size() || v > INT32_MAX || v < INT32_MIN) throw std::invalid_argument("");
        return int32_t(v);
    } catch (const std::exception&) { throw AsmError(line, "geçersiz sayı '" + t + "'"); }
}
// "[R2+16]" ya da "[R2*4+16]"
void parseMem(const std::string& t, bool scaled, Instr& i, int line) {
    if (t.size() < 4 || t.front() != '[' || t.back() != ']') throw AsmError(line, "bellek işleneni [Rn+sabit] biçiminde olmalı: '" + t + "'");
    std::string in;
    for (char c : t.substr(1, t.size() - 2)) if (!std::isspace((unsigned char)c)) in += c;
    size_t p = in.find_first_of("+-*");
    i.rs1 = parseReg(in.substr(0, p), line);
    const bool hasScale = p != std::string::npos && in.compare(p, 2, "*4") == 0;
    if (hasScale != scaled) throw AsmError(line, scaled ? "ölçekli adres [Rn*4+sabit] bekleniyordu" : "bu komut ölçekli adres kabul etmez");
    if (hasScale) p = p + 2 < in.size() ? p + 2 : std::string::npos;
    if (p != std::string::npos) {
        if (in[p] != '+' && in[p] != '-') throw AsmError(line, "bellek işleneni çözülemedi: '" + t + "'");
        i.imm = parseImm(in[p] == '+' ? in.substr(p + 1) : in.substr(p), line);
    }
}
}  // namespace

AssembledProgram assemble(const std::string& src) {
    AssembledProgram out;
    std::vector<Pending> pend;
    std::vector<std::string> open;       // bir sonraki komutu bekleyen etiketler
    int lineNo = 0;

    // 1. gecis: satirlari ayir, etiket adreslerini topla
    for (size_t pos = 0; pos <= src.size();) {
        const size_t nl = src.find('\n', pos);
        std::string raw = src.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? src.size() + 1 : nl + 1;
        ++lineNo;
        std::string comment;
        if (size_t c = raw.find_first_of(";#"); c != std::string::npos) { comment = trim(raw.substr(c + 1)); raw = raw.substr(0, c); }
        std::string line = trim(raw);
        for (size_t colon; (colon = line.find(':')) != std::string::npos;) {
            const std::string lab = trim(line.substr(0, colon));
            if (!isIdent(lab)) throw AsmError(lineNo, "geçersiz etiket '" + lab + "'");
            if (!out.labels.emplace(lab, uint32_t(pend.size())).second) throw AsmError(lineNo, "etiket iki kez tanımlandı: '" + lab + "'");
            open.push_back(lab);
            line = trim(line.substr(colon + 1));
        }
        if (line.empty()) continue;
        const size_t sp = line.find_first_of(" \t");
        const std::string mn = upper(line.substr(0, sp));
        const InstrInfo* info = findByName(mn);
        if (!info) throw AsmError(lineNo, "bilinmeyen komut '" + mn + "'");
        Pending p{info, {}, lineNo};
        if (sp != std::string::npos) {
            const std::string rest = trim(line.substr(sp));
            for (size_t a = 0; a <= rest.size();) {
                const size_t c = rest.find(',', a);
                p.ops.push_back(trim(rest.substr(a, c == std::string::npos ? std::string::npos : c - a)));
                a = c == std::string::npos ? rest.size() + 1 : c + 1;
            }
        }
        pend.push_back(p);
        out.lines.push_back({line, comment, open, lineNo});
        open.clear();
    }
    if (!open.empty()) throw AsmError(lineNo, "etiketten sonra komut yok: '" + open.front() + "'");

    // 2. gecis: islenenleri coz ve kodla
    for (size_t k = 0; k < pend.size(); ++k) {
        const Pending& p = pend[k];
        Instr i; i.op = p.info->op;
        auto need = [&](size_t n) {
            if (p.ops.size() != n) throw AsmError(p.line, std::string(p.info->name) + " " + std::to_string(n) + " işlenen ister, " + std::to_string(p.ops.size()) + " verildi");
        };
        auto reg = [&](size_t n) { return parseReg(p.ops[n], p.line); };
        auto imm = [&](size_t n) { return parseImm(p.ops[n], p.line); };
        auto target = [&](const std::string& t) {
            auto it = out.labels.find(t);
            if (it == out.labels.end()) throw AsmError(p.line, "tanımsız etiket '" + t + "'");
            return int32_t(it->second) - int32_t(k) - 1;
        };
        switch (p.info->fmt) {
            case Fmt::N: need(0); break;
            case Fmt::R3: need(3); i.rd = reg(0); i.rs1 = reg(1); i.rs2 = reg(2); break;
            case Fmt::R2: need(2); i.rd = reg(0); i.rs1 = reg(1); break;
            case Fmt::C2: need(2); i.rs1 = reg(0); i.rs2 = reg(1); break;
            case Fmt::I: need(3); i.rd = reg(0); i.rs1 = reg(1); i.imm = imm(2); break;
            case Fmt::LI: need(2); i.rd = reg(0); i.imm = imm(1); break;
            case Fmt::M: need(2); i.rd = reg(0); parseMem(p.ops[1], false, i, p.line); break;
            case Fmt::MX: need(2); i.rd = reg(0); parseMem(p.ops[1], true, i, p.line); break;
            case Fmt::J: need(1); i.imm = target(p.ops[0]); break;
            case Fmt::CB: need(3); i.rd = reg(0); i.rs1 = reg(1); i.imm = target(p.ops[2]); break;
            case Fmt::CM: need(4); i.rd = reg(0); i.rs1 = reg(1); i.rx = reg(2); i.rs2 = reg(3); break;
        }
        try { out.words.push_back(encode(i)); }
        catch (const std::runtime_error& e) { throw AsmError(p.line, e.what()); }
    }
    return out;
}
}  // namespace pf
