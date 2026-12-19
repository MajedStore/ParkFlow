#include "instruction_engine.h"
#include <map>
#include <stdexcept>
#include "architecture/control_unit.h"

namespace pf {
namespace {
bool isBranch(Op o) { return infoOf(o).cw.cond != Cond::NONE; }
bool isFlagBranch(Op o) { return o >= Op::BEQ && o <= Op::BGE; }
bool isFused(Op o) { return o >= Op::CBEQ && o <= Op::CBGE; }
Op fusedOf(Op b) { return b == Op::BEQ ? Op::CBEQ : b == Op::BNE ? Op::CBNE : b == Op::BLT ? Op::CBLT : Op::CBGE; }
Op inverse(Op b) { return b == Op::CBEQ ? Op::CBNE : b == Op::CBNE ? Op::CBEQ : b == Op::CBLT ? Op::CBGE : Op::CBLT; }

std::map<std::string, size_t> labelIndex(const std::vector<AsmInstr>& c) {
    std::map<std::string, size_t> m;
    for (size_t i = 0; i < c.size(); ++i) for (const auto& l : c[i].labels) m[l] = i;
    return m;
}
// Isaretli komutlari siler; etiketlerini sonraki komuta tasir.
void compact(std::vector<AsmInstr>& c, const std::vector<bool>& dead) {
    std::vector<AsmInstr> out; std::vector<std::string> carry;
    for (size_t i = 0; i < c.size(); ++i) {
        if (dead[i]) { carry.insert(carry.end(), c[i].labels.begin(), c[i].labels.end()); continue; }
        AsmInstr a = c[i];
        a.labels.insert(a.labels.begin(), carry.begin(), carry.end()); carry.clear();
        out.push_back(a);
    }
    if (!carry.empty()) throw std::runtime_error("komut motoru: sahipsiz etiket");
    c.swap(out);
}
}  // namespace

const std::vector<PassInfo>& passTable() {
    static const std::vector<PassInfo> T = {
        {PASS_CMIN, "Koşullu seçim (CMIN)", "CMP+BGE+MOV+MOV dizisi \"daha küçükse değeri ve etiketini güncelle\" kalıbıdır; tek CMIN komutu dallanmayı tamamen kaldırır.",
         "Atlama hedefi dizinin hemen sonrasıdır, araya giren etiket yoktur, bayraklar sonrasında canlı değildir, aday etiketi en iyi yazmacıyla çakışmaz."},
        {PASS_INDEX, "Ölçekli indeks (LDX/STX)", "dizi[i] erişimindeki ×4 çarpımı adres üretecindeki sabit kaydırıcıyla yapılır; ayrı SHLI gerekmez.",
         "SHLI ile erişim ardışıktır, geçici adres yazmacı erişimden sonra canlı değildir, saklanan değer geçici yazmaç değildir."},
        {PASS_BTEST, "Bit testi (BTEST)", "Paketli doluluk kelimesinden bit okuma SHR+ANDI yerine tek komutla yapılır.",
         "ANDI maskesi 1'dir; ara sonuç başka yerde kullanılmaz."},
        {PASS_FUSE, "Kaynaşık dallanma (CBxx)", "CMP ile koşullu dallanma tek komutta birleşir; durum yazmacına yazıp geri okumak gerekmez.",
         "İki komut ardışıktır, dallanmaya dışarıdan giriş yoktur, bayraklar iki çıkışta da canlı değildir."},
        {PASS_REDUNDANT, "Gereksiz yazmaç işlemi", "Aynı temel blokta aynı yazmaçta zaten bulunan değer yeniden hesaplanıyor ya da yazmaç kendisine kopyalanıyor.",
         "Kaynak ve hedef yazmaçlar ilk hesaptan beri değişmemiştir."},
        {PASS_DEAD, "Ölü komut silme", "Üretilen değer hiçbir yolda okunmuyor.",
         "Komutun bellek/dallanma yan etkisi yoktur ve hedefi (veya bayraklar) canlı değildir."},
        {PASS_LOOP, "Döngü ters çevirme", "Döngü sonundaki JMP + baştaki koşul yerine koşul döngü sonunda sınanır; yineleme başına bir dallanma azalır.",
         "Atlanan komut aynı yazmaçlarla yapılan kaynaşık karşılaştırmadır; koşulun tersi ve çıkış hedefi birebir korunur."},
    };
    return T;
}

uint32_t usesOf(const Instr& i) {
    const ControlWord& w = infoOf(i.op).cw;
    auto bit = [](int r) { return r ? 1u << r : 0u; };
    uint32_t m = 0;
    if (w.portA == PortA::RS1) m |= bit(i.rs1);
    if (w.portA == PortA::RD) m |= bit(i.rd);
    if (w.portB == PortB::RS2) m |= bit(i.rs2);
    if (w.portB == PortB::RD) m |= bit(i.rd);
    if (w.portB == PortB::RS1) m |= bit(i.rs1);
    if (w.condMin) m |= bit(i.rs2) | bit(i.rx);     // kosul saglanmazsa rx eski degerini korur
    if (isFlagBranch(i.op)) m |= FLAG_BIT;
    return m;
}
uint32_t defsOf(const Instr& i) {
    const ControlWord& w = infoOf(i.op).cw;
    uint32_t m = w.regWrite && i.rd ? 1u << i.rd : 0u;
    if (w.condMin && i.rx) m |= 1u << i.rx;
    if (w.flagWrite) m |= FLAG_BIT;
    return m;
}

std::vector<uint32_t> liveOut(const std::vector<AsmInstr>& c) {
    const auto lab = labelIndex(c);
    std::vector<uint32_t> in(c.size(), 0), out(c.size(), 0);
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = c.size(); k-- > 0;) {
            uint32_t o = 0;
            const Op op = c[k].in.op;
            if (op != Op::HALT) {
                if (op != Op::JMP && k + 1 < c.size()) o |= in[k + 1];
                if (isBranch(op)) o |= in[lab.at(c[k].target)];
            }
            const uint32_t i = usesOf(c[k].in) | (o & ~defsOf(c[k].in));
            if (o != out[k] || i != in[k]) { out[k] = o; in[k] = i; changed = true; }
        }
    }
    return out;
}

void InstructionEngine::record(unsigned pass, const std::vector<AsmInstr>& before, const std::vector<AsmInstr>& after) {
    Transform t; t.pass = pass;
    t.line = before.empty() ? -1 : before.front().line;
    // Iki taraf da ayni yol icin hesaplanir: ara dallanma alinmaz, yani CMIN guncelleme yapar (5 dongu).
    for (const auto& a : before) { t.before.push_back(toText(a.in, a.target)); t.cyclesBefore += baseCycles(a.in.op, false); }
    for (const auto& a : after) { t.after.push_back(toText(a.in, a.target)); t.cyclesAfter += baseCycles(a.in.op, a.in.op == Op::CMIN); }
    t.uid = after.empty() ? -1 : after.front().uid;
    t.staticDelta = int(after.size()) - int(before.size());
    log_.push_back(t);
}

void InstructionEngine::fusePatterns(std::vector<AsmInstr>& c, unsigned pass) {
    const auto live = liveOut(c);
    const auto lab = labelIndex(c);
    std::vector<bool> dead(c.size(), false);
    auto plain = [&](size_t k) { return k < c.size() && c[k].labels.empty(); };
    auto fuse = [&](size_t k, size_t n, const Instr& in, const std::string& target) {
        std::vector<AsmInstr> before(c.begin() + long(k), c.begin() + long(k + n));
        c[k].in = in; c[k].target = target;
        for (size_t j = k + 1; j < k + n; ++j) dead[j] = true;
        record(pass, before, {c[k]});
    };
    for (size_t k = 0; k + 1 < c.size(); ++k) {
        if (dead[k] || !plain(k + 1)) continue;
        const Instr a = c[k].in, b = c[k + 1].in;
        Instr n;
        if (pass == PASS_CMIN && a.op == Op::CMP && b.op == Op::BGE && plain(k + 2) && plain(k + 3) && k + 4 < c.size()) {
            const Instr m1 = c[k + 2].in, m2 = c[k + 3].in;
            const int best = a.rs2, cand = a.rs1;
            if (m1.op == Op::MOV && m2.op == Op::MOV && best != 0 && m1.rd == best && m1.rs1 == cand && m2.rd != best && m2.rd != 0 &&
                m2.rs1 != best && lab.at(c[k + 1].target) == k + 4 && !(live[k + 3] & FLAG_BIT) && !(live[k + 1] & FLAG_BIT)) {
                n.op = Op::CMIN; n.rd = best; n.rs1 = cand; n.rx = m2.rd; n.rs2 = m2.rs1;
                fuse(k, 4, n, "");
            }
        } else if (pass == PASS_INDEX && a.op == Op::SHLI && a.imm == 2 && a.rd != 0 && b.rs1 == a.rd) {
            const bool tempDead = !(live[k + 1] & (1u << a.rd));
            if (b.op == Op::LOAD && (b.rd == a.rd || tempDead)) { n = b; n.op = Op::LDX; n.rs1 = a.rs1; fuse(k, 2, n, ""); }
            else if (b.op == Op::STORE && b.rd != a.rd && tempDead) { n = b; n.op = Op::STX; n.rs1 = a.rs1; fuse(k, 2, n, ""); }
        } else if (pass == PASS_BTEST && a.op == Op::SHR && b.op == Op::ANDI && b.imm == 1 && a.rd != 0 && b.rs1 == a.rd &&
                   (b.rd == a.rd || !(live[k + 1] & (1u << a.rd)))) {
            n.op = Op::BTEST; n.rd = b.rd; n.rs1 = a.rs1; n.rs2 = a.rs2; fuse(k, 2, n, "");
        } else if (pass == PASS_FUSE && a.op == Op::CMP && isFlagBranch(b.op) && !(live[k + 1] & FLAG_BIT)) {
            n.op = fusedOf(b.op); n.rd = a.rs1; n.rs1 = a.rs2; fuse(k, 2, n, c[k + 1].target);
        }
    }
    compact(c, dead);
}

// Temel blok icinde "kullanilabilir ifade" analizi.
void InstructionEngine::removeRedundant(std::vector<AsmInstr>& c) {
    struct Avail { Instr in; };
    std::vector<Avail> av;
    std::vector<bool> dead(c.size(), false);
    for (size_t k = 0; k < c.size(); ++k) {
        if (!c[k].labels.empty()) av.clear();
        const Instr& i = c[k].in;
        const ControlWord& w = infoOf(i.op).cw;
        const bool pureAlu = w.regWrite && !w.memRead && !w.condMin;
        const bool selfCopy = (i.op == Op::MOV && i.rd == i.rs1) || (i.op == Op::ADDI && i.rd == i.rs1 && i.imm == 0);
        bool same = false;
        if (pureAlu) for (const auto& a : av) same = same || a.in == i;
        if (selfCopy || same) { dead[k] = true; record(PASS_REDUNDANT, {c[k]}, {}); continue; }
        const uint32_t d = defsOf(i);
        for (size_t j = av.size(); j-- > 0;)
            if ((usesOf(av[j].in) | defsOf(av[j].in)) & d) av.erase(av.begin() + long(j));
        if (pureAlu && i.rd && !(usesOf(i) & d)) av.push_back({i});
        if (isBranch(i.op)) av.clear();
    }
    compact(c, dead);
}

bool InstructionEngine::removeDead(std::vector<AsmInstr>& c) {
    const auto live = liveOut(c);
    std::vector<bool> dead(c.size(), false); bool any = false;
    for (size_t k = 0; k < c.size(); ++k) {
        const ControlWord& w = infoOf(c[k].in.op).cw;
        const bool sideEffect = w.memRead || w.memWrite || w.halt || w.cond != Cond::NONE || w.condMin;
        if (!sideEffect && !(defsOf(c[k].in) & live[k])) { dead[k] = any = true; record(PASS_DEAD, {c[k]}, {}); }
    }
    if (any) compact(c, dead);
    return any;
}

// "JMP T ... T: CBxx a,b,E"  ->  "CB!xx a,b,T+1 ; (JMP E)"
void InstructionEngine::invertLoops(std::vector<AsmInstr>& c) {
    for (size_t j = 0; j < c.size(); ++j) {
        if (c[j].in.op != Op::JMP) continue;
        auto lab = labelIndex(c);
        const size_t h = lab.at(c[j].target);
        if (h >= j || !isFused(c[h].in.op)) continue;          // yalniz geri atlayan dongu kenarlari
        const std::vector<AsmInstr> before = {c[j], c[h]};
        const std::string exit = c[h].target, body = c[j].target + "_govde";
        if (!lab.count(body)) c[h + 1].labels.push_back(body);
        AsmInstr n = c[j];
        n.in = c[h].in; n.in.op = inverse(c[h].in.op); n.target = body;
        c[j] = n;
        std::vector<AsmInstr> after = {n};
        if (lab.at(exit) != j + 1) {
            AsmInstr x = before[0]; x.labels.clear(); x.target = exit; x.uid = 100000 + before[0].uid;
            c.insert(c.begin() + long(j + 1), x);
            after.push_back(x);
        }
        record(PASS_LOOP, before, after);
        log_.back().staticDelta = int(after.size()) - 1;       // bastaki kosul yerinde kalir
    }
}

std::vector<AsmInstr> InstructionEngine::run(const std::vector<AsmInstr>& code) {
    log_.clear();
    std::vector<AsmInstr> c = code;
    if (passes_ & PASS_CMIN) fusePatterns(c, PASS_CMIN);
    if (passes_ & PASS_INDEX) fusePatterns(c, PASS_INDEX);
    if (passes_ & PASS_BTEST) fusePatterns(c, PASS_BTEST);
    if (passes_ & PASS_FUSE) fusePatterns(c, PASS_FUSE);
    if (passes_ & PASS_REDUNDANT) removeRedundant(c);
    if (passes_ & PASS_DEAD) while (removeDead(c)) {}
    if (passes_ & PASS_LOOP) invertLoops(c);
    return c;
}
}  // namespace pf
