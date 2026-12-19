#include "data_engine.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace pf {
namespace {

class ImageBuilder {
public:
    ImageBuilder(uint32_t base, std::string name) { img_.base = base; img_.layoutName = std::move(name); t0_ = std::chrono::steady_clock::now(); }
    void input(const std::string& name, const std::vector<uint32_t>& v, const std::string& desc) {
        img_.symbols.push_back({name, next(), uint32_t(v.size()), true, desc});
        img_.words.insert(img_.words.end(), v.begin(), v.end());
        img_.totalWords = uint32_t(img_.words.size());
        img_.prepOps += v.size();
    }
    void work(const std::string& name, size_t words, const std::string& desc) {   // aktarilmaz
        img_.symbols.push_back({name, next(), uint32_t(words), false, desc});
        img_.totalWords += uint32_t(words);
    }
    void ops(size_t n) { img_.prepOps += n; }
    DataImage finish(int scanNodes) {
        img_.scanNodes = scanNodes;
        img_.prepMicros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0_).count();
        return std::move(img_);
    }
private:
    uint32_t next() const { return img_.base + img_.totalWords * 4; }
    DataImage img_;
    std::chrono::steady_clock::time_point t0_;
};

// anahtar[i] degerlerine gore sayma siralamasi: CSR baslangic dizisi + siralama.
std::vector<uint32_t> csrOffsets(int nodes, const std::vector<int>& key, std::vector<int>& order) {
    std::vector<uint32_t> start(size_t(nodes) + 1, 0);
    for (int k : key) ++start[size_t(k) + 1];
    for (size_t i = 1; i < start.size(); ++i) start[i] += start[i - 1];
    std::vector<uint32_t> cur(start.begin(), start.end() - 1);
    order.assign(key.size(), 0);
    for (size_t i = 0; i < key.size(); ++i) order[cur[size_t(key[i])]++] = int(i);
    return start;
}
std::vector<int> arcKeys(const AllocationProblem& p) {
    std::vector<int> k; k.reserve(p.arcs.size());
    for (const Arc& a : p.arcs) k.push_back(a.from);
    return k;
}
void addWorkAreas(ImageBuilder& b, size_t scanNodes, size_t nodes) {
    b.work("dist", scanNodes, "Dijkstra mesafe dizisi (işlemci ilkler)");
    b.work("vis", scanNodes, "Kesinleşmiş düğüm işaretleri");
    b.work("prev", nodes, "Rota için önceki düğüm");
    b.work("OUT", 4, "Sonuç: yer, mesafe, rota uzunluğu, kesinleşen düğüm sayısı");
    b.work("path", nodes, "Hedeften kaynağa rota");
}
}  // namespace

const Symbol& DataImage::sym(const std::string& n) const {
    for (const Symbol& s : symbols) if (s.name == n) return s;
    throw std::runtime_error("bellek sembolü yok: " + n);
}

void DataEngine::checkProblem(const AllocationProblem& p) {
    if (p.nodes < 1 || p.nodes > MAX_NODES) throw std::runtime_error("düğüm sayısı desteklenen aralıkta değil");
    if (p.source < 0 || p.source >= p.nodes) throw std::runtime_error("geçersiz kaynak düğüm");
    if (p.targets.size() > size_t(MAX_TARGETS)) throw std::runtime_error("en fazla 1024 park yeri desteklenir");
    long long total = 0;
    for (const Arc& a : p.arcs) {
        if (a.from < 0 || a.from >= p.nodes || a.to < 0 || a.to >= p.nodes) throw std::runtime_error("geçersiz kenar");
        if (a.weight < 1 || a.weight > 32767) throw std::runtime_error("kenar ağırlığı 1-32767 aralığında olmalı");
        total += a.weight;
    }
    int maxT = 0;
    for (const Target& t : p.targets) {
        if (t.node < 0 || t.node >= p.nodes) throw std::runtime_error("park yeri geçersiz düğüme bağlı");
        if (t.weight < 0 || t.weight > 32767) throw std::runtime_error("giriş mesafesi 0-32767 aralığında olmalı");
        if (t.weight > maxT) maxT = t.weight;
    }
    if (total + maxT >= INF_DIST) throw std::runtime_error("toplam yol uzunluğu 17 bit mesafe sınırını aşıyor");
    const uint64_t need = conventionalWords(p), have = (DMEM_BYTES - UNIFIED_DATA_BASE) / 4;
    if (need > have)
        throw std::runtime_error("problem işlemci veri belleğine sığmıyor: " + std::to_string(need) + " kelime gerekir, " + std::to_string(have) + " kelime var");
}

uint64_t DataEngine::conventionalWords(const AllocationProblem& p) {
    const uint64_t n = uint64_t(p.nodes), e = p.arcs.size(), s = p.targets.size();
    return 3 + (n + 1) + 3 * e + 3 * s + 4 * n + 4;          // PARAM, adjStart, 3 kenar dizisi, 3 yer dizisi, dist/vis/prev/path, OUT
}

void DataEngine::checkFits(const DataImage& img, const CpuConfig& cpu) {
    const uint64_t end = uint64_t(img.base) + uint64_t(img.totalWords) * 4;
    const uint64_t limit = std::min<uint64_t>(DMEM_BYTES, uint64_t(IMM18_MAX) + 1);
    if (end > limit) throw std::runtime_error("veri görüntüsü belleğe sığmıyor: bitiş adresi " + std::to_string(end) + " > " + std::to_string(limit));
    if (!cpu.harvard && img.base < UNIFIED_DATA_BASE) throw std::runtime_error("tümleşik bellekte veri program alanıyla çakışıyor");
}

DataImage DataEngine::conventional(const AllocationProblem& p, uint32_t base) {
    ImageBuilder b(base, "Geleneksel (alan başına ayrı kelime dizisi)");
    b.input("PARAM", {uint32_t(p.nodes), uint32_t(p.targets.size()), uint32_t(p.source)}, "Düğüm sayısı, yer sayısı, kaynak düğüm");
    std::vector<int> order;
    b.input("adjStart", csrOffsets(p.nodes, arcKeys(p), order), "Düğümün ilk kenarının indeksi (CSR)");
    b.ops(p.arcs.size() * 2);
    std::vector<uint32_t> to, w, blk;
    for (int i : order) { const Arc& a = p.arcs[size_t(i)]; to.push_back(uint32_t(a.to)); w.push_back(uint32_t(a.weight)); blk.push_back(a.blocked); }
    b.input("edgeTo", to, "Kenarın vardığı düğüm");
    b.input("edgeW", w, "Kenar uzunluğu (m)");
    b.input("edgeBlk", blk, "Kenar kapalı mı (1=kapalı)");
    std::vector<uint32_t> node, sw, occ;
    for (const Target& t : p.targets) { node.push_back(uint32_t(t.node)); sw.push_back(uint32_t(t.weight)); occ.push_back(!t.free); }
    b.input("spNode", node, "Park yerinin bağlı olduğu düğüm");
    b.input("spW", sw, "Düğümden yere giriş mesafesi");
    b.input("occ", occ, "Doluluk: yer başına bir kelime (0=boş)");
    addWorkAreas(b, size_t(p.nodes), size_t(p.nodes));
    return b.finish(p.nodes);
}

DataImage DataEngine::enhanced(const AllocationProblem& p, uint32_t base, const Strategy& s) {
    const bool bounded = s.search == Search::BOUNDED;
    ImageBuilder b(base, std::string("Gelişmiş: paketli kenar + ") + (s.occ == OccLayout::BIT ? "bit paketli doluluk" : "kelime doluluk") +
                             (bounded ? ", düğüme göre sıralı yerler" : ""));
    const int scan = s.unroll4 ? (p.nodes + 3) / 4 * 4 : p.nodes;   // 4'un katina dolgu
    b.input("PARAM", {uint32_t(scan), uint32_t(p.targets.size()), uint32_t(p.source)}, "Taranacak düğüm sayısı (dolgu dahil), yer sayısı, kaynak");
    std::vector<int> order;
    b.input("adjStart", csrOffsets(p.nodes, arcKeys(p), order), "Düğümün ilk kenarının indeksi (CSR)");
    b.ops(p.arcs.size() * 2);
    std::vector<uint32_t> edge;
    for (int i : order) { const Arc& a = p.arcs[size_t(i)]; edge.push_back(a.blocked ? 0u : uint32_t(a.weight) << 16 | uint32_t(a.to)); }
    b.input("edge", edge, "Paketli kenar: [31:16] uzunluk (0=kapalı), [15:0] hedef düğüm");

    // SINIRLI aramada yerler baglandiklari dugume gore siralanir (kararli siralama: numara sirasi korunur).
    std::vector<int> pos(p.targets.size());
    if (bounded) {
        std::vector<int> keys;
        for (const Target& t : p.targets) keys.push_back(t.node);
        b.input("spStart", csrOffsets(p.nodes, keys, pos), "Düğüme bağlı ilk yerin sırası");
        b.ops(p.targets.size() * 2);
    } else {
        for (size_t i = 0; i < pos.size(); ++i) pos[i] = int(i);
    }
    std::vector<uint32_t> info;
    for (int i : pos) {
        const Target& t = p.targets[size_t(i)];
        info.push_back(bounded ? uint32_t(t.weight) << SID_BITS | uint32_t(i) : uint32_t(t.weight) << 16 | uint32_t(t.node));
    }
    b.input("spInfo", info, bounded ? "Anahtara hazır yer: [31:10] giriş mesafesi, [9:0] yer no" : "Paketli yer: [31:16] giriş mesafesi, [15:0] düğüm");
    if (s.occ == OccLayout::BIT) {
        std::vector<uint32_t> bits((p.targets.size() + 31) / 32, 0);
        for (size_t k = 0; k < pos.size(); ++k) if (p.targets[size_t(pos[k])].free) bits[k / 32] |= 1u << (k % 32);
        b.ops(p.targets.size());
        b.input("freeBits", bits, "Boş yer bit haritası: 32 yer/kelime (1=boş)");
    } else {
        std::vector<uint32_t> occ;
        for (int i : pos) occ.push_back(!p.targets[size_t(i)].free);
        b.input("occ", occ, "Doluluk: yer başına bir kelime (0=boş)");
    }
    addWorkAreas(b, size_t(scan), size_t(p.nodes));
    return b.finish(scan);
}
}  // namespace pf
