// Kucuk test cercevesi: TEST(grup, ad) { CHECK(kosul); EQ(gercek, beklenen); }
#pragma once
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <vector>
#include "architecture/cpu.h"
#include "assembly/assembler.h"
#include "optimization/ai_optimizer.h"

inline long checks = 0, failedChecks = 0;
inline bool testOk = true;
inline const char* lastFile = ""; inline int lastLine = 0;      // son denetim: zaman asiminda tanilama icin
#define CHECK(c) do { ++checks; lastFile = __FILE__; lastLine = __LINE__; if (!(c)) { ++failedChecks; testOk = false; if (failedChecks < 40) std::printf("    BASARISIZ %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define EQ(a, b) do { ++checks; lastFile = __FILE__; lastLine = __LINE__; const auto x_ = (a); const auto y_ = (b); if (!(x_ == y_)) { ++failedChecks; testOk = false; \
    if (failedChecks < 40) std::cout << "    BASARISIZ " << __FILE__ << ":" << __LINE__ << "  " #a " = " << x_ << ", beklenen " << y_ << "\n"; } } while (0)

// Her testin bir sure butcesi vardir (saniye). Butce asilirsa test calistirici beklemez: testin adini,
// son denetimin yerini yazar ve 3 cikis koduyla sonlanir (zaman asimi = islevsel yakalama DEGILDIR).
constexpr int DEFAULT_BUDGET_S = 120;
struct Test { const char* group; const char* name; std::function<void()> fn; int budget; };
std::vector<Test>& allTests();
struct Registrar { Registrar(const char* g, const char* n, std::function<void()> f, int b = DEFAULT_BUDGET_S) { allTests().push_back({g, n, f, b}); } };
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define TEST(g, n) static void CAT(t_, __LINE__)(); static Registrar CAT(r_, __LINE__)(g, n, CAT(t_, __LINE__)); static void CAT(t_, __LINE__)()
#define TEST_BUDGET(g, n, sec) static void CAT(t_, __LINE__)(); static Registrar CAT(r_, __LINE__)(g, n, CAT(t_, __LINE__), sec); static void CAT(t_, __LINE__)()

inline pf::CPU runAsm(const std::string& src, pf::CpuConfig c = pf::CpuConfig::enhanced()) {
    pf::CPU cpu(c); cpu.loadProgram(pf::assemble(src).words); cpu.run(100000); return cpu;
}
inline int R(const pf::CPU& c, int i) { return int32_t(c.reg(i)); }
inline bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }
#include "optimization/models.h"
const pf::DecisionTree& model();      // models/strategy_tree.txt
const pf::Models& models();          // models/strategy_tree.txt + models/instruction_model.txt
