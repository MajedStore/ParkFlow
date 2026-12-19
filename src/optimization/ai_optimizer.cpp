#include "ai_optimizer.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <numeric>
#include "data_engine.h"

namespace pf {

const std::array<const char*, FEATURE_COUNT>& featureNames() {
    static const std::array<const char*, FEATURE_COUNT> n = {
        "düğüm sayısı (N)", "yer sayısı (S)", "ortalama derece (E/N)", "boş yer oranı", "boş yer sayısı", "kapalı kenar oranı", "düğüm başına yer (S/N)", "tahmini arama derinliği"};
    return n;
}

// Kaynaga, en yakin bos yerden daha yakin duran dugumlerin orani (Manhattan uzakligi ile kaba kestirim).
// Duvar, kapali yol ve gercek rota bilinmez; bu yuzden yalnizca strateji secimine ipucu olarak kullanilir.
static double searchDepth(const AllocationProblem& p) {
    if (p.pos.size() != size_t(p.nodes)) return 0.5;                 // konum bilinmiyor
    const auto src = p.pos[size_t(p.source)];
    auto dist = [&](int n) { return std::abs(p.pos[size_t(n)].first - src.first) + std::abs(p.pos[size_t(n)].second - src.second); };
    double near = std::numeric_limits<double>::infinity();
    for (const Target& t : p.targets) if (t.free) near = std::min(near, dist(t.node));
    int closer = 0;
    for (int i = 0; i < p.nodes; ++i) closer += dist(i) < near;
    return double(closer) / p.nodes;
}

Features extractFeatures(const AllocationProblem& p) {
    const double n = p.nodes, s = double(p.targets.size()), e = double(p.arcs.size());
    const double fr = double(std::count_if(p.targets.begin(), p.targets.end(), [](const Target& t) { return t.free; }));
    const double bl = double(std::count_if(p.arcs.begin(), p.arcs.end(), [](const Arc& a) { return a.blocked; }));
    return {n, s, e / n, s > 0 ? fr / s : 0, fr, e > 0 ? bl / e : 0, s / n, searchDepth(p)};
}
double workScale(const Features& f, int k) {
    const double rounds = Strategy::fromId(k).search == Search::BOUNDED ? f[7] * f[0] + 2 : f[0];
    return rounds * (f[0] + 8) + f[1];
}

// ------------------------------------------------------------------ egitim
namespace {
struct Stat {                                       // bir ornek kumesinin toplamlari
    double n = 0; Costs rel{}, lg{}, lg2{};
    void add(const Costs& r, const Costs& l, double sgn) {
        n += sgn;
        for (size_t k = 0; k < r.size(); ++k) { rel[k] += sgn * r[k]; lg[k] += sgn * l[k]; lg2[k] += sgn * l[k] * l[k]; }
    }
    // Kayip = tek strateji secilirse olusan toplam goreli maliyet + kucuk agirlikla tahmin varyansi
    double loss() const {
        if (n < 0.5) return 0;
        double var = 0;
        for (size_t k = 0; k < lg.size(); ++k) var += std::max(0.0, lg2[k] - lg[k] * lg[k] / n);
        return *std::min_element(rel.begin(), rel.end()) + 0.05 * var / double(lg.size());
    }
};
Costs relative(const Sample& s) {
    const double m = *std::min_element(s.cost.begin(), s.cost.end());
    Costs r; for (size_t k = 0; k < r.size(); ++k) r[k] = s.cost[k] / m;
    return r;
}
Costs logNorm(const Sample& s) {
    Costs r; for (size_t k = 0; k < r.size(); ++k) r[k] = std::log(s.cost[k] / workScale(s.x, int(k)));
    return r;
}
}  // namespace

int DecisionTree::build(const std::vector<Sample>& d, std::vector<int> idx, int depth, int minLeaf) {
    const int me = int(nodes_.size());
    nodes_.emplace_back();
    nodes_[size_t(me)].samples = int(idx.size());
    Stat total;
    std::vector<Costs> rel(d.size()), lg(d.size());
    for (int i : idx) { rel[size_t(i)] = relative(d[size_t(i)]); lg[size_t(i)] = logNorm(d[size_t(i)]); total.add(rel[size_t(i)], lg[size_t(i)], 1); }
    for (size_t k = 0; k < total.lg.size(); ++k) {
        nodes_[size_t(me)].score[k] = std::exp(total.lg[k] / total.n);
        nodes_[size_t(me)].rel[k] = total.rel[k] / total.n;
    }
    if (depth == 0 || int(idx.size()) < 2 * minLeaf) return me;

    double best = total.loss() - 1e-6; int bf = -1; double bt = 0;
    for (int f = 0; f < FEATURE_COUNT; ++f) {
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            const double xa = d[size_t(a)].x[size_t(f)], xb = d[size_t(b)].x[size_t(f)];
            return xa != xb ? xa < xb : a < b;
        });
        Stat L, R = total;
        for (size_t k = 0; k + 1 < idx.size(); ++k) {
            const size_t i = size_t(idx[k]);
            L.add(rel[i], lg[i], 1); R.add(rel[i], lg[i], -1);
            const double a = d[i].x[size_t(f)], b = d[size_t(idx[k + 1])].x[size_t(f)];
            if (a == b || int(k + 1) < minLeaf || int(idx.size() - k - 1) < minLeaf) continue;
            const double v = L.loss() + R.loss();
            if (v < best) { best = v; bf = f; bt = (a + b) / 2; }
        }
    }
    if (bf < 0) return me;
    std::vector<int> l, r;
    for (int i : idx) (d[size_t(i)].x[size_t(bf)] <= bt ? l : r).push_back(i);
    const int li = build(d, l, depth - 1, minLeaf), ri = build(d, r, depth - 1, minLeaf);
    TreeNode& n = nodes_[size_t(me)];
    n.feature = bf; n.threshold = bt; n.left = li; n.right = ri;
    return me;
}

void DecisionTree::train(const std::vector<Sample>& d, int maxDepth, int minLeaf) {
    nodes_.clear();
    std::vector<int> idx(d.size()); std::iota(idx.begin(), idx.end(), 0);
    build(d, idx, maxDepth, minLeaf);
    trainingSamples = int(d.size());
    Costs sum{};
    for (const Sample& s : d) { const Costs r = relative(s); for (size_t k = 0; k < r.size(); ++k) sum[k] += r[k]; }
    bestStatic = int(std::min_element(sum.begin(), sum.end()) - sum.begin());
}

// ------------------------------------------------------------------ cikarim
int DecisionTree::leafFor(const Features& x, std::vector<std::string>* path) const {
    int i = 0;
    while (nodes_[size_t(i)].feature >= 0) {
        const TreeNode& n = nodes_[size_t(i)];
        const double v = x[size_t(n.feature)];
        const bool left = v <= n.threshold;
        if (path) {
            char b[160];
            std::snprintf(b, sizeof b, "%s = %.3g %s %.3g", featureNames()[size_t(n.feature)], v, left ? "≤" : ">", n.threshold);
            path->push_back(b);
        }
        i = left ? n.left : n.right;
    }
    return i;
}
Costs DecisionTree::predict(const Features& x) const {
    Costs c = nodes_[size_t(leafFor(x))].score;
    for (size_t k = 0; k < c.size(); ++k) c[k] *= workScale(x, int(k));
    return c;
}
int DecisionTree::choose(const Features& x) const {
    const Costs& c = nodes_[size_t(leafFor(x))].rel;
    return int(std::min_element(c.begin(), c.end()) - c.begin());
}

bool DecisionTree::save(const std::string& file) const {
    std::ofstream f(file);
    if (!f) return false;
    f.precision(17);
    f << "parkflow-tree 1\n" << FEATURE_COUNT << ' ' << STRATEGY_COUNT << ' ' << trainingSamples << ' ' << trainingSeed << ' ' << bestStatic << ' ' << nodes_.size() << '\n';
    for (const TreeNode& n : nodes_) {
        f << n.feature << ' ' << n.threshold << ' ' << n.left << ' ' << n.right << ' ' << n.samples;
        for (double v : n.rel) f << ' ' << v;
        for (double v : n.score) f << ' ' << v;
        f << '\n';
    }
    return bool(f);
}
bool DecisionTree::load(const std::string& file) {
    nodes_.clear();
    std::ifstream f(file); std::string magic; int ver = 0, fc = 0, sc = 0; size_t cnt = 0;
    if (!(f >> magic >> ver >> fc >> sc >> trainingSamples >> trainingSeed >> bestStatic >> cnt) || magic != "parkflow-tree" || ver != 1 ||
        fc != FEATURE_COUNT || sc != STRATEGY_COUNT || bestStatic < 0 || bestStatic >= STRATEGY_COUNT || cnt == 0 || cnt > 10000) return false;
    std::vector<TreeNode> v(cnt);
    for (size_t i = 0; i < cnt; ++i) {
        TreeNode& n = v[i];
        if (!(f >> n.feature >> n.threshold >> n.left >> n.right >> n.samples)) return false;
        for (double& s : n.rel) if (!(f >> s)) return false;
        for (double& s : n.score) if (!(f >> s)) return false;
        // Cocuk indeksleri her zaman ileriyi gosterir; bozuk dosyada sonsuz dongu olusmaz.
        if (n.feature >= FEATURE_COUNT || (n.feature >= 0 && (n.left <= int(i) || n.right <= int(i) || n.left >= int(cnt) || n.right >= int(cnt)))) return false;
    }
    nodes_.swap(v);
    return true;
}

std::string ineligibleReason(const AllocationProblem& p, const Strategy& s) {
    if (s.unroll4 && (p.nodes + 3) / 4 * 4 > MAX_NODES) return "dolgu sonrası düğüm sayısı sınırı aşılıyor";
    if (s.search == Search::BOUNDED) {
        for (const Target& t : p.targets) if (t.weight < 1) return "giriş mesafesi 0 olan yer var; erken durma eşitlikte küçük numaralı yeri kaçırabilir";
    }
    return "";
}

AiDecision decideStrategy(const DecisionTree& tree, const AllocationProblem& p) {
    using clk = std::chrono::steady_clock;
    AiDecision d;
    const auto t0 = clk::now();
    d.features = extractFeatures(p);
    const auto t1 = clk::now();
    std::array<int, STRATEGY_COUNT> order; std::iota(order.begin(), order.end(), 0);
    if (tree.ready()) {
        d.leaf = tree.leafFor(d.features, &d.path);
        d.expectedRel = tree.nodes()[size_t(d.leaf)].rel;
        d.predicted = tree.predict(d.features);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return d.expectedRel[size_t(a)] < d.expectedRel[size_t(b)]; });
    } else { d.fallback = true; d.fallbackReason = "eğitilmiş model bulunamadı"; }
    d.ranked = order[0];
    for (int k : order) {
        const std::string why = ineligibleReason(p, Strategy::fromId(k));
        if (why.empty()) { d.chosen = k; break; }
        d.fallback = true;
        if (d.fallbackReason.empty()) d.fallbackReason = Strategy::fromId(k).code() + ": " + why;
    }
    const auto t2 = clk::now();
    d.featureMicros = std::chrono::duration<double, std::micro>(t1 - t0).count();
    d.inferMicros = std::chrono::duration<double, std::micro>(t2 - t1).count();
    return d;
}
}  // namespace pf
