// Adim adim islemci simulatoru. Gosterilen her deger CPU::microStep() kaydindan gelir.
#pragma once
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "pipeline.h"

namespace pf {

class SimSession {
public:
    void loadRun(const RunResult& r);                              // park programi
    void loadSource(const std::string& source, bool enhanced);     // ogrencinin kendi assembly metni
    bool loaded() const { return cpu_ != nullptr; }
    void micro();                                                  // tek mikro islem
    void cycle();                                                  // bir saat dongusu
    void instruction();                                            // bir komut
    uint64_t run(uint64_t maxInstr);                               // kesme noktasi, HALT ya da sinira kadar
    void reset();
    void toggleBreakpoint(uint32_t index);
    std::string programJson() const;
    std::string stateJson() const;
    std::string memoryJson(long addr = -1) const;   // addr >= 0: o adresten baslayan 64 kelime de gonderilir
    const CPU& cpu() const { return *cpu_; }
private:
    void push(const MicroEvent& e);
    std::unique_ptr<CPU> cpu_;
    AssembledProgram prog_;
    std::vector<std::string> lines_;
    std::vector<int> lineOf_;
    std::vector<uint32_t> data_; uint32_t dataBase_ = 0;
    std::vector<Symbol> symbols_;
    std::vector<std::pair<std::string, int>> regs_;
    std::set<uint32_t> breaks_;
    std::vector<MicroEvent> events_;                               // son komutun mikro islemleri
    std::set<uint32_t> touched_;                                   // yuklemeden beri erisilen veri adresleri
    std::string title_;
    bool hitBreak_ = false;
};
void eventJson(class Json& j, const MicroEvent& e);
}  // namespace pf
