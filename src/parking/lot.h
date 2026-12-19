// Otopark yerlesimi: dugumler, seritler, park yerleri ve cizim koordinatlari (metre).
#pragma once
#include <cstdint>
#include <random>
#include <string>
#include <vector>
#include "problem.h"

namespace pf {

enum class NodeKind { JUNCTION, LANE, ENTRANCE, EXIT };
struct LotNode { double x, y; NodeKind kind; };
struct LotEdge { int a, b, weight; bool blocked = false; };            // iki yonlu
struct LotSpace { int node, weight; double x, y; bool up; };           // up: seridin ustunde

struct Lot {
    std::string name;
    std::vector<LotNode> nodes;
    std::vector<LotEdge> edges;
    std::vector<LotSpace> spaces;
    std::vector<int> entrances, exits;
    // rows: serit sayisi, cols: serit basina dugum, perSide: dugumun bir yanindaki yer sayisi
    static Lot grid(const std::string& name, int rows, int cols, int perSide, int entranceCount);
    static Lot preset(const std::string& key);                         // kucuk | orta | buyuk
};

AllocationProblem makeProblem(const Lot& lot, int source, const std::vector<bool>& spaceFree);

// Egitim, degerlendirme ve testler icin tekrarlanabilir rastgele senaryo uretimi.
struct Scenario { std::string name; AllocationProblem problem; int rows = 0, cols = 0; double occupancy = 0; std::string pattern; };
Scenario randomScenario(std::mt19937& rng);
AllocationProblem randomGraphProblem(std::mt19937& rng);               // duzensiz, tek yonlu kenarlar icerebilir
std::vector<Scenario> namedScenarios();                                // raporda kullanilan sabit senaryolar
}  // namespace pf
