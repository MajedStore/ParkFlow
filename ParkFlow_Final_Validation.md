# ParkFlow — Final Validation Report

Date: 2026-12-16. Platform: Windows 11, MinGW-w64 g++ (C++17), 12 logical cores. Every number below was recomputed from scratch on the final code: models retrained with `build\parkflow.exe train`, benchmark rerun with `build\parkflow.exe bench`, the test suite and mutation script rerun. The older figures (2.29× / 2.12× / 1.008× / 4.90×, 51 tests, 40/45 mutants) are superseded and were not used as targets.

The previous audit (`ParkFlow_Audit_Report.md`) is kept unchanged.

## 1. Summary of corrections

| # | Issue (from the audit / course feedback) | Correction |
|---|---|---|
| 1 | AI only chose among 8 whole-program strategies; it did not take part in assembly transformation | New **learned assembly transformation** stage (`learned_optimizer.*`): after the deterministic passes, every innermost loop gets 1×/2×/4× unroll candidates and every short forward-branch block gets inline/out-of-line candidates; a cost-sensitive tree trained on real ParkISA runs picks the candidate. Deterministic, always-profitable passes stay rules |
| 2 | No fair baseline for the AI | **FIXED** policy table, learned on the training set only (best candidate per strategy × site kind × role); configs C (fixed rule) and D (learned) differ only in this decision |
| 3 | Train/test overlap possible; old test tolerated overlap | Canonical scenario **fingerprints** (FNV-1a over graph, source, sorted arcs, spaces; drawing positions excluded); sequential generation of train/valid/test (seeds 1001/2002/3003) rejecting duplicate fingerprints and duplicate measurement rows; strict test over the CSV files |
| 4 | Mutants surviving: BGE/CBGE overflow, load cost, AI features (+ golden inference), SIM-2, SIM-4 | New tests in `tests/test_final.cpp` (overflow pairs with INT32_MIN/MAX; `loadCycles` on unequal sizes; hand-computed feature vectors; golden decision table; one FETCH per instruction; non-zero stage cost and steps == cycles) |
| 5 | Footprint not validated before execution | `DataEngine::checkProblem` rejects problems whose full memory footprint does not fit, **before** feature extraction; `checkFits` validates each built image |
| 6 | Model loading not robust | Strict parsers: both model files are rejected on a wrong header/version/feature or output count, a missing value, or a child index that does not point forward and in range (no cycles possible); the instruction model also rejects non-finite or non-positive costs. A rejected or missing file falls back safely (conventional strategy; fixed rule / no transformation) |
| 7 | Failed optimized executions not counted | `chargeFailedAttempt`: if Mode C's attempt faults and falls back, its cycles (+ load) are added to the reported total (`failedCycles`) |
| 8 | Tests could hang; harness reliability | Per-test budgets (`TEST_BUDGET`, default 120 s) with a watchdog that prints the test name and the last check's file:line and exits with code 3; test filter argument |
| 9 | Mutation runs not reproducible | `tools/mutation_test.py`: copies the project to a temp folder, applies one exact replacement per mutant, compiles with -O1, runs the suite; TIMEOUT is reported separately and never counted as caught |
| 10 | Simulator: stale ALU inputs shown; LDI showed port A as used | `Signals::aluSrcAUsed/aluSrcBUsed`; unused ALU inputs are 0 in the event and shown as "–" |
| 11 | Memory inspector could not show 0x2000 in Enhanced | `/api/sim/memory?addr=` returns a 64-word window at any aligned address plus the set of touched addresses; default view 0x2000 |
| 12 | Docs D1–D9 | D1 `assign`→`allocate`; D2 both `spInfo` encodings; D3 the split criterion's variance term; D4 dataset separation claims; D5 mutation numbers from the script; D6 reroute re-allocates; D7 headline numbers; D8/D9 simulator and memory examples — see §12 |
| 13 | Comparison not decomposed | A–F configurations on 500 unseen scenarios, pairwise W/T/L, worst case, gap to oracle, ladder decomposition, pass ablation, host time separated |

## 2. Changed files

**New:** `src/optimization/learned_optimizer.h`, `src/optimization/learned_optimizer.cpp`, `src/optimization/models.h`, `tests/test_final.cpp`, `tools/mutation_test.py`, `ParkFlow_Final_Validation.md`, `data/mutation_results.json`, `data/instr_training.csv`, `data/instr_validation.csv`, `data/instr_test.csv`, `data/controlled_test.csv`, `models/instruction_model.txt`, `models/instruction_evaluation.json`.

**Modified (source):** `src/architecture/control_unit.h/.cpp`, `src/architecture/cpu.cpp`, `src/benchmark/benchmark.h/.cpp` (rewritten), `src/main.cpp`, `src/optimization/data_engine.h/.cpp`, `src/parking/parking_system.h/.cpp`, `src/server/api.h/.cpp`, `src/simulation/pipeline.h/.cpp`, `src/simulation/sim_session.h/.cpp`, `tests/test_framework.h`, `tests/tests.cpp`, `build.bat`, `test.bat`, `Makefile`.

**Modified (UI):** `web/js/academic.js` (AI page), `web/js/perf.js` (A–F comparison), `web/js/sim.js` (memory inspector).

**Modified (docs):** `README.md`, `docs/ACADEMIC_REPORT_TR.md`, `docs/AI_OPTIMIZATION.md`, `docs/ARCHITECTURE.md`, `docs/BENCHMARK_RESULTS.md`, `docs/DATA_AND_INSTRUCTION_FLOW.md`, `docs/INSTRUCTION_SET.md`, `docs/PROJECT_OVERVIEW.md`, `docs/REQUIREMENTS_COMPLIANCE.md`, `docs/STUDENT_GUIDE_TR.md`.

**Regenerated:** `models/strategy_tree.txt`, `models/evaluation.json`, `data/training.csv`, `data/validation.csv`, `data/test.csv` (fingerprint column added), `data/benchmark.json`.

Unchanged: ISA (32-bit format, 16 registers, 24 base + 8 custom instructions), CPU, assembler, program generator, Dijkstra, reference solver, deterministic passes, parking UI.

## 3. How the learned optimizer works

Pipeline inside the Instruction Engine (Enhanced only):

```
IR → lowerToBase → 7 deterministic passes → findSites → for each site in order:
        candidates (deterministic, validity-checked) → 12 features (pre-execution)
        → CostTree leaf → expected relative cost per candidate → cheapest VALID candidate → apply
     → assemble → CPU
```

| Decision | Who decides | Why |
|---|---|---|
| Strategy (search × occupancy layout × scan unroll) | learned tree (`DecisionTree`, 8 features) | best strategy varies by scenario |
| Loop unroll factor 1×/2×/4× (innermost single-entry loops) | **learned** `CostTree` (12 features) | fewer branches vs. bigger code; Harvard load = max(code, data) makes it scenario-dependent |
| Short forward block inline vs. out-of-line | **learned** `CostTree` | taken-branch cost vs. extra JMP; depends on branch bias |
| CMIN, LDX/STX, BTEST, CMP+Bxx fusion, loop inversion | rule | always profitable when the safety condition holds |
| REDUNDANT, DEAD | rule (general-purpose) | never fire on the parking program; kept and tested for hand-written programs |
| Dependency / liveness / branch-target / memory-limit safety, strategy eligibility | rule | the model cannot override them; an invalid candidate is never selected |

**Features (site):** role (init, min-node scan, space scan, edge relax, path, occupancy word, other), body length, **load slack = data words − current code words**, input words, N, S, E/N, free ratio, blocked ratio, search-depth estimate, bounded search, X4 scan. All are known before execution and recomputed after each applied site.

**Model:** one cost-sensitive CART per site kind. Each leaf stores the mean relative cost (candidate total ÷ best candidate total) per candidate; the split minimizes the summed leaf cost of the best single candidate. Depth and min-leaf were chosen on the validation set (loop: depth 4, leaf 100, 17 nodes; branch: 1 node).

**Training rows:** for every training scenario and every eligible strategy, sites are processed in inference order; each candidate is **executed** on the current program (earlier sites already carry their measured-best candidate), checked against the reference solver and the validity checks. Faulty or non-equivalent candidates are rejected (0 in this run); infeasible candidates get relative cost 2.0.

**Design revision after seeing test results (disclosed).** The first version measured each site in isolation on an otherwise untransformed program and used "code size" as a feature. On the controlled test it was slightly *worse* than the fixed rule (C→D 0.99934×), because it could not see that several unrolls together push the code past the data size and increase Harvard load time. Measurement was made sequential and the code-size feature was replaced by load slack; the fixed rule was relearned from the same new training data, so the comparison remains like-for-like. No other change was made after looking at test-set results.

## 4. Real before/after assembly (AI-selected transformation)

Scenario "Orta, %90 dolu" (28 nodes, 72 spaces), strategy `SINIRLI-KELIME-X4`, site `yerler_govde` (space-scan loop). After the deterministic passes:

```
yerler_govde:
    LDX  R11, [R9*4+764]
    CBNE R11, R0, yer_ileri
    LDX  R11, [R9*4+476]
    ADD  R11, R12, R11
    CMIN R7, R11, R8, R5
min4:
yer_ileri:
    ADDI R9, R9, 1
    CBLT R9, R10, yerler_govde
```

Features: role = space scan, body 6, **load slack 97**, input 263 words, N 28, S 72, E/N 2.07, free 0.097, blocked 0, depth 0.82, bounded 1, X4 1. Decision path: `load slack = 97 > 18.5` → leaf of 54,041 training samples. Expected relative cost: 1× 1.00623, 2× 1.00210, **4× 1.00011** → model picks 4×; the fixed rule picks 2×.

Chosen (4×; copies k1–k3 renamed, inverted exit check between copies):

```
yerler_govde:
    LDX  R11, [R9*4+764]
    CBNE R11, R0, yer_ileri
    LDX  R11, [R9*4+476]
    ADD  R11, R12, R11
    CMIN R7, R11, R8, R5
min4:
yer_ileri:
    ADDI R9, R9, 1
    CBGE R9, R10, yerler_govde_cikis
yerler_govde_k1:
    LDX  R11, [R9*4+764]
    CBNE R11, R0, yer_ileri_k1
    LDX  R11, [R9*4+476]
    ADD  R11, R12, R11
    CMIN R7, R11, R8, R5
min4_k1:
yer_ileri_k1:
    ADDI R9, R9, 1
    CBGE R9, R10, yerler_govde_cikis
yerler_govde_k2:
    ... (same, _k2 labels)
    CBGE R9, R10, yerler_govde_cikis
yerler_govde_k3:
    ... (same, _k3 labels)
yer_ileri_k3:
    ADDI R9, R9, 1
    CBLT R9, R10, yerler_govde
```

Measured effect of this site alone (others untransformed): 1× 13,965 / 2× 13,933 / **4× 13,917** total cycles; load stays 263 cycles in all three (code 91→112 words stays below 263 data words). With all of the model's site decisions the scenario runs in **13,716** cycles vs **13,825** with the fixed rule (config C) — 0.8 % fewer.

Honest counter-example in the same scenario: moving the `yer_ileri` block out of line measures 13,911 in isolation (a small gain), but the branch model is a single leaf and always keeps blocks inline.

## 5. Training and dataset verification

| Split | Seed | Scenarios | Unique fingerprints | Strategy rows | Site rows |
|---|---:|---:|---:|---:|---:|
| train | 1001 | 2000 | 2000 | 2000 × 8 strategies | 156,000 |
| validation | 2002 | 500 | 500 | 500 × 8 | 39,000 |
| test | 3003 | 500 | 500 | 500 × 8 | 39,000 |

- Fingerprint overlap train∩valid, train∩test, valid∩test: **0 / 0 / 0**. Identical measurement rows train∩test: **0**.
- Rejected during generation: 33 duplicate fingerprints, 12 duplicate rows.
- 4 test scenarios share an identical *feature vector* with a training scenario (different graphs that summarize identically). These are not duplicates and were kept; reported for transparency.
- Rejected candidates (faulty or result ≠ reference): 0 of all measured.
- Hyper-parameters chosen on validation only; test used only for the reported numbers.
- Strict tests (`test_final.cpp`): CSV sizes 2000/500/500; no fingerprint in two files; the first 40 training fingerprints regenerate from seed 1001; every `instr_*.csv` row's fingerprint belongs to its own split; fingerprint invariant to arc order and drawing position.
- Reproduce: `build\parkflow.exe train` (≈ 70 s), then `build\parkflow.exe bench` (≈ 25 s).

**Strategy selector (test):** exact-best 81.0 %, within 2 % 91.0 %, relative cost model **1.0050** vs best static 1.0259 vs Mode B strategy 2.9083; better/same/worse than best static 257/197/46; cycle-prediction MAPE 23.6 %. Train: accuracy 77.5 %, relative cost 1.0059 (no sign of over-fitting).

**Instruction model (test):**

| Kind | Rows | Picks best | Model | Fixed rule | No transform | vs fixed: better/same/worse |
|---|---:|---:|---:|---:|---:|---:|
| Loop unroll | 21,000 | 88.0 % | **1.00022** | 1.00078 | 1.00464 | 8,857 / 10,492 / 1,651 |
| Branch layout | 18,000 | 92.3 % | 1.00023 | 1.00023 | 1.00023 | 0 / 18,000 / 0 |

Per role (loop, test, relative cost model / fixed / none): init 1.00008 / 1.00037 / 1.00280; min-node scan 1.00043 / 1.00151 / 1.01658; space scan 1.00020 / 1.00093 / 1.00218; edge relax 1.00043 / 1.00119 / 1.00279; path 1.00002 / 1.00010 / 1.00010. Train loop: 1.00021 vs 1.00087 (same gap as test).

The branch tree stayed a single leaf at every depth on the validation grid: outlining is better at 7.7 % of sites, but no feature region where it wins on average was found. This decision was tried as a learnable trade-off and **produced no gain**.

## 6. Critical comparison C vs D

C and D share the architecture, strategy (`SINIRLI-KELIME-X4`, or the nearest eligible), data layout, memory and the seven deterministic passes; only the loop/branch decisions differ (fixed rule vs learned model). 500 unseen test scenarios, total cycles (CPU + load), all results correct:

| Metric | Value |
|---|---:|
| Geometric mean speed-up C→D | **1.0030×** |
| Arithmetic mean of ratios | 1.0030× |
| Median | 1.0037× |
| Ratio of totals | 1.0043× |
| Wins / ties / losses | 411 / 8 / 81 |
| Worst case | 0.951× (12 nodes, 36 spaces: 784 → 824 cycles) |
| Best case | 1.036× |
| Mean total cycles C / D | 8,556 / 8,520 |
| Mean load cycles C / D | 361 / 359 |
| Mean static instructions C / D | 142 / 199 |
| Gap to oracle F: C→F / D→F | 1.0342× / 1.0311× |
| Model inference per scenario (host) | 31 µs |

**Interpretation.** The learned decisions give a real but small gain (0.30 %), closing about a tenth of the 3.4 % gap between the fixed rule and the offline oracle. Losses concentrate in small lots: early sites see a large load slack and unroll 4×; together the unrolls push code past the data size, increasing load cycles. Decisions are greedy per site.

## 7. Contribution decomposition (500 test scenarios, geometric mean total cycles)

| Step | Contribution type | Step | vs A |
|---|---|---:|---:|
| A: ParkISA Base | baseline | — | 1.000× |
| + prefetch (unified memory) | architectural | 1.282× | 1.282× |
| + split I/D memories | architectural | 1.013× | 1.299× |
| + custom instructions & 7 passes | instruction transformation | 1.726× | 2.243× |
| + Data Engine layout (`TAM-BIT-X1`) | data representation | 1.011× | 2.267× |
| + fixed loop/branch rule = **B** | instruction transformation | 1.034× | 2.343× |
| + best static strategy = **C** | algorithmic (early-stopping search) + layout | 2.766× | 6.481× |
| + learned instruction decisions = **D** | learned | 1.003× | 6.501× |
| + adaptive strategy selector = **E** (UI Mode C) | learned | 1.021× | 6.634× |
| F: offline oracle | upper bound | 1.010× | ≈ 6.70× |

- Architectural ≈ 1.30×; instruction transformation ≈ 1.79×; data layout ≈ 1.01× in CPU cycles (its effect is mainly on transferred bytes).
- The largest single factor (2.77×) is **algorithmic**: the bounded search does less work. It is not a hardware speed-up and would also help the Base CPU.
- Learned contributions: 0.3 % (instruction decisions) + 2.1 % (strategy selection).

All pairwise results (500 test scenarios):

| Pair | Geo | Mean | Median | W/T/L | Worst | Best |
|---|---:|---:|---:|---:|---:|---:|
| A→B | 2.3433 | 2.3479 | 2.3351 | 500/0/0 | 2.031 | 4.589 |
| B→C | 2.7658 | 3.7691 | 2.5197 | 459/0/41 | 0.807 | 24.803 |
| C→D | 1.0030 | 1.0030 | 1.0037 | 411/8/81 | 0.951 | 1.036 |
| D→E | 1.0205 | 1.0214 | 1.0000 | 236/198/66 | 0.943 | 1.243 |
| C→E | 1.0236 | 1.0246 | 1.0064 | 387/6/107 | 0.945 | 1.255 |
| A→E | 6.6338 | 9.0027 | 5.9087 | 500/0/0 | 2.315 | 61.950 |
| E→F | 1.0103 | 1.0105 | 1.0024 | 386/114/0 | 1.000 | 1.101 |

## 8. Benchmarks (10 named scenarios)

| Scenario | A | B | C | D | E | F |
|---|---:|---:|---:|---:|---:|---:|
| Küçük, boş | 13,468 | 5,922 | 1,831 | 1,869 | 1,869 | 1,765 |
| Küçük, %50 dolu | 12,957 | 5,673 | 3,752 | 3,785 | 3,785 | 3,651 |
| Orta, boş | 41,275 | 17,691 | 2,843 | 2,830 | 2,801 | 2,798 |
| Orta, %50 rastgele | 39,943 | 17,043 | 2,835 | 2,822 | 2,793 | 2,790 |
| Orta, %90 dolu | 39,013 | 16,063 | 13,825 | 13,716 | 13,716 | 13,662 |
| Orta, yollar kapalı | 27,885 | 11,394 | 9,413 | 9,343 | 9,531 | 9,327 |
| Büyük, %30 dolu | 176,282 | 74,607 | 23,651 | 23,517 | 23,517 | 23,482 |
| Büyük, %70 dolu | 173,257 | 71,557 | 48,456 | 48,163 | 48,163 | 48,047 |
| Büyük, %97 dolu | 171,440 | 69,624 | 62,875 | 62,469 | 62,565 | 62,282 |
| Büyük, tamamen dolu | 170,815 | 68,680 | 65,964 | 65,544 | 61,637 | 61,637 |

Geometric mean: A→B 2.383×, B→C 2.061×, C→D 1.0020×, D→E 1.0061×, A→E 4.951×, E→F 1.013×. D is slower than C in both small scenarios (load 142 → 184 cycles).

Pass ablation (Mode B, CPU cycles, 10 scenarios): removing CB fusion +40.6 %, LDX/STX +28.0 %, loop inversion +15.4 %, CMIN +3.4 %, BTEST +0.9 %, REDUNDANT 0, DEAD 0.

Host time (µs, mean over the 500 test scenarios, noisy, not simulated cycles): end-to-end A 3,764 / B 4,337 / C 2,783 / D 3,753 / E 3,852; site decisions (candidates, validity, explanation text) 1,300–2,084, of which model inference 21–31; strategy selector 12.

Simulated cycles are **not** hardware performance: custom instructions may lengthen the clock period (e.g. scaled-index adder path, CMIN's second write port); area, power and clock period are not modelled.

## 9. Test results

Clean build with `build.bat` (`-std=c++17 -O2 -Wall -Wextra -static`): **0 warnings, 0 errors** (61 s). `test.bat`: **66/66 tests, 478,888/478,888 checks passed, 43 s**.

| Group | Tests |
|---|---:|
| İşlemci (ISA semantics incl. overflow, encoding, faults, cycle model, prefetch) | 18 |
| Optimizasyon (instruction engine, 3000-program equivalence, data engine, footprint) | 9 |
| Yapay zekâ (strategy tree, features, golden decisions, dataset separation) | 7 |
| Park (reference = A = B = C = 8 strategies on 1200 random problems, edge cases) | 6 |
| Simülasyon (shadow model, step modes, one FETCH per instruction, LDI ALU ports, memory at 0x2000) | 6 |
| Assembler | 5 |
| Komut optimizasyonu (learned sites: candidate equivalence, eligibility, IMEM limit, model files, infeasible fixed choice) | 5 |
| Uygulama (parking state machine, invariants, reroute) | 4 |
| Ölçüm (counters, load cycles, failed-attempt charging) | 4 |
| CPU, Otopark algoritması | 1 + 1 |

Slowest tests: invariants under 3 modes × 400 random operations 17.4 s; 600 random lots 9.9 s; 600 irregular graphs 5.7 s; every candidate at every site (40 scenarios × 8 strategies) 3.0 s; 128 pass subsets × 8 strategies 2.4 s. Budgets: default 120 s; 240 s for the three longest; 300 s for candidate equivalence. A test that exceeds its budget prints `ZAMAN ASIMI`, the test name and the last check's file:line, and the runner exits with code 3.

Tests added for the five audit survivors: BGE/CBGE/BLT/CBLT on INT32_MIN/INT32_MIN+1/−1/0/1/INT32_MAX−1/INT32_MAX pairs with flag checks (BRANCH-2); `loadCycles` with code ≠ data for both configurations plus run metrics (CYC-2); hand-computed 8-feature vector before and after a state change, plus site-feature mapping (AI-2); golden strategy and site-decision table for the 10 named scenarios (inference); exactly one FETCH and one PCUPD per instruction in the event list (SIM-2); no zero-cost stage after `cycle()`, and steps == cycles (SIM-4).

## 10. Mutation testing

Command (reproducible, works only on a temp copy; never edits the project): 

```powershell
python tools\mutation_test.py --jobs 6
```

Each mutant is one exact textual replacement asserted to match exactly once; the copy is compiled with `-O1` and the full suite is run. Status rules: exit 0 → SURVIVED; exit 3 (test watchdog) or process timeout (900 s) → TIMEOUT, **not counted as caught**; any other non-zero exit → CAUGHT, with `caughtBy` = `assertion` if at least one test reported KALDI, otherwise `crash`. The no-op BASELINE must pass (it did: 66/66).

**Result (final code, `data/mutation_results.json`):**

| | Total | Caught | by assertion | Survived | Timeout |
|---|---:|---:|---:|---:|---:|
| Original 45 (audit set; CYC-2 pattern updated to the new `loadCycles` function) | 45 | 45 | 45 | 0 | 0 |
| New (SIM-5, MEM-5, LEARN-1…7) | 9 | 9 | 9 | 0 | 0 |
| **All** | **54** | **54** | **54** | **0** | **0** |

Audit score was 40/45, with 3 of those caught only by timeout and 5 survivors. Now 45/45 are caught by a failing check, none by timeout.

How the last issues were closed in this session (disclosed):
- The first full run on the new suite showed **3 TIMEOUTs** (DECODE-1, BRANCH-3, CUSTOM-4). Cause: four simulator tests looped `while (!halted)` with no cap, and the 600-scenario cross-checks kept running long after the first failure. Fix: step caps plus `CHECK(halted)`, fail-fast (`&& testOk`) in long randomized loops, and a 240 s budget for the three longest tests. These mutants are now caught by assertions.
- LEARN-7 (report an infeasible fixed-rule candidate as "chosen") **survived** that run. It is nearly equivalent, because `applyCandidate` re-validates and the generated code is unchanged; only the explanation shown to the user was wrong. A new test, "uygulanamayan kural adayı: raporlanan seçim her zaman geçerli ve açıklamalı", now catches it.
- After these fixes the whole set was rerun from scratch; the table below is that run.

| ID | Category | File | Set | Status | Caught by | Failing tests | Note |
|---|---|---|---|---|---|---:|---|
| ARITH-1 | arithmetic | `components.h` | 45 | CAUGHT | assertion | 3 |  |
| ARITH-2 | arithmetic | `components.h` | 45 | CAUGHT | assertion | 4 |  |
| ARITH-3 | arithmetic | `components.h` | 45 | CAUGHT | assertion | 18 |  |
| ARITH-4 | arithmetic | `components.h` | 45 | CAUGHT | assertion | 3 |  |
| BRANCH-1 | branch | `control_unit.cpp` | 45 | CAUGHT | assertion | 2 |  |
| BRANCH-2 | branch | `control_unit.cpp` | 45 | CAUGHT | assertion | 1 | **survived in audit** (BGE overflow) |
| BRANCH-3 | branch | `cpu.cpp` | 45 | CAUGHT | assertion | 21 |  |
| DECODE-1 | decoding | `isa.cpp` | 45 | CAUGHT | assertion | 20 |  |
| DECODE-2 | decoding | `isa.cpp` | 45 | CAUGHT | assertion | 19 |  |
| DECODE-3 | decoding | `isa.cpp` | 45 | CAUGHT | assertion | 1 |  |
| MEM-1 | memory | `components.h` | 45 | CAUGHT | assertion | 21 |  |
| MEM-2 | memory | `components.h` | 45 | CAUGHT | assertion | 1 |  |
| MEM-3 | memory | `cpu.cpp` | 45 | CAUGHT | assertion | 1 |  |
| MEM-4 | memory | `cpu.cpp` | 45 | CAUGHT | assertion | 2 |  |
| CUSTOM-1 | custom-instr | `cpu.cpp` | 45 | CAUGHT | assertion | 17 |  |
| CUSTOM-2 | custom-instr | `cpu.cpp` | 45 | CAUGHT | assertion | 28 |  |
| CUSTOM-3 | custom-instr | `cpu.cpp` | 45 | CAUGHT | assertion | 26 |  |
| CUSTOM-4 | custom-instr | `cpu.cpp` | 45 | CAUGHT | assertion | 19 |  |
| CUSTOM-5 | custom-instr | `components.h` | 45 | CAUGHT | assertion | 9 |  |
| PREF-1 | prefetch | `cpu.cpp` | 45 | CAUGHT | assertion | 1 |  |
| PREF-2 | prefetch | `cpu.cpp` | 45 | CAUGHT | assertion | 5 |  |
| PREF-3 | prefetch | `cpu.cpp` | 45 | CAUGHT | assertion | 1 |  |
| CYC-1 | cycle-count | `control_unit.cpp` | 45 | CAUGHT | assertion | 3 |  |
| CYC-2 | cycle-count | `pipeline.cpp` | 45 | CAUGHT | assertion | 2 | **survived in audit** (load cost) |
| CYC-3 | cycle-count | `control_unit.cpp` | 45 | CAUGHT | assertion | 25 |  |
| CYC-4 | cycle-count | `cpu.cpp` | 45 | CAUGHT | assertion | 6 |  |
| AI-1 | ai-selection | `ai_optimizer.cpp` | 45 | CAUGHT | assertion | 2 |  |
| AI-2 | ai-selection | `ai_optimizer.cpp` | 45 | CAUGHT | assertion | 1 | **survived in audit** (AI feature (free ratio)) |
| AI-3 | ai-selection | `ai_optimizer.cpp` | 45 | CAUGHT | assertion | 1 |  |
| AI-4 | ai-selection | `ai_optimizer.cpp` | 45 | CAUGHT | assertion | 4 |  |
| OUT-1 | parking-output | `pipeline.cpp` | 45 | CAUGHT | assertion | 17 |  |
| OUT-2 | parking-output | `pipeline.cpp` | 45 | CAUGHT | assertion | 15 |  |
| OUT-3 | parking-output/tie | `ir.cpp` | 45 | CAUGHT | assertion | 9 |  |
| DATA-1 | data-packing | `data_engine.cpp` | 45 | CAUGHT | assertion | 16 |  |
| DATA-2 | data-packing | `data_engine.cpp` | 45 | CAUGHT | assertion | 13 |  |
| DATA-3 | data-packing | `data_engine.cpp` | 45 | CAUGHT | assertion | 11 |  |
| ROUTE-1 | route | `pipeline.cpp` | 45 | CAUGHT | assertion | 11 |  |
| ROUTE-2 | route | `parking_program.cpp` | 45 | CAUGHT | assertion | 16 |  |
| ENG-1 | instr-engine | `instruction_engine.cpp` | 45 | CAUGHT | assertion | 17 |  |
| ENG-2 | instr-engine | `instruction_engine.cpp` | 45 | CAUGHT | assertion | 2 |  |
| ENG-3 | instr-engine | `instruction_engine.cpp` | 45 | CAUGHT | assertion | 2 |  |
| SIM-1 | sim-state | `sim_session.cpp` | 45 | CAUGHT | assertion | 1 |  |
| SIM-2 | sim-state | `sim_session.cpp` | 45 | CAUGHT | assertion | 1 | **survived in audit** (stale events) |
| SIM-3 | sim-state | `sim_session.cpp` | 45 | CAUGHT | assertion | 1 |  |
| SIM-4 | sim-state | `sim_session.cpp` | 45 | CAUGHT | assertion | 1 | **survived in audit** (zero-cost stage merge) |
| SIM-5 | sim-display | `cpu.cpp` | new | CAUGHT | assertion | 1 |  |
| MEM-5 | footprint | `data_engine.cpp` | new | CAUGHT | assertion | 1 |  |
| LEARN-1 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 16 |  |
| LEARN-2 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 1 |  |
| LEARN-3 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 1 |  |
| LEARN-4 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 1 |  |
| LEARN-5 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 2 |  |
| LEARN-6 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 2 |  |
| LEARN-7 | learned-opt | `learned_optimizer.cpp` | new | CAUGHT | assertion | 1 |  |

## 11. Final validation checklist

| Check | Result |
|---|---|
| Clean build (`build.bat`, build/ deleted first) | 0 warnings, 0 errors |
| All tests (`test.bat`) | 66/66, 478,888 checks |
| Retrain from scratch (`parkflow train`) | models and CSVs regenerated (§5) |
| Benchmark (`parkflow bench`) | `data/benchmark.json`; every configuration correct on all 500 test scenarios and 10 named scenarios (§6–§8) |
| Mutation script | 54/54 caught by assertion, 0 timeouts (§10) |
| Browser: all 8 pages (final build, port 8091) | render, no console errors; AI analysis button fills 8 strategy and 27 site measurements; perf A–F; sim memory at 0x2000 in Enhanced |
| Parking edge cases (API) | full lot → vehicle waits (failed 1); empty lot → space 0, 18 m; bad entrance/edge/space rejected with an error |
| Docs vs code | `spInfo` encodings checked in `data_engine.cpp`; `allocate`/`reroute` in `parking_system.cpp`; split criterion in `ai_optimizer.cpp`; all relative links resolve |
| Source package | `ParkFlow_Final_Source.zip` (88 files, no binaries) extracted to an empty folder: `build.bat` + `test.bat` → 66/66 |
| Windows scripts | `build.bat`, `test.bat` (now passes a filter: `test.bat Komut`), `start.bat`; CRLF line endings |
| Linux `Makefile` | updated (includes `tests/test_final.cpp`) but **not run** — no Linux toolchain (WSL has only `docker-desktop`) |

## 12. Documentation fixes D1–D9

| ID | Fix | Where |
|---|---|---|
| D1 | `ParkingSystem::assign` → `allocate` | PROJECT_OVERVIEW, ACADEMIC_REPORT_TR §4 |
| D2 | Both `spInfo` encodings: TAM `[31:16]` distance, `[15:0]` node; SINIRLI `distance<<10 \| spaceIndex` (`[31:10]`, `[9:0]`), checked against `data_engine.cpp:145` | DATA_AND_INSTRUCTION_FLOW, ACADEMIC_REPORT_TR §8 |
| D3 | Split criterion = best-strategy relative cost **+ 0.05 · mean variance of log(cost/workScale)** | AI_OPTIMIZATION |
| D4 | Dataset separation by fingerprint, counts and rejected duplicates; old "disjoint" claim replaced by tested facts | AI_OPTIMIZATION, ACADEMIC_REPORT_TR §9, this report §5 |
| D5 | Mutation counts from `data/mutation_results.json` only | ACADEMIC_REPORT_TR §12, this report §10 |
| D6 | Reroute releases the reservation and **re-allocates** from the current node (may pick another space) | PROJECT_OVERVIEW step 9 |
| D7 | Headlines recomputed (2.34×, 2.77×, 1.003×, 1.021×, 6.63× on 500 test scenarios; named-scenario values separately) | README, ACADEMIC_REPORT_TR, BENCHMARK_RESULTS |
| D8 | Simulator: unused ALU input shown "–" (LDI), one FETCH per instruction, single session | ARCHITECTURE, ACADEMIC_REPORT_TR §7/§10, STUDENT_GUIDE_TR |
| D9 | Memory example: 15 at 0x2000 in Base **and** Enhanced; touched-address list | STUDENT_GUIDE_TR §3 |

## 13. Limitations

- The learned instruction optimizer's gain is small (0.30 %) and it loses on 81/500 test scenarios (worst −4.9 %), mostly small lots; decisions are greedy per site and do not plan final code size.
- The branch-layout model is degenerate (single leaf, always inline); it never deviates from the fixed rule.
- One design revision (sequential measurement + load-slack feature) was made after seeing a test-set result; disclosed in §3.
- Scenarios are synthetic (one generator); conclusions hold for this generator and this cycle model.
- Simulated cycles ≠ hardware speed; clock period, area and power of custom hardware are not modelled.
- Host times are noisy and machine-dependent; they are reported separately and never added to cycles.
- The biggest speed-up (B→C) is algorithmic, not architectural or learned.
- The simulator keeps a single session on the server; two browser tabs share one CPU.
- Max 1024 nodes / 1024 spaces; problems whose footprint does not fit are rejected before execution.
- Only tested on Windows. The Linux `Makefile` was updated but **not run**: WSL on this machine has only the `docker-desktop` distribution and no toolchain.
- Video not produced (student task).

## 14. Compliance matrix

| Requirement | Status | Evidence |
|---|---|---|
| Keep ISA, 32-bit format, 16 regs, 24+8 instructions, machine-code execution | Met | ISA/CPU sources unchanged except display signals; all ISA tests pass |
| No external AI/LLM, no compiler, no DB, no frameworks | Met | Only C++17 std library and plain JS |
| AI participates in assembly transformation | Met | `optimizeSites`; per-site decisions visible in UI and `programJson.sites` |
| AI only where a real trade-off exists; rules elsewhere | Met | §3 table; branch layout tried and found to give no gain |
| Safety checks never bypassed | Met | Candidates validity-checked before the model; tests: equivalence of every candidate (40 scenarios × 8 strategies), innermost-only, IMEM limit |
| Training data from real executions, faulty candidates rejected | Met | §5; 0 rejected |
| Train/valid/test separation by fingerprint, strict test, reproducible seeds | Met | §5; `test_final.cpp` |
| Fair A–F comparison, C vs D, strong baseline from training only | Met | §6–§7 |
| Full metrics, mean/median, W/T/L, worst case, oracle gap | Met | §6–§7 |
| Honest reporting, no hardware claims, cycles vs host time separated | Met | §8, §13 |
| AI page: two roles, original/alternatives/features/costs/path/final asm/reason/effect; ML vs rule; measurement only on demand | Met | `web/js/academic.js`, button "Tüm adayları ölç (analiz)" |
| Kill the 5 surviving mutants | Met | all 5 caught by assertions; 45/45 original, 54/54 total, 0 timeouts (§10) |
| Footprint validation, input validation before features, robust model loading, failed runs counted | Met | `checkProblem`, `checkFits`, model parsers, `chargeFailedAttempt`; tests |
| Per-test budgets, reproducible mutation script, timeouts not counted as caught | Met | `test_framework.h`, `tools/mutation_test.py` |
| Simulator fixes (stale ALU inputs, LDI port A, 0x2000 in Enhanced, last-assignment inspection kept, single-session documented) | Met | §1 items 10–11; tests; browser check §11 |
| Docs D1–D9 and 10 docs updated with real numbers; student-guide AI example | Met | §12 |
| Inert passes kept, labelled general-purpose | Met | DATA_AND_INSTRUCTION_FLOW, BENCHMARK_RESULTS |
| Linux Makefile | Not verified | no Linux environment available |

## 15. Explainability assessment

- **Strategy decision:** the UI shows the 8 features, the decision path (thresholds and values), the leaf's expected relative cost for all 8 strategies, the eligibility rule if it overrode the model, and — on explicit request — the measured cycles of all 8.
- **Instruction decisions:** for every site the UI shows the role, the 12 feature values, the tree path, every candidate with validity and expected cost, the fixed rule's choice, the asm before, the chosen asm and the unchosen alternatives, inference time and execution count; measured cycles per candidate only after pressing the analysis button.
- **ML vs rule** is shown explicitly in the "Hangi karar kimden gelir?" table.
- Trees are shallow (23 and 17 nodes) and readable as text (`models/*.txt`). The loop tree's root (load slack ≤ 18.5) has a direct architectural explanation: Harvard load = max(code, data).
- Limits: leaf costs are averages; a confident leaf can still be wrong for an individual scenario (worst −4.9 %). Feature importance is not computed beyond the visible paths.
