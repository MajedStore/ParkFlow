// Veri yolunun temel donanim bloklari: ALU, yazmac obegi ve bellek.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "isa.h"

namespace pf {

struct Flags { bool Z = false, N = false, V = false; };

struct AluResult { uint32_t out; Flags flags; };

// Birlesimsel ALU. Bayraklar her islemde uretilir; durum yazmacina yazilip
// yazilmayacagina FlagWrite sinyali karar verir.
inline AluResult aluCompute(AluOp op, uint32_t a, uint32_t b) {
    uint32_t r = 0; bool v = false;
    switch (op) {
        case AluOp::ADD: r = a + b; v = (~(a ^ b) & (a ^ r)) >> 31; break;
        case AluOp::SUB: r = a - b; v = ((a ^ b) & (a ^ r)) >> 31; break;
        case AluOp::AND: r = a & b; break;
        case AluOp::OR: r = a | b; break;
        case AluOp::XOR: r = a ^ b; break;
        case AluOp::NOT: r = ~a; break;
        case AluOp::SHL: r = a << (b & 31); break;
        case AluOp::SHR: r = a >> (b & 31); break;
        case AluOp::PASSA: r = a; break;
        case AluOp::PASSB: r = b; break;
        case AluOp::BITX: r = (a >> (b & 31)) & 1u; break;
    }
    return {r, {r == 0, (r >> 31) != 0, v}};
}

// 16 x 32 bit, 2 okuma + 1 yazma kapisi. R0 daima 0 okunur, yazmalar yok sayilir.
class RegisterFile {
public:
    uint32_t read(int i) const { return i == 0 ? 0u : r_[size_t(i)]; }
    void write(int i, uint32_t v) { if (i != 0) r_[size_t(i)] = v; }
    void clear() { r_.fill(0); }
private:
    std::array<uint32_t, 16> r_{};
};

// Bayt adresli, little-endian, yalnizca 4'un katindan hizali kelime erisimi.
class Memory {
public:
    explicit Memory(uint32_t bytes = 0) : b_(bytes, 0) {}
    uint32_t size() const { return static_cast<uint32_t>(b_.size()); }
    bool check(uint32_t addr, std::string& err) const {
        if (addr & 3u) { err = "hizasız bellek adresi " + std::to_string(addr); return false; }
        if (addr + 4ull > b_.size()) { err = "bellek sınırı dışında adres " + std::to_string(addr); return false; }
        return true;
    }
    uint32_t peek(uint32_t a) const {
        return uint32_t(b_[a]) | uint32_t(b_[a + 1]) << 8 | uint32_t(b_[a + 2]) << 16 | uint32_t(b_[a + 3]) << 24;
    }
    void poke(uint32_t a, uint32_t v) {
        b_[a] = uint8_t(v); b_[a + 1] = uint8_t(v >> 8); b_[a + 2] = uint8_t(v >> 16); b_[a + 3] = uint8_t(v >> 24);
    }
    uint8_t byteAt(uint32_t a) const { return b_[a]; }
private:
    std::vector<uint8_t> b_;
};
}  // namespace pf
