// ParkISA assembler: assembly metni -> 32 bit makine kodu.
#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "architecture/isa.h"

namespace pf {

struct AsmError : std::runtime_error {
    int line;
    AsmError(int l, const std::string& m) : std::runtime_error("satır " + std::to_string(l) + ": " + m), line(l) {}
};

struct AsmLine {                // kodlanmis her komut icin kaynak bilgisi
    std::string text;           // etiketsiz, yorumsuz komut metni
    std::string comment;
    std::vector<std::string> labels;
    int sourceLine = 0;
};

struct AssembledProgram {
    std::vector<uint32_t> words;
    std::vector<AsmLine> lines;                 // words ile ayni uzunlukta
    std::map<std::string, uint32_t> labels;     // etiket -> komut indeksi
};

AssembledProgram assemble(const std::string& source);   // hata: AsmError
}  // namespace pf
