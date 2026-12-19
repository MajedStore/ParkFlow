#!/usr/bin/env python3
"""ParkFlow mutasyon testi (tekrarlanabilir).

Her mutant, projenin GECICI bir kopyasinda tek bir kaynak satirini degistirir, test programini yeniden
derler ve calistirir. Proje klasorundeki dosyalara asla dokunulmaz.

Sonuc siniflari:
  CAUGHT          testlerden en az biri basarisiz oldu (cikis kodu 1)
  SURVIVED        tum testler gecti (cikis kodu 0)
  TIMEOUT         test bekcisi butce asimini bildirdi (cikis kodu 3) ya da surec zaman siniri doldu.
                  Zaman asimi islevsel bir yakalama SAYILMAZ; ayri raporlanir.
  PATTERN-MISSING desen kaynakta tam bir kez bulunamadi (mutant uygulanamadi)
  COMPILE-ERROR   mutant derlenmedi (yakalama sayilmaz)

Kullanim (proje klasorunden):
  python tools/mutation_test.py                      # tum mutantlar, sonuc: data/mutation_results.json
  python tools/mutation_test.py --only CYC-2,SIM-4   # secili mutantlar
  python tools/mutation_test.py --jobs 4 --keep      # gecici klasorleri silme
Gerekenler: Python 3.8+, g++ (C++17). Calisma suresi 12 cekirdekte yaklasik 10-15 dakikadir.
"""
import argparse, concurrent.futures as cf, glob, json, os, shutil, subprocess, sys, tempfile, time

FLAGS = ['-std=c++17', '-O1', '-Isrc', '-static']
LIBS = ['-lws2_32', '-lshell32'] if os.name == 'nt' else []
EXE = 'tests.exe' if os.name == 'nt' else 'tests'
DIRS = 'architecture assembly optimization parking simulation benchmark server'.split()
COPY = ('src', 'tests', 'models', 'data', 'programs')

# (kimlik, kategori, dosya, ozgun metin, mutant metin). Ilk 45 mutant denetim raporundakilerle aynidir;
# yalnizca yeniden duzenlenen kodda desen guncellendi (CYC-2: loadCycles islevi). LEARN/SIM-5/MEM-5 yenidir.
M = [
 ('BASELINE', 'none (sanity)', 'src/simulation/pipeline.cpp', 'Mode modeFrom(', 'Mode modeFrom('),
 ('ARITH-1', 'arithmetic', 'src/architecture/components.h', 'case AluOp::SUB: r = a - b; v = ((a ^ b) & (a ^ r)) >> 31;', 'case AluOp::SUB: r = a - b; v = 0;'),
 ('ARITH-2', 'arithmetic', 'src/architecture/components.h', 'case AluOp::SHL: r = a << (b & 31);', 'case AluOp::SHL: r = a << (b & 15);'),
 ('ARITH-3', 'arithmetic', 'src/architecture/components.h', 'case AluOp::SHR: r = a >> (b & 31);', 'case AluOp::SHR: r = a >> (b & 15);'),
 ('ARITH-4', 'arithmetic', 'src/architecture/components.h', 'case AluOp::ADD: r = a + b;', 'case AluOp::ADD: r = a + b + (b == 4096u);'),
 ('BRANCH-1', 'branch', 'src/architecture/control_unit.cpp', 'case Cond::LT: return f.N != f.V;', 'case Cond::LT: return f.N;'),
 ('BRANCH-2', 'branch', 'src/architecture/control_unit.cpp', 'case Cond::GE: return f.N == f.V;', 'case Cond::GE: return !f.N;'),
 ('BRANCH-3', 'branch', 'src/architecture/cpu.cpp', 'target_ = ev_.target = pc_ + 4 + uint32_t(cur_.imm) * 4;', 'target_ = ev_.target = pc_ + uint32_t(cur_.imm) * 4;'),
 ('DECODE-1', 'decoding', 'src/architecture/isa.cpp', 'rx = (w >> 10) & 15;', 'rx = (w >> 11) & 15;'),
 ('DECODE-2', 'decoding', 'src/architecture/isa.cpp', 'case Fmt::LI: o.rd = rd; o.imm = signExtend(w, 18);', 'case Fmt::LI: o.rd = rd; o.imm = signExtend(w, 17);'),
 ('DECODE-3', 'decoding', 'src/architecture/isa.cpp', 'if (reserved) { err', 'if (false && reserved) { err'),
 ('MEM-1', 'memory', 'src/architecture/components.h', 'uint32_t(b_[a + 1]) << 8 | uint32_t(b_[a + 2]) << 16', 'uint32_t(b_[a + 2]) << 8 | uint32_t(b_[a + 1]) << 16'),
 ('MEM-2', 'memory', 'src/architecture/components.h', 'if (addr & 3u) {', 'if (false) {'),
 ('MEM-3', 'memory', 'src/architecture/cpu.cpp', 'if (!cfg_.harvard && sig.memWrite && aluOut_ < programBytes_)', 'if (false)'),
 ('MEM-4', 'memory', 'src/architecture/cpu.cpp', 'm.poke(aluOut_, B_); ev_.memData = B_;', 'm.poke(aluOut_ + (aluOut_ >= 0x4000 ? 4 : 0), B_); ev_.memData = B_;'),
 ('CUSTOM-1', 'custom-instr', 'src/architecture/cpu.cpp', 'sig.aluSrcAScaled ? A_ << 2 : A_', 'sig.aluSrcAScaled ? A_ << 1 : A_'),
 ('CUSTOM-2', 'custom-instr', 'src/architecture/cpu.cpp', 'cw.fused ? f : flags_', 'flags_'),
 ('CUSTOM-3', 'custom-instr', 'src/architecture/cpu.cpp', 'if (cw.condMin) take_ = ControlUnit::evalCond(Cond::LT, f);', 'if (cw.condMin) take_ = ControlUnit::evalCond(Cond::GE, f);'),
 ('CUSTOM-4', 'custom-instr', 'src/architecture/cpu.cpp', 'ev_.wbReg = cur_.rx; ev_.wbVal = C_;', 'ev_.wbReg = cur_.rx; ev_.wbVal = A_;'),
 ('CUSTOM-5', 'custom-instr', 'src/architecture/components.h', 'case AluOp::BITX: r = (a >> (b & 31)) & 1u;', 'case AluOp::BITX: r = (a >> (b & 15)) & 1u;'),
 ('PREF-1', 'prefetch', 'src/architecture/cpu.cpp', 'if (nextPc != seq) { pfValid_ = false; ev_', 'if (nextPc != seq) { ev_'),
 ('PREF-2', 'prefetch', 'src/architecture/cpu.cpp', 'ir_ = pfWord_; pfValid_ = false; cost = 0;', 'ir_ = pfWord_; pfValid_ = false; cost = 1;'),
 ('PREF-3', 'prefetch', 'src/architecture/cpu.cpp', 'if (!cfg_.harvard && lastTimed_ == Stage::MEM) {', 'if (false) {'),
 ('CYC-1', 'cycle-count', 'src/architecture/control_unit.cpp', 'return (s == Stage::OPREAD || s == Stage::PCUPD) ? 0 : 1;', 'return (s == Stage::PCUPD) ? 0 : 1;'),
 ('CYC-2', 'cycle-count', 'src/simulation/pipeline.cpp', 'return cpu.harvard ? std::max(codeWords, dataWords) : codeWords + dataWords;', 'return codeWords + dataWords;'),
 ('CYC-3', 'cycle-count', 'src/architecture/control_unit.cpp', 'if (cw.condMin) return take ? Stage::WB : Stage::PCUPD;', 'if (cw.condMin) return Stage::WB;'),
 ('CYC-4', 'cycle-count', 'src/architecture/cpu.cpp', 'ctr_.cycles += uint64_t(cost);', 'ctr_.cycles += uint64_t(cost) + (s == Stage::MEM && sig.memRead ? 1 : 0);'),
 ('AI-1', 'ai-selection', 'src/optimization/ai_optimizer.cpp', 'return d.expectedRel[size_t(a)] < d.expectedRel[size_t(b)];', 'return d.expectedRel[size_t(a)] > d.expectedRel[size_t(b)];'),
 ('AI-2', 'ai-selection', 'src/optimization/ai_optimizer.cpp', 'return {n, s, e / n, s > 0 ? fr / s : 0,', 'return {n, s, e / n, s > 0 ? 1 - fr / s : 0,'),
 ('AI-3', 'ai-selection', 'src/optimization/ai_optimizer.cpp', 'if (t.weight < 1) return', 'if (false) return'),
 ('AI-4', 'ai-selection', 'src/optimization/ai_optimizer.cpp', 'const bool left = v <= n.threshold;', 'const bool left = v > n.threshold;'),
 ('OUT-1', 'parking-output', 'src/simulation/pipeline.cpp', 'r.distance = int32_t(m.peek(out + O_DIST));', 'r.distance = int32_t(m.peek(out + O_DIST)) + 1;'),
 ('OUT-2', 'parking-output', 'src/simulation/pipeline.cpp', 'r.target = int32_t(m.peek(out + O_TARGET));', 'r.target = int32_t(m.peek(out + O_TARGET)); if (r.target > 0) r.target -= 1;'),
 ('OUT-3', 'parking-output/tie', 'src/assembly/ir.cpp', 'emit(Op::CMP, 0, o.a, o.d, 0);\n                emit(Op::BGE, 0, 0, 0, 0, l);', 'emit(Op::CMP, 0, o.d, o.a, 0);\n                emit(Op::BLT, 0, 0, 0, 0, l);'),
 ('DATA-1', 'data-packing', 'src/optimization/data_engine.cpp', 'edge.push_back(a.blocked ? 0u : uint32_t(a.weight) << 16 | uint32_t(a.to));', 'edge.push_back(a.blocked ? 0u : uint32_t(a.weight + 1) << 16 | uint32_t(a.to));'),
 ('DATA-2', 'data-packing', 'src/optimization/data_engine.cpp', 'bits[k / 32] |= 1u << (k % 32);', 'bits[k / 32] |= 1u << ((k + 1) % 32);'),
 ('DATA-3', 'data-packing', 'src/optimization/data_engine.cpp', 'const int scan = s.unroll4 ? (p.nodes + 3) / 4 * 4 : p.nodes;', 'const int scan = s.unroll4 ? p.nodes / 4 * 4 : p.nodes;'),
 ('ROUTE-1', 'route', 'src/simulation/pipeline.cpp', 'for (uint32_t i = len; i-- > 0;) r.route', 'for (uint32_t i = 0; i < len; ++i) r.route'),
 ('ROUTE-2', 'route', 'src/assembly/parking_program.cpp', 'c.set("dist", v, w); c.set("prev", v, u);', 'c.set("dist", v, w); c.set("prev", v, e);'),
 ('ENG-1', 'instr-engine', 'src/optimization/instruction_engine.cpp', 'b == Op::CBLT ? Op::CBGE : Op::CBLT; }', 'b == Op::CBLT ? Op::CBGE : Op::CBGE; }'),
 ('ENG-2', 'instr-engine', 'src/optimization/instruction_engine.cpp', 'isFlagBranch(b.op) && !(live[k + 1] & FLAG_BIT)) {', 'isFlagBranch(b.op)) {'),
 ('ENG-3', 'instr-engine', 'src/optimization/instruction_engine.cpp', 'const bool tempDead = !(live[k + 1] & (1u << a.rd));', 'const bool tempDead = true;'),
 ('SIM-1', 'sim-state', 'src/simulation/sim_session.cpp', 'fresh.loadProgram(prog_.words); fresh.loadData(dataBase_, data_);', 'fresh.loadProgram(prog_.words);'),
 ('SIM-2', 'sim-state', 'src/simulation/sim_session.cpp', 'if (e.stage == Stage::FETCH) events_.clear();', ''),
 ('SIM-3', 'sim-state', 'src/simulation/sim_session.cpp', 'breaks_.count(cpu_->pc() / 4)', 'breaks_.count(cpu_->pc())'),
 ('SIM-4', 'sim-state', 'src/simulation/sim_session.cpp', 'ControlUnit::cycles(cpu_->stage()) == 0));', 'false));'),
 # ---- yeni: son duzeltmelerde eklenen kod
 ('SIM-5', 'sim-display', 'src/architecture/cpu.cpp', 'ev_.aluA = !sig.aluSrcAUsed ? 0 :', 'ev_.aluA = false ? 0 :'),
 ('MEM-5', 'footprint', 'src/optimization/data_engine.cpp', 'if (need > have)', 'if (false)'),
 ('LEARN-1', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'x.in.op = inverse(x.in.op); x.target = exitLabel;', 'x.target = exitLabel;'),
 ('LEARN-2', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'if (inner.count(a.target)) a.target += sfx;', ''),
 ('LEARN-3', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'c[k].in.op = inverse(c[k].in.op); c[k].target = cold;', 'c[k].target = cold;'),
 ('LEARN-4', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'if (d.valid[size_t(k)] && d.expectedRel[size_t(k)] < d.expectedRel[size_t(best)]) best = k;', 'if (d.valid[size_t(k)] && d.expectedRel[size_t(k)] > d.expectedRel[size_t(best)]) best = k;'),
 ('LEARN-5', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'if (c.size() + size_t(factor - 1) * (j - b + 1) > MAX_WORDS) return false;', ''),
 ('LEARN-6', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'double(c.inputWords) - double(code.size())', 'double(code.size())'),
 ('LEARN-7', 'learned-opt', 'src/optimization/learned_optimizer.cpp', 'd.chosen = d.valid[size_t(d.fixedChoice)] ? d.fixedChoice : 0;', 'd.chosen = d.fixedChoice;'),
]


def sources(root):
    core = []
    for d in DIRS:
        core += sorted(glob.glob(os.path.join(root, 'src', d, '*.cpp')))
    return core + [os.path.join(root, 'tests', t) for t in ('tests.cpp', 'test_cpu.cpp', 'test_final.cpp')]


def obj(root, s):
    return os.path.join(root, 'obj', os.path.relpath(s, root).replace(os.sep, '_').replace('/', '_') + '.o')


def compile1(root, s):
    o = obj(root, s); os.makedirs(os.path.dirname(o), exist_ok=True)
    r = subprocess.run(['g++'] + FLAGS + ['-c', s, '-o', o], cwd=root, capture_output=True, text=True)
    return r.returncode, r.stderr[-600:]


def prepare_clean(project, work, jobs):
    clean = os.path.join(work, '_clean')
    if os.path.exists(clean):
        shutil.rmtree(clean)
    os.makedirs(clean)
    for sub in COPY:
        shutil.copytree(os.path.join(project, sub), os.path.join(clean, sub))
    with cf.ThreadPoolExecutor(jobs) as ex:
        rs = list(ex.map(lambda s: compile1(clean, s), sources(clean)))
    bad = [r for r in rs if r[0]]
    if bad:
        sys.exit('temiz kopya derlenemedi:\n' + bad[0][1])
    return clean


def run_mutant(m, clean, work, timeout, keep):
    mid, cat, rel, old, new = m
    d = os.path.join(work, mid)
    if os.path.exists(d):
        shutil.rmtree(d)
    os.makedirs(d)
    res = dict(id=mid, category=cat, file=rel, old=old, new=new)
    try:
        for sub in COPY + ('obj',):
            shutil.copytree(os.path.join(clean, sub), os.path.join(d, sub))
        path = os.path.join(d, rel)
        text = open(path, encoding='utf-8', newline='').read().replace('\r\n', '\n')
        n = text.count(old)
        if n != 1:
            res['status'] = 'PATTERN-MISSING'; res['detail'] = f'desen {n} kez bulundu'; return res
        open(path, 'w', encoding='utf-8', newline='\n').write(text.replace(old, new))
        # .cpp degisirse yalnizca o dosya; baslik degisirse tum kaynaklar yeniden derlenir
        todo = [path] if rel.endswith('.cpp') else sources(d)
        for s in todo:
            rc, err = compile1(d, s)
            if rc:
                res['status'] = 'COMPILE-ERROR'; res['detail'] = err; return res
        exe = os.path.join(d, EXE)
        r = subprocess.run(['g++'] + FLAGS + [obj(d, s) for s in sources(d)] + ['-o', exe] + LIBS, cwd=d, capture_output=True, text=True)
        if r.returncode:
            res['status'] = 'COMPILE-ERROR'; res['detail'] = r.stderr[-600:]; return res
        t0 = time.time()
        try:
            r = subprocess.run([exe], cwd=d, capture_output=True, timeout=timeout)
            out = r.stdout.decode('utf-8', 'replace'); rc = r.returncode
        except subprocess.TimeoutExpired:
            res.update(status='TIMEOUT', detail=f'surec {timeout} sn icinde bitmedi', secs=timeout); return res
        res['secs'] = round(time.time() - t0, 1)
        lines = out.splitlines()
        fin = next((l for l in reversed(lines) if l.startswith('Sonuc')), None)
        failed = [l.strip() for l in lines if 'KALDI' in l]
        res['summary'] = fin or f'test sureci ozetsiz sonlandi (cikis {rc}); oncesinde {len(failed)} test KALDI'
        res['failed'] = failed[:8]
        res['failedTests'] = len(failed)
        res['crashed'] = fin is None and rc not in (0, 3)
        # Yakalama turu: denetim basarisizligi mi, yoksa yalnizca surecin cokmesi mi?
        res['caughtBy'] = 'assertion' if failed else ('crash' if rc not in (0, 3) else None)
        if rc == 3:
            res['status'] = 'TIMEOUT'; res['detail'] = next((l.strip() for l in lines if 'ZAMAN ASIMI' in l), 'bekci')
        elif rc == 0:
            res['status'] = 'SURVIVED'
        else:
            res['status'] = 'CAUGHT'
        return res
    finally:
        if not keep:
            shutil.rmtree(d, ignore_errors=True)


def main():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--project', default=here)
    ap.add_argument('--work', default=None, help='gecici calisma klasoru (varsayilan: sistem gecici klasoru)')
    ap.add_argument('--out', default=None, help='sonuc JSON (varsayilan: <proje>/data/mutation_results.json)')
    ap.add_argument('--only', default=None)
    ap.add_argument('--jobs', type=int, default=max(1, min(6, (os.cpu_count() or 2) // 2)))
    ap.add_argument('--timeout', type=int, default=900, help='bir mutantin test sureci icin ust sinir (sn)')
    ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()
    # Windows konsolu cp1252 olabilir; test ciktisindaki Turkce karakterler yazdirmayi durdurmasin
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding='utf-8', errors='replace')
        except (AttributeError, ValueError):
            pass
    project = os.path.abspath(a.project)
    work = os.path.abspath(a.work) if a.work else tempfile.mkdtemp(prefix='parkflow_mut_')
    out = a.out or os.path.join(project, 'data', 'mutation_results.json')
    only = set(a.only.split(',')) if a.only else None
    todo = [m for m in M if not only or m[0] in only]
    print(f'Calisma klasoru: {work}\nTemiz kopya derleniyor...', flush=True)
    clean = prepare_clean(project, work, a.jobs * 2)
    results = []
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        futs = {ex.submit(run_mutant, m, clean, work, a.timeout, a.keep): m[0] for m in todo}
        for f in cf.as_completed(futs):
            r = f.result(); results.append(r)
            shown = 'PASS (temiz kod)' if r['id'] == 'BASELINE' and r['status'] == 'SURVIVED' else r['status']
            print(f"{r['id']:<10} {shown:<16} {r.get('summary', r.get('detail', ''))[:90]}", flush=True)
    order = {m[0]: i for i, m in enumerate(M)}
    results.sort(key=lambda r: order[r['id']])
    real = [r for r in results if r['id'] != 'BASELINE']
    count = lambda s, rs: sum(r['status'] == s for r in rs)
    original = [r for r in real if order[r['id']] <= 45]
    summary = dict(total=len(real), caught=count('CAUGHT', real), survived=count('SURVIVED', real), timeout=count('TIMEOUT', real),
                   caught_by_assertion=sum(r.get('caughtBy') == 'assertion' for r in real if r['status'] == 'CAUGHT'),
                   caught_by_crash_only=sum(r.get('caughtBy') == 'crash' for r in real if r['status'] == 'CAUGHT'),
                   pattern_missing=count('PATTERN-MISSING', real), compile_error=count('COMPILE-ERROR', real),
                   original45=dict(total=len(original), caught=count('CAUGHT', original), survived=count('SURVIVED', original), timeout=count('TIMEOUT', original)),
                   baseline=next((r['status'] for r in results if r['id'] == 'BASELINE'), None))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    json.dump(dict(summary=summary, results=results), open(out, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    if not a.keep:
        shutil.rmtree(work, ignore_errors=True)
    print('\nOzet:', json.dumps(summary, ensure_ascii=False))
    print('Sonuclar:', out)
    # BASELINE gecmeli; aksi halde mutant sonuclari anlamsizdir
    return 0 if summary['baseline'] == 'SURVIVED' else 2


if __name__ == '__main__':
    sys.exit(main())
