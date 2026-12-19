// Islemciye verilecek park yeri secme problemi ve dogrulama amacli C++ referansi.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace pf {

struct Arc { int from, to, weight; bool blocked; };        // yonlu yol parcasi
struct Target { int node, weight; bool free; };            // park yeri: baglandigi dugum + giris mesafesi

struct AllocationProblem {
    int nodes = 0;
    int source = 0;
    std::vector<Arc> arcs;
    std::vector<Target> targets;
    // Dugum konumlari (istege bagli). Yalnizca AI ozniteligi icindir; yer secimine ve rotaya HICBIR etkisi yoktur.
    std::vector<std::pair<double, double>> pos;
};

struct AllocationResult {
    int target = -1;            // -1: ulasilabilir bos yer yok
    int distance = -1;
    std::vector<int> route;     // kaynak ... hedefin baglandigi dugum
    bool sameAs(const AllocationResult& o) const { return target == o.target && distance == o.distance; }
};

// Yalnizca DOGRULAMA icindir; uygulamada yer atamasi bu fonksiyonla yapilmaz.
AllocationResult solveReference(const AllocationProblem& p);
// Rotanin gercek, acik yollardan olustugunu ve uzunlugunun dogru oldugunu denetler. Bos dizge = gecerli.
std::string validateResult(const AllocationProblem& p, const AllocationResult& r);
}  // namespace pf
