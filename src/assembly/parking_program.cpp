#include "parking_program.h"

namespace pf {
namespace {
const Var ZERO{0};

struct Ctx {
    IrBuilder b;
    const DataImage& img;
    explicit Ctx(const DataImage& i) : img(i) {}
    uint32_t at(const std::string& s) const { return img.sym(s).addr; }
    void get(Var d, const std::string& arr, Var i) { b.loadArr(d, arr, at(arr), i); }
    void set(const std::string& arr, Var i, Var v) { b.storeArr(arr, at(arr), i, v); }
};

// dist[], vis[] ilklenir; kaynak dugum kurulur.
void emitInit(Ctx& c, Var n, Var inf, Var one) {
    IrBuilder& b = c.b;
    b.line("n = PARAM.düğümSayısı; INF = 131071");
    b.loadSym(n, "PARAM.n", c.at("PARAM") + P_NODES);
    b.constant(inf, INF_DIST); b.constant(one, 1);
    Var i = b.var("i");
    b.line("for i in 0..n-1:"); b.constant(i, 0);
    b.label("ilkle"); b.branch(Cond::GE, i, n, "ilkle_son");
    b.line("dist[i] = INF; vis[i] = 0", 1);
    c.set("dist", i, inf); c.set("vis", i, ZERO);
    b.line("i = i + 1", 1); b.bini(Op::ADDI, i, i, 1); b.jump("ilkle");
    b.label("ilkle_son");
    b.line("dist[kaynak] = 0; prev[kaynak] = -1");
    b.loadSym(i, "PARAM.kaynak", c.at("PARAM") + P_SOURCE);
    c.set("dist", i, ZERO);
    Var m = b.var("eksi1"); b.constant(m, -1); c.set("prev", i, m);
    b.release(m); b.release(i);
}

// En kucuk gecici mesafeli, kesinlesmemis dugumu bulur: du = dist[u].
void emitScan(Ctx& c, Var n, Var inf, Var du, Var u, int unroll) {
    IrBuilder& b = c.b;
    Var i = b.var("i"), t = b.var("t");
    b.line("du = INF; u = en küçük dist[i] (vis[i]=0)", 1);
    b.move(du, inf); b.constant(i, 0);
    b.label("tara"); b.branch(Cond::GE, i, n, "tara_son");
    for (int k = 0; k < unroll; ++k) {
        const std::string skip = "gec" + std::to_string(k);
        b.line("if vis[i] = 0 and dist[i] < du: du = dist[i]; u = i", 2);
        c.get(t, "vis", i); b.branch(Cond::NE, t, ZERO, skip);
        c.get(t, "dist", i); b.minUpdate(du, t, u, i);
        b.label(skip);
        b.line("i = i + 1", 2); b.bini(Op::ADDI, i, i, 1);
    }
    b.jump("tara"); b.label("tara_son");
    b.release(t); b.release(i);
}

// u dugumunden cikan kenarlarla komsu mesafelerini gevsetir.
void emitRelax(Ctx& c, Var du, Var u, Var one, bool packed) {
    IrBuilder& b = c.b;
    Var e = b.var("e"), end = b.var("eSon"), v = b.var("v"), w = b.var("w"), t = b.var("dv");
    b.line("for e in adjStart[u] .. adjStart[u+1]-1:", 1);
    c.get(e, "adjStart", u);
    b.bin(Op::ADD, t, u, one); c.get(end, "adjStart", t);
    b.label("kenar"); b.branch(Cond::GE, e, end, "ana");
    if (packed) {
        b.line("w = edge[e] >> 16; if w = 0 (kapalı) atla; v = edge[e] & 0xFFFF", 2);
        c.get(v, "edge", e);
        b.bini(Op::SHRI, w, v, 16); b.branch(Cond::EQ, w, ZERO, "kenar_ileri");
        b.bini(Op::ANDI, v, v, 0xFFFF);
    } else {
        b.line("if edgeBlk[e] ≠ 0 atla; v = edgeTo[e]; w = edgeW[e]", 2);
        c.get(t, "edgeBlk", e); b.branch(Cond::NE, t, ZERO, "kenar_ileri");
        c.get(v, "edgeTo", e); c.get(w, "edgeW", e);
    }
    b.line("if du + w < dist[v]: dist[v] = du + w; prev[v] = u", 2);
    b.bin(Op::ADD, w, du, w);
    c.get(t, "dist", v); b.branch(Cond::GE, w, t, "kenar_ileri");
    c.set("dist", v, w); c.set("prev", v, u);
    b.label("kenar_ileri");
    b.line("e = e + 1", 2); b.bini(Op::ADDI, e, e, 1); b.jump("kenar");
    b.release(e); b.release(end); b.release(v); b.release(w); b.release(t);
}

// Sonucu yazar ve prev[] zincirini izleyerek rotayi bellege kaydeder.
void emitOutput(Ctx& c, Var target, Var dist, Var node, Var settled) {
    IrBuilder& b = c.b;
    const uint32_t out = c.at("OUT");
    b.line("OUT.yer = yer; OUT.mesafe = mesafe");
    b.storeSym(target, "OUT.yer", out + O_TARGET); b.storeSym(dist, "OUT.mesafe", out + O_DIST);
    b.storeSym(settled, "OUT.kesinlesen", out + O_SETTLED);
    Var k = b.var("k");
    b.line("k = 0; do: path[k++] = düğüm; düğüm = prev[düğüm] while düğüm ≥ 0"); b.constant(k, 0);
    b.label("rota"); c.set("path", k, node); b.bini(Op::ADDI, k, k, 1);
    c.get(node, "prev", node); b.branch(Cond::GE, node, ZERO, "rota");
    b.line("OUT.rotaUzunluğu = k; HALT"); b.storeSym(k, "OUT.len", out + O_LEN);
    b.halt();
    b.release(k);
}
void emitNone(Ctx& c, Var tmp, Var settled) {
    IrBuilder& b = c.b;
    const uint32_t out = c.at("OUT");
    b.label("yok"); b.line("uygun yer yok: OUT.yer = -1; HALT");
    b.constant(tmp, -1); b.storeSym(tmp, "OUT.yer", out + O_TARGET); b.storeSym(tmp, "OUT.mesafe", out + O_DIST);
    b.storeSym(ZERO, "OUT.len", out + O_LEN); b.storeSym(settled, "OUT.kesinlesen", out + O_SETTLED);
    b.halt();
}
}  // namespace

IrBuilder buildConventionalProgram(const DataImage& img) {
    Ctx c(img); IrBuilder& b = c.b;
    Var n = b.var("n"), inf = b.var("INF"), one = b.var("bir"), du = b.var("du"), u = b.var("u"), settled = b.var("kesin");
    emitInit(c, n, inf, one);
    b.constant(settled, 0);
    b.line("repeat:"); b.label("ana");
    emitScan(c, n, inf, du, u, 1);
    b.line("if du = INF: döngüden çık", 1); b.branch(Cond::GE, du, inf, "ana_son");
    b.line("vis[u] = 1", 1); c.set("vis", u, one); b.bini(Op::ADDI, settled, settled, 1);
    emitRelax(c, du, u, one, false);
    b.label("ana_son"); b.release(du); b.release(u);

    Var best = b.var("enIyi"), bs = b.var("yer"), s = b.var("s"), ns = b.var("S"), t = b.var("t"), d = b.var("d");
    b.line("enIyi = INF; yer = -1"); b.move(best, inf); b.constant(bs, -1);
    b.loadSym(ns, "PARAM.S", c.at("PARAM") + P_TARGETS);
    b.line("for s in 0..S-1:"); b.constant(s, 0);
    b.label("yerler"); b.branch(Cond::GE, s, ns, "yerler_son");
    b.line("if occ[s] = 0 and dist[spNode[s]] + spW[s] < enIyi: enIyi, yer güncelle", 1);
    c.get(t, "occ", s); b.branch(Cond::NE, t, ZERO, "yer_ileri");
    c.get(t, "spNode", s); c.get(d, "dist", t); c.get(t, "spW", s); b.bin(Op::ADD, d, d, t);
    b.minUpdate(best, d, bs, s);
    b.label("yer_ileri"); b.line("s = s + 1", 1); b.bini(Op::ADDI, s, s, 1); b.jump("yerler");
    b.label("yerler_son");
    b.line("if yer < 0: yok"); b.branch(Cond::LT, bs, ZERO, "yok");
    c.get(t, "spNode", bs);
    emitOutput(c, bs, best, t, settled);
    emitNone(c, t, settled);
    return std::move(c.b);
}

IrBuilder buildEnhancedProgram(const DataImage& img, const Strategy& st) {
    Ctx c(img); IrBuilder& b = c.b;
    const bool bit = st.occ == OccLayout::BIT, bounded = st.search == Search::BOUNDED;
    Var n = b.var("n"), inf = b.var("INF"), one = b.var("bir"), du = b.var("du"), u = b.var("u"), settled = b.var("kesin");
    emitInit(c, n, inf, one);
    b.constant(settled, 0);
    Var key, keyNode;
    if (bounded) {
        key = b.var("anahtar"); keyNode = b.var("yerDugum");
        b.line("anahtar = INF << 10  (anahtar = mesafe·1024 + yer no)"); b.bini(Op::SHLI, key, inf, SID_BITS);
    }
    b.line("repeat:"); b.label("ana");
    emitScan(c, n, inf, du, u, st.unroll4 ? 4 : 1);
    b.line("if du = INF: döngüden çık", 1); b.branch(Cond::GE, du, inf, "ana_son");
    if (bounded) {
        Var t = b.var("t");
        b.line("if du ≥ anahtar >> 10: daha yakın yer olamaz, döngüden çık", 1);
        b.bini(Op::SHRI, t, key, SID_BITS); b.branch(Cond::GE, du, t, "ana_son");
        b.release(t);
    }
    b.line("vis[u] = 1", 1); c.set("vis", u, one); b.bini(Op::ADDI, settled, settled, 1);
    if (bounded) {
        Var p = b.var("p"), pe = b.var("pSon"), t = b.var("t"), dk = b.var("duAnahtar");
        b.line("for p in spStart[u] .. spStart[u+1]-1:", 1);
        c.get(p, "spStart", u); b.bin(Op::ADD, t, u, one); c.get(pe, "spStart", t);
        b.bini(Op::SHLI, dk, du, SID_BITS);
        b.label("yerler"); b.branch(Cond::GE, p, pe, "yerler_son");
        if (bit) {
            b.line("if bit(freeBits[p/32], p) = 0 atla", 2);
            b.bini(Op::SHRI, t, p, 5); c.get(t, "freeBits", t);
            b.bitTest(t, t, p); b.branch(Cond::EQ, t, ZERO, "yer_ileri");
        } else {
            b.line("if occ[p] ≠ 0 atla", 2);
            c.get(t, "occ", p); b.branch(Cond::NE, t, ZERO, "yer_ileri");
        }
        b.line("aday = du·1024 + spInfo[p]; anahtar = min(anahtar, aday)", 2);
        c.get(t, "spInfo", p); b.bin(Op::ADD, t, dk, t);
        b.minUpdate(key, t, keyNode, u);
        b.label("yer_ileri"); b.line("p = p + 1", 2); b.bini(Op::ADDI, p, p, 1); b.jump("yerler");
        b.label("yerler_son");
        b.release(p); b.release(pe); b.release(t); b.release(dk);
    }
    emitRelax(c, du, u, one, true);
    b.label("ana_son");

    if (bounded) {
        b.line("mesafe = anahtar >> 10; if mesafe ≥ INF: yok");
        b.bini(Op::SHRI, du, key, SID_BITS); b.branch(Cond::GE, du, inf, "yok");
        b.line("yer = anahtar & 1023"); b.bini(Op::ANDI, u, key, MAX_TARGETS - 1);
        emitOutput(c, u, du, keyNode, settled);
        emitNone(c, u, settled);
        return std::move(c.b);
    }

    b.release(du); b.release(u);
    Var best = b.var("enIyi"), bs = b.var("yer"), s = b.var("s"), ns = b.var("S"), t = b.var("t"), d = b.var("d"), w = b.var("w");
    b.line("enIyi = INF; yer = -1"); b.move(best, inf); b.constant(bs, -1);
    b.loadSym(ns, "PARAM.S", c.at("PARAM") + P_TARGETS); b.constant(s, 0);
    if (bit) {
        Var word = b.var("kelime");
        b.line("while s < S:");
        b.label("kelimeler"); b.branch(Cond::GE, s, ns, "yerler_son");
        b.line("kelime = freeBits[s/32]; if kelime = 0: s += 32 (32 yer birden atlanır)", 1);
        b.bini(Op::SHRI, t, s, 5); c.get(word, "freeBits", t);
        b.branch(Cond::NE, word, ZERO, "yerler");
        b.bini(Op::ADDI, s, s, 32); b.jump("kelimeler");
        b.label("yerler"); b.line("if bit(kelime, s) = 0 atla", 2);
        b.bitTest(t, word, s); b.branch(Cond::EQ, t, ZERO, "yer_ileri");
        b.release(word);
    } else {
        b.line("for s in 0..S-1:");
        b.label("yerler"); b.branch(Cond::GE, s, ns, "yerler_son");
        b.line("if occ[s] ≠ 0 atla", 1);
        c.get(t, "occ", s); b.branch(Cond::NE, t, ZERO, "yer_ileri");
    }
    b.line("w, düğüm = spInfo[s]; d = dist[düğüm] + w; enIyi, yer güncelle", 2);
    c.get(t, "spInfo", s); b.bini(Op::SHRI, w, t, 16); b.bini(Op::ANDI, t, t, 0xFFFF);
    c.get(d, "dist", t); b.bin(Op::ADD, d, d, w); b.minUpdate(best, d, bs, s);
    b.label("yer_ileri"); b.line("s = s + 1", 2); b.bini(Op::ADDI, s, s, 1);
    if (bit) {
        b.line("if s ≥ S bitir; if s mod 32 ≠ 0 aynı kelimede devam et", 2);
        b.branch(Cond::GE, s, ns, "yerler_son");
        b.bini(Op::ANDI, t, s, 31); b.branch(Cond::NE, t, ZERO, "yerler"); b.jump("kelimeler");
    } else b.jump("yerler");
    b.label("yerler_son");
    b.line("if yer < 0: yok"); b.branch(Cond::LT, bs, ZERO, "yok");
    c.get(t, "spInfo", bs); b.bini(Op::ANDI, t, t, 0xFFFF);
    emitOutput(c, bs, best, t, settled);
    emitNone(c, t, settled);
    return std::move(c.b);
}
}  // namespace pf
