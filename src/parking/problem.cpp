#include "problem.h"
#include <algorithm>
#include <climits>
#include <queue>

namespace pf {

AllocationResult solveReference(const AllocationProblem& p) {
    std::vector<std::vector<const Arc*>> adj(size_t(p.nodes));
    for (const Arc& a : p.arcs) if (!a.blocked) adj[size_t(a.from)].push_back(&a);
    std::vector<int> dist(size_t(p.nodes), INT_MAX), prev(size_t(p.nodes), -1);
    using Item = std::pair<int, int>;                       // (mesafe, dugum)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    dist[size_t(p.source)] = 0; q.push({0, p.source});
    while (!q.empty()) {
        const auto [d, u] = q.top(); q.pop();
        if (d > dist[size_t(u)]) continue;
        for (const Arc* a : adj[size_t(u)]) {
            if (d + a->weight < dist[size_t(a->to)]) {
                dist[size_t(a->to)] = d + a->weight; prev[size_t(a->to)] = u;
                q.push({d + a->weight, a->to});
            }
        }
    }
    AllocationResult r; int best = INT_MAX;
    for (size_t s = 0; s < p.targets.size(); ++s) {         // esitlikte kucuk numarali yer kazanir
        const Target& t = p.targets[s];
        if (!t.free || dist[size_t(t.node)] == INT_MAX) continue;
        if (dist[size_t(t.node)] + t.weight < best) { best = dist[size_t(t.node)] + t.weight; r.target = int(s); }
    }
    if (r.target >= 0) {
        r.distance = best;
        for (int n = p.targets[size_t(r.target)].node; n >= 0; n = prev[size_t(n)]) r.route.push_back(n);
        std::reverse(r.route.begin(), r.route.end());
    }
    return r;
}

std::string validateResult(const AllocationProblem& p, const AllocationResult& r) {
    if (r.target < 0) return r.route.empty() ? "" : "hedef yok ama rota var";
    if (r.target >= int(p.targets.size())) return "geçersiz park yeri numarası";
    const Target& t = p.targets[size_t(r.target)];
    if (!t.free) return "seçilen yer boş değil";
    if (r.route.empty() || r.route.front() != p.source || r.route.back() != t.node) return "rota uçları hatalı";
    int len = t.weight;
    for (size_t i = 0; i + 1 < r.route.size(); ++i) {
        int best = INT_MAX;
        for (const Arc& a : p.arcs)
            if (!a.blocked && a.from == r.route[i] && a.to == r.route[i + 1]) best = std::min(best, a.weight);
        if (best == INT_MAX) return "rota kapalı ya da olmayan bir yoldan geçiyor";
        len += best;
    }
    return len == r.distance ? "" : "rota uzunluğu bildirilen mesafeyle uyuşmuyor";
}
}  // namespace pf
