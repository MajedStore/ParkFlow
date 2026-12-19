// Uygulamanin kullandigi iki egitilmis model: program/veri stratejisi secici ve komut duzeyi optimizasyon modeli.
#pragma once
#include <string>
#include "ai_optimizer.h"
#include "learned_optimizer.h"

namespace pf {
struct Models {
    DecisionTree strategy;          // models/strategy_tree.txt
    InstructionModel instr;         // models/instruction_model.txt
    // Iki dosyayi yukler; eksik ya da bozuk dosya icin uyari metni dondurur (bos = sorun yok).
    std::string load(const std::string& root) {
        std::string w;
        if (!strategy.load(root + "/models/strategy_tree.txt")) w += "models/strategy_tree.txt okunamadı: Mod C strateji seçiminde güvenli varsayılana döner. ";
        if (!instr.load(root + "/models/instruction_model.txt")) w += "models/instruction_model.txt okunamadı: öğrenilmiş komut optimizasyonu devre dışı kalır. ";
        return w;
    }
};
}  // namespace pf
