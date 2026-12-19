#include "learned_optimizer.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <numeric>
#include <set>
#include "architecture/cpu.h"
#include "ai_optimizer.h"

namespace pf {
namespace {
bool isBranch(Op o) { return infoOf(o).cw.cond != Cond::NONE; }
bool isFused(Op o) { return o >= Op::CBEQ && o <= Op::CBGE; }
Op inverse(Op b) { return b == Op::CBEQ ? Op::CBNE : b == Op::CBNE ? Op::CBEQ : b == Op::CBLT ? Op::CBGE : Op::CBLT; }
constexpr size_t MAX_BLOCK = 8;                                  // satir disina tasinabilecek en uzun blok
constexpr size_t MAX_WORDS = IMEM_BYTES / 4;                     // Enhanced komut bellegi

std::map<std::string, size_t> labelIndex(const std::vector<AsmInstr>& c) {
    std::map<std::string, size_t> m;
    for (size_t i = 0; i < c.size(); ++i) for (const auto& l : c[i].labels) m[l] = i;
    return m;
}
size_t targetOf(const std::map<std::string, size_t>& lab, const AsmInstr& a) {
    const auto it = lab.find(a.target);
    return it == lab.end() ? SIZE_MAX : it->second;
}
int roleOfLabels(const std::vector<std::string>& labels) {
    static const std::pair<const char*, int> R[] = {{"ilkle", ROLE_INIT}, {"tara", ROLE_SCAN}, {"yerler", ROLE_SPACES}, {"kenar", ROLE_EDGES}, {"rota", ROLE_ROUTE}, {"kelimeler", ROLE_WORDS}};
    for (const auto& l : labels) for (const auto& r : R) if (l.rfind(r.first, 0) == 0) return r.second;
    return ROLE_OTHER;
}
std::string line(const AsmInstr& a) { return toText(a.in, a.target); }
void addText(std::vector<std::string>& out, const AsmInstr& a) {
    for (const auto& l : a.labels) out.push_back(l + ":");
    out.push_back("    " + line(a));
}

// Geri dallanma j ve hedefi b arasindaki dongu acilabilir mi? (en icteki dongu, tek giris, devam dallanmasi yok)
bool loopShape(const std::vector<AsmInstr>& c, const std::map<std::string, size_t>& lab, size_t j, size_t& b) {
    if (j >= c.size() || !isFused(c[j].in.op) || !c[j].labels.empty() || j + 1 >= c.size()) return false;
    b = targetOf(lab, c[j]);
    if (b > j) return false;
    for (size_t k = 0; k < c.size(); ++k) {
        if (!isBranch(c[k].in.op) || k == j) continue;
        const size_t t = targetOf(lab, c[k]);
        const bool inside = k >= b && k <= j;
        if (inside && t <= k) return false;                      // ic ice dongu: yalniz en icteki acilir
        if (inside && t == b) return false;                      // govde basina "devam" dallanmasi
        if (!inside && t > b && t <= j) return false;            // govdenin ortasina disaridan giris
    }
    return true;
}
// Ileri CBxx k, kucuk ve dallanmasiz bir blogu atliyor mu? (blok satir disina tasinabilir)
bool branchShape(const std::vector<AsmInstr>& c, const std::map<std::string, size_t>& lab, size_t k, size_t& m) {
    if (k >= c.size() || !isFused(c[k].in.op)) return false;
    m = targetOf(lab, c[k]);
    if (m == SIZE_MAX || m <= k + 1 || m - k - 1 > MAX_BLOCK) return false;
    for (size_t i = k + 1; i < m; ++i) {
        const ControlWord& w = infoOf(c[i].in.op).cw;
        if (!c[i].labels.empty() || w.cond != Cond::NONE || w.halt) return false;
    }
    return true;
}
size_t findUid(const std::vector<AsmInstr>& c, int uid) {
    for (size_t i = 0; i < c.size(); ++i) if (c[i].uid == uid) return i;
    return SIZE_MAX;
}
std::string freshLabel(const std::map<std::string, size_t>& lab, const std::string& base) {
    std::string s = base;
    for (int n = 2; lab.count(s); ++n) s = base + std::to_string(n);
    return s;
}

bool unroll(std::vector<AsmInstr>& c, int key, int factor) {
    auto lab = labelIndex(c);
    const size_t j = findUid(c, key); size_t b = 0;
    if (!loopShape(c, lab, j, b)) return false;
    if (c.size() + size_t(factor - 1) * (j - b + 1) > MAX_WORDS) return false;   // komut bellegine sigmali
    std::string exitLabel;                                       // ara cikislarin hedefi: dongu sonrasi
    if (c[j + 1].in.op == Op::JMP && c[j + 1].labels.empty()) exitLabel = c[j + 1].target;
    else { exitLabel = freshLabel(lab, (c[b].labels.empty() ? std::string("dongu") : c[b].labels[0]) + "_cikis"); c[j + 1].labels.push_back(exitLabel); }
    std::set<std::string> inner;
    for (size_t k = b; k < j; ++k) inner.insert(c[k].labels.begin(), c[k].labels.end());
    const std::vector<AsmInstr> body(c.begin() + long(b), c.begin() + long(j));
    std::vector<AsmInstr> out = body;
    for (int k = 1; k < factor; ++k) {
        const std::string sfx = "_k" + std::to_string(k);
        AsmInstr x = c[j];                                       // ara cikis: devam kosulunun tersi
        x.in.op = inverse(x.in.op); x.target = exitLabel; x.labels.clear(); x.uid = c[j].uid + (k + 4) * UID_COPY;
        out.push_back(x);
        for (AsmInstr a : body) {
            for (auto& l : a.labels) l += sfx;
            if (inner.count(a.target)) a.target += sfx;
            a.uid += k * UID_COPY;
            out.push_back(a);
        }
    }
    std::vector<AsmInstr> n(c.begin(), c.begin() + long(b));
    n.insert(n.end(), out.begin(), out.end());
    n.insert(n.end(), c.begin() + long(j), c.end());
    c.swap(n);
    return true;
}

bool outline(std::vector<AsmInstr>& c, int key) {
    std::vector<size_t> at;                                      // ozgun bolge ve acilmis kopyalari
    for (size_t i = 0; i < c.size(); ++i) if (c[i].uid % UID_COPY == key && isFused(c[i].in.op) && c[i].uid < 4 * UID_COPY) at.push_back(i);
    bool any = false;
    for (size_t q = at.size(); q-- > 0;) {                       // sondan basa: onceki indeksler bozulmaz
        auto lab = labelIndex(c); const size_t k = at[q]; size_t m = 0;
        if (!branchShape(c, lab, k, m) || c.size() + 1 > MAX_WORDS) continue;
        const std::string cold = freshLabel(lab, c[k].target + "_dis");
        std::vector<AsmInstr> blk(c.begin() + long(k + 1), c.begin() + long(m));
        AsmInstr jmp; jmp.in.op = Op::JMP; jmp.target = c[k].target; jmp.uid = c[k].uid + 8 * UID_COPY; jmp.line = blk.back().line; jmp.ir = blk.back().ir;
        blk.front().labels.push_back(cold);
        blk.push_back(jmp);
        c[k].in.op = inverse(c[k].in.op); c[k].target = cold;    // sik yol (atlama) artik duz akar
        c.erase(c.begin() + long(k + 1), c.begin() + long(m));
        c.insert(c.end(), blk.begin(), blk.end());
        any = true;
    }
    return any;
}

std::vector<std::string> regionText(const std::vector<AsmInstr>& c, const Site& s) {
    std::vector<std::string> out;
    const auto lab = labelIndex(c);
    if (s.kind == SiteKind::LOOP) {
        const size_t j = findUid(c, s.key);
        if (j == SIZE_MAX) return out;
        for (size_t i = targetOf(lab, c[j]); i <= j && i < c.size(); ++i) addText(out, c[i]);
        return out;
    }
    const size_t k = findUid(c, s.key);
    if (k == SIZE_MAX) return out;
    const size_t t = targetOf(lab, c[k]);
    size_t m = 0;
    if (branchShape(c, lab, k, m)) { for (size_t i = k; i <= m && i < c.size(); ++i) addText(out, c[i]); return out; }
    // satir disi: dallanma, sonraki komut, ardindan program sonundaki soguk blok
    addText(out, c[k]);
    if (k + 1 < c.size()) addText(out, c[k + 1]);
    out.push_back("    …");
    for (size_t i = t; i < c.size(); ++i) { addText(out, c[i]); if (c[i].in.op == Op::JMP) break; }
    return out;
}

const char* RN[] = {"ilkleme döngüsü", "en küçük düğüm taraması", "yer taraması", "kenar gevşetme", "rota çıkarma", "doluluk kelimesi döngüsü", "diğer"};
}  // namespace

const char* roleName(int r) { return r >= 0 && r < ROLE_COUNT ? RN[r] : "?"; }
int candidateCount(SiteKind k) { return k == SiteKind::LOOP ? 3 : 2; }
const char* candidateName(SiteKind k, int c) {
    static const char* L[] = {"açma yok (1×)", "2× açma", "4× açma"}, *B[] = {"satır içi", "satır dışı"};
    return k == SiteKind::LOOP ? L[c] : B[c];
}
const char* candidateDesc(SiteKind k, int c) {
    static const char* L[] = {"Döngü olduğu gibi kalır: her yinelemede bir geri dallanma (alınırsa öngetirme boşalır).",
                              "Gövde iki kez yazılır, araya çıkış denetimi konur. Geri dallanma yarıya iner, program büyür.",
                              "Gövde dört kez yazılır. Geri dallanma dörtte bire iner, program daha çok büyür."};
    static const char* B[] = {"Atlanan blok yerinde kalır: koşul sağlanınca dallanma alınır ve öngetirme boşalır.",
                              "Blok programın sonuna taşınır, koşul ters çevrilir: sık görülen atlama düz akar; blok çalışınca iki dallanma alınır."};
    return k == SiteKind::LOOP ? L[c] : B[c];
}
const std::array<const char*, SITE_FEATURES>& siteFeatureNames() {
    static const std::array<const char*, SITE_FEATURES> n = {"bölge görevi", "gövde/blok uzunluğu", "yükleme payı (veri − kod kelime)", "girdi verisi (kelime)", "düğüm sayısı (N)",
                                                             "yer sayısı (S)", "ortalama derece (E/N)", "boş yer oranı", "kapalı kenar oranı", "tahmini arama derinliği",
                                                             "sınırlı arama", "4 kat açık tarama"};
    return n;
}

std::vector<Site> findSites(const std::vector<AsmInstr>& c) {
    const auto lab = labelIndex(c);
    std::vector<std::pair<size_t, size_t>> regions;              // tum geri dallanma bolgeleri (gorev tespiti icin)
    for (size_t j = 0; j < c.size(); ++j) if (isBranch(c[j].in.op)) { const size_t b = targetOf(lab, c[j]); if (b <= j) regions.push_back({b, j}); }
    auto roleAt = [&](size_t k) {
        size_t best = SIZE_MAX; int role = ROLE_OTHER;
        for (const auto& r : regions) if (r.first <= k && k <= r.second && r.second - r.first < best) { best = r.second - r.first; role = roleOfLabels(c[r.first].labels); }
        return role;
    };
    std::vector<Site> loops, branches;
    for (size_t i = 0; i < c.size(); ++i) {
        if (c[i].uid >= UID_COPY) continue;
        size_t b = 0, m = 0;
        if (loopShape(c, lab, i, b)) {
            Site s; s.kind = SiteKind::LOOP; s.role = roleOfLabels(c[b].labels); s.key = c[i].uid;
            s.label = c[b].labels.empty() ? "dongu" : c[b].labels[0]; s.bodyLen = int(i - b);
            loops.push_back(s);
        } else if (branchShape(c, lab, i, m)) {
            Site s; s.kind = SiteKind::BRANCH; s.role = roleAt(i); s.key = c[i].uid; s.label = c[i].target; s.bodyLen = int(m - i - 1);
            branches.push_back(s);
        }
    }
    loops.insert(loops.end(), branches.begin(), branches.end());
    return loops;
}

bool applyCandidate(std::vector<AsmInstr>& code, const Site& s, int cand) {
    if (cand <= 0) return true;
    if (cand >= candidateCount(s.kind)) return false;
    std::vector<AsmInstr> c = code;
    const bool ok = s.kind == SiteKind::LOOP ? unroll(c, s.key, cand == 1 ? 2 : 4) : outline(c, s.key);
    if (ok) code.swap(c);
    return ok;
}

SiteFeatures siteFeatures(const Site& s, const std::vector<AsmInstr>& code, const SiteContext& c) {
    const Features f = extractFeatures(*c.problem);
    // Yukleme payi: Harvard yuklemesi max(kod, veri) oldugundan kod, veri kelime sayisina ulasana kadar
    // buyumesi yukleme suresini artirmaz. Onceki bolge kararlarinin buyuttugu GUNCEL kod kullanilir.
    return {double(s.role), double(s.bodyLen), double(c.inputWords) - double(code.size()), double(c.inputWords), f[0], f[1], f[2], f[3], f[5], f[7],
            c.strategy.search == Search::BOUNDED ? 1.0 : 0.0, c.strategy.unroll4 ? 1.0 : 0.0};
}

// ------------------------------------------------------------------ maliyet agaci
int CostTree::build(const std::vector<SiteFeatures>& x, const std::vector<std::vector<double>>& rel, std::vector<int> idx, int depth, int minLeaf) {
    const int me = int(nodes_.size());
    nodes_.emplace_back();
    std::vector<double> sum(size_t(outputs), 0.0);
    for (int i : idx) for (int k = 0; k < outputs; ++k) sum[size_t(k)] += rel[size_t(i)][size_t(k)];
    {
        CostNode& n = nodes_[size_t(me)];
        n.samples = int(idx.size());
        n.rel.resize(size_t(outputs));
        for (int k = 0; k < outputs; ++k) n.rel[size_t(k)] = idx.empty() ? 1.0 : sum[size_t(k)] / double(idx.size());
    }
    // Kayip: yapraga tek aday atanirsa olusan toplam goreli maliyet (maliyet duyarli siniflandirma)
    auto loss = [&](const std::vector<double>& s) { return *std::min_element(s.begin(), s.end()); };
    if (depth == 0 || int(idx.size()) < 2 * minLeaf) return me;
    double best = loss(sum) - 1e-9; int bf = -1; double bt = 0;
    for (int f = 0; f < SITE_FEATURES; ++f) {
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            const double xa = x[size_t(a)][size_t(f)], xb = x[size_t(b)][size_t(f)];
            return xa != xb ? xa < xb : a < b;
        });
        std::vector<double> L(size_t(outputs), 0.0), R = sum;
        for (size_t k = 0; k + 1 < idx.size(); ++k) {
            const size_t i = size_t(idx[k]);
            for (int o = 0; o < outputs; ++o) { L[size_t(o)] += rel[i][size_t(o)]; R[size_t(o)] -= rel[i][size_t(o)]; }
            const double a = x[i][size_t(f)], b = x[size_t(idx[k + 1])][size_t(f)];
            if (a == b || int(k + 1) < minLeaf || int(idx.size() - k - 1) < minLeaf) continue;
            const double v = loss(L) + loss(R);
            if (v < best) { best = v; bf = f; bt = (a + b) / 2; }
        }
    }
    if (bf < 0) return me;
    std::vector<int> l, r;
    for (int i : idx) (x[size_t(i)][size_t(bf)] <= bt ? l : r).push_back(i);
    const int li = build(x, rel, l, depth - 1, minLeaf), ri = build(x, rel, r, depth - 1, minLeaf);
    CostNode& n = nodes_[size_t(me)];
    n.feature = bf; n.threshold = bt; n.left = li; n.right = ri;
    return me;
}
void CostTree::train(const std::vector<SiteFeatures>& x, const std::vector<std::vector<double>>& rel, int maxDepth, int minLeaf) {
    nodes_.clear();
    if (x.empty()) return;
    outputs = int(rel[0].size());
    std::vector<int> idx(x.size()); std::iota(idx.begin(), idx.end(), 0);
    build(x, rel, idx, maxDepth, minLeaf);
}
int CostTree::leafFor(const SiteFeatures& x, std::vector<std::string>* path) const {
    int i = 0;
    while (nodes_[size_t(i)].feature >= 0) {
        const CostNode& n = nodes_[size_t(i)];
        const double v = x[size_t(n.feature)];
        const bool left = v <= n.threshold;
        if (path) {
            char b[200];
            if (n.feature == 0) std::snprintf(b, sizeof b, "%s = %s (%d) %s %.3g", siteFeatureNames()[0], roleName(int(v)), int(v), left ? "≤" : ">", n.threshold);
            else std::snprintf(b, sizeof b, "%s = %.4g %s %.4g", siteFeatureNames()[size_t(n.feature)], v, left ? "≤" : ">", n.threshold);
            path->push_back(b);
        }
        i = left ? n.left : n.right;
    }
    return i;
}
int CostTree::choose(const SiteFeatures& x) const {
    const auto& r = nodes_[size_t(leafFor(x))].rel;
    return int(std::min_element(r.begin(), r.end()) - r.begin());
}
void CostTree::write(std::ostream& o) const {
    o << outputs << ' ' << nodes_.size() << '\n';
    for (const CostNode& n : nodes_) {
        o << n.feature << ' ' << n.threshold << ' ' << n.left << ' ' << n.right << ' ' << n.samples;
        for (double v : n.rel) o << ' ' << v;
        o << '\n';
    }
}
bool CostTree::read(std::istream& in, int expectOutputs) {
    nodes_.clear();
    size_t cnt = 0;
    if (!(in >> outputs >> cnt) || outputs != expectOutputs || cnt == 0 || cnt > 10000) return false;
    std::vector<CostNode> v(cnt);
    for (size_t i = 0; i < cnt; ++i) {
        CostNode& n = v[i];
        if (!(in >> n.feature >> n.threshold >> n.left >> n.right >> n.samples) || !std::isfinite(n.threshold)) return false;
        n.rel.resize(size_t(outputs));
        for (double& r : n.rel) if (!(in >> r) || !std::isfinite(r) || r <= 0) return false;
        if (n.feature >= SITE_FEATURES || n.feature < -1 ||
            (n.feature >= 0 && (n.left <= int(i) || n.right <= int(i) || n.left >= int(cnt) || n.right >= int(cnt)))) return false;
    }
    nodes_.swap(v);
    return true;
}

bool InstructionModel::save(const std::string& file) const {
    std::ofstream f(file);
    if (!f) return false;
    f.precision(17);
    f << "parkflow-instr 1\n" << SITE_FEATURES << ' ' << ROLE_COUNT << ' ' << STRATEGY_COUNT << ' ' << trainingRows << ' ' << trainingScenarios << ' ' << trainingSeed << ' '
      << loopDepth << ' ' << loopLeaf << ' ' << branchDepth << ' ' << branchLeaf << '\n';
    for (const auto& s : fixed) { for (const auto& k : s) for (int v : k) f << v << ' '; f << '\n'; }
    loop.write(f); branch.write(f);
    return bool(f);
}
bool InstructionModel::load(const std::string& file) {
    *this = InstructionModel{};
    std::ifstream f(file); std::string magic; int ver = 0, fc = 0, rc = 0, sc = 0;
    if (!(f >> magic >> ver >> fc >> rc >> sc >> trainingRows >> trainingScenarios >> trainingSeed >> loopDepth >> loopLeaf >> branchDepth >> branchLeaf) ||
        magic != "parkflow-instr" || ver != 1 || fc != SITE_FEATURES || rc != ROLE_COUNT || sc != STRATEGY_COUNT) { *this = InstructionModel{}; return false; }
    for (int s = 0; s < STRATEGY_COUNT; ++s) for (int k = 0; k < 2; ++k) for (int r = 0; r < ROLE_COUNT; ++r) {
        int& v = fixed[size_t(s)][size_t(k)][size_t(r)];
        if (!(f >> v) || v < 0 || v >= candidateCount(k ? SiteKind::BRANCH : SiteKind::LOOP)) { *this = InstructionModel{}; return false; }
    }
    if (!loop.read(f, candidateCount(SiteKind::LOOP)) || !branch.read(f, candidateCount(SiteKind::BRANCH))) { *this = InstructionModel{}; return false; }
    return true;
}

// ------------------------------------------------------------------ cikarim
std::vector<AsmInstr> optimizeSites(const std::vector<AsmInstr>& code, const SiteContext& ctx, const InstructionModel* model,
                                    SitePolicy policy, std::vector<SiteDecision>* log, SitePolicy* used) {
    using clk = std::chrono::steady_clock;
    const bool haveModel = model && model->ready();
    const SitePolicy pol = haveModel ? policy : SitePolicy::NONE;
    if (used) *used = pol;
    std::vector<AsmInstr> c = code;
    const std::vector<Site> sites = findSites(code);
    for (const Site& s : sites) {
        SiteDecision d; d.site = s;
        d.features = siteFeatures(s, c, ctx);                   // onceki kararlarla degismis program boyutu dahil
        if (log) d.before = regionText(c, s);
        const int n = candidateCount(s.kind);
        d.valid.assign(size_t(n), false); d.candidates.resize(size_t(n));
        for (int k = 0; k < n; ++k) {                            // gecerlilik belirlenimci kodla denetlenir
            std::vector<AsmInstr> t = c;
            d.valid[size_t(k)] = applyCandidate(t, s, k);
            if (log && d.valid[size_t(k)]) d.candidates[size_t(k)] = regionText(t, s);
        }
        d.fixedChoice = haveModel ? model->fixedChoice(ctx.strategy, s) : 0;
        if (pol == SitePolicy::LEARNED) {
            const auto t0 = clk::now();
            const CostTree& tr = model->tree(s.kind);
            d.leaf = tr.leafFor(d.features, log ? &d.path : nullptr);
            d.expectedRel = tr.nodes()[size_t(d.leaf)].rel;
            d.leafSamples = tr.nodes()[size_t(d.leaf)].samples;
            int best = 0;
            for (int k = 1; k < n; ++k) if (d.valid[size_t(k)] && d.expectedRel[size_t(k)] < d.expectedRel[size_t(best)]) best = k;
            const int top = int(std::min_element(d.expectedRel.begin(), d.expectedRel.end()) - d.expectedRel.begin());
            if (top != best) d.note = std::string("modelin ilk tercihi (") + candidateName(s.kind, top) + ") bu programda uygulanamaz; geçerli adaylar arasında en iyisi seçildi";
            d.chosen = best;
            d.inferUs = std::chrono::duration<double, std::micro>(clk::now() - t0).count();
        } else if (pol == SitePolicy::FIXED) {
            d.chosen = d.valid[size_t(d.fixedChoice)] ? d.fixedChoice : 0;
            if (d.chosen != d.fixedChoice) d.note = "sabit kuralın adayı bu programda uygulanamaz";
        } else if (policy != SitePolicy::NONE) d.note = "eğitilmiş komut modeli bulunamadı; dönüşüm yapılmadı";
        d.applied = d.chosen != 0 && applyCandidate(c, s, d.chosen);
        if (log) log->push_back(std::move(d));
    }
    return c;
}

std::vector<AsmInstr> applyChoices(const std::vector<AsmInstr>& code, const std::vector<Site>& sites, const std::vector<int>& choice) {
    std::vector<AsmInstr> c = code;
    for (size_t i = 0; i < sites.size() && i < choice.size(); ++i) applyCandidate(c, sites[i], choice[i]);
    return c;
}
}  // namespace pf
