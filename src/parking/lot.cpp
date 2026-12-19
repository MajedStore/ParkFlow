#include "lot.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace pf {

Lot Lot::grid(const std::string& name, int rows, int cols, int perSide, int entranceCount) {
    constexpr double SPACE_W = 2.5, ROW_PITCH = 17.0;
    const double pitch = SPACE_W * perSide;                  // serit dugumleri arasi mesafe
    const int step = std::max(1, int(std::lround(pitch)));
    Lot l; l.name = name;
    auto id = [&](int r, int c) { return r * cols + c; };
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
            l.nodes.push_back({c * pitch, r * ROW_PITCH, c == 0 || c == cols - 1 ? NodeKind::JUNCTION : NodeKind::LANE});
    for (int r = 0; r < rows; ++r) for (int c = 0; c + 1 < cols; ++c) l.edges.push_back({id(r, c), id(r, c + 1), step});
    for (int r = 0; r + 1 < rows; ++r) {
        l.edges.push_back({id(r, 0), id(r + 1, 0), int(ROW_PITCH)});
        l.edges.push_back({id(r, cols - 1), id(r + 1, cols - 1), int(ROW_PITCH)});
    }
    for (int r = 0; r < rows; ++r)
        for (int up = 1; up >= 0; --up)
            for (int c = 1; c + 1 < cols; ++c)
                for (int k = 0; k < perSide; ++k) {
                    const double dx = (k - (perSide - 1) / 2.0) * SPACE_W;
                    l.spaces.push_back({id(r, c), 4 + int(std::lround(std::abs(dx))), c * pitch + dx, r * ROW_PITCH + (up ? -5.5 : 5.5), up == 1});
                }
    auto gate = [&](int node, double dx, NodeKind k) {
        const int n = int(l.nodes.size());
        l.nodes.push_back({l.nodes[size_t(node)].x + dx, l.nodes[size_t(node)].y, k});
        l.edges.push_back({n, node, 8});
        return n;
    };
    l.entrances.push_back(gate(id(0, 0), -8, NodeKind::ENTRANCE));
    if (entranceCount > 1) l.entrances.push_back(gate(id(rows - 1, 0), -8, NodeKind::ENTRANCE));
    l.exits.push_back(gate(id(rows - 1, cols - 1), 8, NodeKind::EXIT));
    if (entranceCount > 1) l.exits.push_back(gate(id(0, cols - 1), 8, NodeKind::EXIT));
    return l;
}

Lot Lot::preset(const std::string& key) {
    if (key == "kucuk") return grid("Küçük (32 yer)", 2, 6, 2, 1);
    if (key == "buyuk") return grid("Büyük (200 yer)", 5, 12, 2, 2);
    return grid("Orta (72 yer)", 3, 8, 2, 2);
}

AllocationProblem makeProblem(const Lot& lot, int source, const std::vector<bool>& freeMask) {
    AllocationProblem p; p.nodes = int(lot.nodes.size()); p.source = source;
    for (const LotNode& n : lot.nodes) p.pos.push_back({n.x, n.y});
    for (const LotEdge& e : lot.edges) {
        p.arcs.push_back({e.a, e.b, e.weight, e.blocked});
        p.arcs.push_back({e.b, e.a, e.weight, e.blocked});
    }
    for (size_t i = 0; i < lot.spaces.size(); ++i) p.targets.push_back({lot.spaces[i].node, lot.spaces[i].weight, freeMask[i]});
    return p;
}

namespace {
int pick(std::mt19937& g, int lo, int hi) { return lo + int(g() % uint32_t(hi - lo + 1)); }
double unit(std::mt19937& g) { return double(g()) / 4294967296.0; }

// pattern: 0 rastgele, 1 girise yakinlar dolu (en yakin yer atamasinin dogal sonucu), 2 karisik
std::vector<bool> occupancy(const Lot& lot, int source, double ratio, int pattern, std::mt19937& g) {
    const size_t S = lot.spaces.size();
    std::vector<double> score(S);
    const LotNode& n = lot.nodes[size_t(source)];
    for (size_t i = 0; i < S; ++i) {
        const double near = std::abs(lot.spaces[i].x - n.x) + std::abs(lot.spaces[i].y - n.y);
        score[i] = pattern == 0 ? unit(g) : pattern == 1 ? near + unit(g) : near + unit(g) * 60;
    }
    std::vector<size_t> ord(S); std::iota(ord.begin(), ord.end(), size_t(0));
    std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return score[a] < score[b]; });
    std::vector<bool> freeMask(S, true);
    const size_t occ = size_t(std::lround(ratio * double(S)));
    for (size_t i = 0; i < occ && i < S; ++i) freeMask[ord[i]] = false;
    return freeMask;
}
}  // namespace

Scenario randomScenario(std::mt19937& g) {
    Scenario s; s.rows = pick(g, 1, 6); s.cols = pick(g, 3, 13);
    Lot lot = Lot::grid("senaryo", s.rows, s.cols, pick(g, 1, 4), pick(g, 1, 2));
    if (pick(g, 0, 2) == 0) {
        const double r = unit(g) * 0.25;
        for (LotEdge& e : lot.edges) e.blocked = unit(g) < r;
    }
    // Cogu istek giristen gelir; bir kismi yeniden rotalama oldugu icin ic dugumden baslar.
    const int src = pick(g, 0, 4) ? lot.entrances[size_t(pick(g, 0, int(lot.entrances.size()) - 1))] : pick(g, 0, int(lot.nodes.size()) - 1);
    const int pat = pick(g, 0, 2);
    s.occupancy = pick(g, 0, 9) == 0 ? 1.0 : unit(g);
    s.pattern = pat == 0 ? "rastgele" : pat == 1 ? "girişe yakın dolu" : "karışık";
    s.problem = makeProblem(lot, src, occupancy(lot, src, s.occupancy, pat, g));
    return s;
}

AllocationProblem randomGraphProblem(std::mt19937& g) {
    AllocationProblem p; p.nodes = pick(g, 1, 40); p.source = pick(g, 0, p.nodes - 1);
    const int e = pick(g, 0, p.nodes * 4);
    for (int i = 0; i < e; ++i) p.arcs.push_back({pick(g, 0, p.nodes - 1), pick(g, 0, p.nodes - 1), pick(g, 1, 9), pick(g, 0, 6) == 0});
    const int s = pick(g, 0, 90), full = pick(g, 0, 4);
    for (int i = 0; i < s; ++i) p.targets.push_back({pick(g, 0, p.nodes - 1), pick(g, 1, 6), pick(g, 0, 4) >= full});
    return p;
}

std::vector<Scenario> namedScenarios() {
    std::vector<Scenario> v; std::mt19937 g(20260101);
    auto add = [&](const std::string& n, const std::string& preset, double occ, int pat, double blocked) {
        Lot lot = Lot::preset(preset);
        for (LotEdge& e : lot.edges) e.blocked = e.a < lot.entrances[0] && unit(g) < blocked;
        Scenario s; s.name = n; s.occupancy = occ; s.pattern = pat == 0 ? "rastgele" : "girişe yakın dolu";
        s.problem = makeProblem(lot, lot.entrances[0], occupancy(lot, lot.entrances[0], occ, pat, g));
        v.push_back(s);
    };
    add("Küçük, boş", "kucuk", 0.0, 0, 0);
    add("Küçük, %50 dolu", "kucuk", 0.5, 1, 0);
    add("Orta, boş", "orta", 0.0, 0, 0);
    add("Orta, %50 rastgele", "orta", 0.5, 0, 0);
    add("Orta, %90 dolu", "orta", 0.9, 1, 0);
    add("Orta, yollar kapalı", "orta", 0.6, 1, 0.2);
    add("Büyük, %30 dolu", "buyuk", 0.3, 1, 0);
    add("Büyük, %70 dolu", "buyuk", 0.7, 1, 0);
    add("Büyük, %97 dolu", "buyuk", 0.97, 1, 0);
    add("Büyük, tamamen dolu", "buyuk", 1.0, 0, 0);
    return v;
}
}  // namespace pf
