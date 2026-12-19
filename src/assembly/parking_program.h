// Park yeri secme algoritmasinin (Dijkstra + en yakin bos yer + rota) IR ifadesi.
#pragma once
#include "optimization/data_engine.h"
#include "ir.h"

namespace pf {
// Mod A: geleneksel veri duzenini okuyan program.
IrBuilder buildConventionalProgram(const DataImage& img);
// Mod B/C: gelismis veri duzenini okuyan, stratejiye gore bicimlenen program.
IrBuilder buildEnhancedProgram(const DataImage& img, const Strategy& s);
}  // namespace pf
