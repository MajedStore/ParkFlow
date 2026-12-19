// Ogrenilmis komut optimizasyonu: Komut Motoru'nun belirlenimci gecislerinden SONRA, gercek bir
// odunlesim bulunan yerlerde (dongu acma katsayisi, dallanma yerlesimi) hangi esdeger donusumun
// uygulanacagini kucuk bir karar agaci secer. Adaylari ureten ve guvenligini denetleyen kod
// belirlenimcidir; model yalnizca gecerli adaylar arasindan secim yapar.
#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>
#include "assembly/ir.h"
#include "parking/problem.h"
#include "strategy.h"

namespace pf {

enum class SiteKind { LOOP, BRANCH };
enum class SitePolicy { NONE, FIXED, LEARNED };   // donusum yok | egitimden secilmis sabit kural | model

// Bolgenin algoritmadaki gorevi (etiket adlarindan belirlenir).
enum SiteRole { ROLE_INIT, ROLE_SCAN, ROLE_SPACES, ROLE_EDGES, ROLE_ROUTE, ROLE_WORDS, ROLE_OTHER, ROLE_COUNT };
const char* roleName(int role);

constexpr int MAX_CANDIDATES = 3;
int candidateCount(SiteKind k);                   // dongu: 1x/2x/4x acma, dallanma: satir ici/satir disi
const char* candidateName(SiteKind k, int c);
const char* candidateDesc(SiteKind k, int c);
constexpr int UID_COPY = 1000000;                 // acilmis kopyalarin uid farki (uid % UID_COPY = ozgun)

constexpr int SITE_FEATURES = 12;
using SiteFeatures = std::array<double, SITE_FEATURES>;
const std::array<const char*, SITE_FEATURES>& siteFeatureNames();

struct Site {
    SiteKind kind = SiteKind::LOOP;
    int role = ROLE_OTHER;
    int key = -1;                 // dongu: geri dallanma uid'i, dallanma: CBxx uid'i (calistirmalar arasi sabit)
    std::string label;            // okunabilir ad (ornek: "tara_govde", "yer_ileri")
    int bodyLen = 0;              // dongu govdesi ya da satir disina tasinacak blok uzunlugu
};

struct SiteContext {              // ozniteliklerin bolge disindaki kaynaklari (calistirmadan ONCE bilinir)
    const AllocationProblem* problem = nullptr;
    Strategy strategy;
    size_t inputWords = 0;        // islemciye aktarilan veri kelimesi
};

// Programdaki donusum yerleri, program sirasinda. Yalnizca ozgun (kopya olmayan) bolgeler dondurulur.
std::vector<Site> findSites(const std::vector<AsmInstr>& code);
// Adayi uygular. Aday 0 kodu degistirmez. Uygulanamazsa (guvenlik kosulu, bellek siniri) false doner ve kod degismez.
bool applyCandidate(std::vector<AsmInstr>& code, const Site& s, int candidate);
SiteFeatures siteFeatures(const Site& s, const std::vector<AsmInstr>& code, const SiteContext& c);

// ------------------------------------------------------------------ model
// Maliyet duyarli coklu cikisli karar agaci: her yaprak, adaylarin o bolgedeki egitim orneklerinde
// ortalama goreli maliyetini tutar (1.00 = her ornekte en iyi aday). Secim = yapraktaki en dusuk deger.
struct CostNode {
    int feature = -1;             // -1: yaprak
    double threshold = 0;
    int left = -1, right = -1, samples = 0;
    std::vector<double> rel;
};
class CostTree {
public:
    void train(const std::vector<SiteFeatures>& x, const std::vector<std::vector<double>>& rel, int maxDepth, int minLeaf);
    int leafFor(const SiteFeatures& x, std::vector<std::string>* path = nullptr) const;
    int choose(const SiteFeatures& x) const;
    const std::vector<CostNode>& nodes() const { return nodes_; }
    bool ready() const { return !nodes_.empty(); }
    int outputs = 0;
    void write(std::ostream& o) const;
    bool read(std::istream& in, int outputs);
private:
    int build(const std::vector<SiteFeatures>& x, const std::vector<std::vector<double>>& rel, std::vector<int> idx, int depth, int minLeaf);
    std::vector<CostNode> nodes_;
};

struct InstructionModel {
    CostTree loop, branch;
    // Guclu belirlenimci taban cizgisi: her (strateji, bolge turu, gorev) icin EGITIM verisinde ortalamasi en iyi olan sabit aday.
    std::array<std::array<std::array<int, ROLE_COUNT>, 2>, STRATEGY_COUNT> fixed{};
    int trainingRows = 0, trainingScenarios = 0;
    unsigned trainingSeed = 0;
    int loopDepth = 0, loopLeaf = 0, branchDepth = 0, branchLeaf = 0;
    bool ready() const { return loop.ready() && branch.ready(); }
    const CostTree& tree(SiteKind k) const { return k == SiteKind::LOOP ? loop : branch; }
    int fixedChoice(const Strategy& s, const Site& site) const { return fixed[size_t(s.id())][size_t(site.kind)][size_t(site.role)]; }
    bool save(const std::string& file) const;
    bool load(const std::string& file);
};

// Bir bolge icin verilen karar ve gerekcesi (arayuz bunu gosterir).
struct SiteDecision {
    Site site;
    SiteFeatures features{};
    std::vector<std::string> path;                // izlenen karar yolu
    std::vector<double> expectedRel;              // yapraktaki beklenen goreli maliyet (secim olcutu)
    int leaf = -1, leafSamples = 0;
    int chosen = 0, fixedChoice = 0;
    bool applied = false;                         // secilen aday gercekten uygulandi mi
    std::string note;                             // geri donus / uygulanamama nedeni
    std::vector<std::string> before;              // donusum oncesi bolge
    std::vector<std::vector<std::string>> candidates;   // her adayin urettigi bolge (gecersizse bos)
    std::vector<bool> valid;
    double inferUs = 0;
    uint64_t executions = 0;                      // calistirmadan sonra profilden (bolgenin ilk komutu)
};

// Dongu bolgeleri program sirasiyla, sonra dallanma bolgeleri karara baglanir. Her karar, onceki kararlarla
// degismis program boyutunu oznitelik olarak gorur. policy=LEARNED ve model yoksa FIXED, o da yoksa NONE uygulanir.
std::vector<AsmInstr> optimizeSites(const std::vector<AsmInstr>& code, const SiteContext& ctx, const InstructionModel* model,
                                    SitePolicy policy, std::vector<SiteDecision>* log, SitePolicy* used = nullptr);
// Her bolge icin sabit secim (ornegin olcumle bulunan en iyi) uygular.
std::vector<AsmInstr> applyChoices(const std::vector<AsmInstr>& code, const std::vector<Site>& sites, const std::vector<int>& choice);
}  // namespace pf
