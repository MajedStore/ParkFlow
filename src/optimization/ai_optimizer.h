// Yapay zeka destekli strateji secici: olculmus calistirmalardan ogrenen karar agaci.
// Her yaprak, o bolgedeki egitim orneklerinde 8 stratejinin ortalama goreli maliyetini tutar.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "parking/problem.h"
#include "strategy.h"

namespace pf {

constexpr int FEATURE_COUNT = 8;
using Features = std::array<double, FEATURE_COUNT>;
using Costs = std::array<double, STRATEGY_COUNT>;      // strateji basina toplam dongu

const std::array<const char*, FEATURE_COUNT>& featureNames();
Features extractFeatures(const AllocationProblem& p);
// Stratejinin beklenen is buyuklugu: (taranacak tur sayisi) * (N+8) + S. Yaprak, dongu/is oranini ogrenir.
double workScale(const Features& f, int strategy);

struct Sample { Features x; Costs cost; };

struct TreeNode {
    int feature = -1;                  // -1: yaprak
    double threshold = 0;              // x[feature] <= threshold ise sol
    int left = -1, right = -1;
    int samples = 0;
    Costs rel{};                       // ortalama goreli maliyet (1.00 = her ornekte en iyi) -> SECIM bununla yapilir
    Costs score{};                     // dongu / workScale -> dongu TAHMINI bununla yapilir
};

struct AiDecision {
    Features features{};
    std::vector<std::string> path;     // izlenen karar yolu
    Costs expectedRel{};               // yapraktaki beklenen goreli maliyet (secim olcutu)
    Costs predicted{};                 // tahmini toplam dongu
    int leaf = -1;
    int ranked = 0, chosen = 0;        // modelin ilk tercihi / uygulanan strateji
    bool fallback = false;
    std::string fallbackReason;
    double featureMicros = 0, inferMicros = 0;
};

class DecisionTree {
public:
    void train(const std::vector<Sample>& data, int maxDepth, int minLeaf);
    int leafFor(const Features& x, std::vector<std::string>* path = nullptr) const;
    Costs predict(const Features& x) const;
    int choose(const Features& x) const;
    bool save(const std::string& file) const;
    bool load(const std::string& file);
    const std::vector<TreeNode>& nodes() const { return nodes_; }
    bool ready() const { return !nodes_.empty(); }
    int trainingSamples = 0;
    unsigned trainingSeed = 0;
    int bestStatic = 0;                // egitim kumesinde ortalamasi en iyi olan tek strateji
private:
    int build(const std::vector<Sample>& d, std::vector<int> idx, int depth, int minLeaf);
    std::vector<TreeNode> nodes_;
};

// Dogruluk kurallari: model karari bunlari asla gecersiz kilamaz. Bos dizge = uygun.
std::string ineligibleReason(const AllocationProblem& p, const Strategy& s);
// Modeli calistirir, uygun olmayan secimlerde siradaki uygun stratejiye, o da yoksa TAM-KELIME-X1'e doner.
AiDecision decideStrategy(const DecisionTree& tree, const AllocationProblem& p);
}  // namespace pf
