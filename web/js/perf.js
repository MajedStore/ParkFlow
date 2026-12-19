// Performans: guncel senaryonun A-E karsilastirmasi + sabit senaryolar ve gorulmemis test kumesinde kontrollu A-F karsilastirmasi.
import { $, api, post, guard, esc, n, f, pct, spaceName } from './util.js';
import { dotPlot, bars } from './charts.js';

// Yapilandirmalar. Arayuzdeki Mod A = A, Mod B = B, Mod C = E.
const CFG = { A: 'A: Base (Mod A)', B: 'B: Enhanced + belirlenimci (Mod B)', C: 'C: + en iyi sabit strateji', D: 'D: C + öğrenilmiş komut opt.', E: 'E: tam uyarlamalı (Mod C)', F: 'F: çevrimdışı en iyi' };
const DOT = [['A', 'var(--mA)'], ['B', 'var(--mB)'], ['E', 'var(--mC)']];
const ROWS = [['Simüle işlemci', null], ['Statik komut sayısı', 'staticInstr'], ['Yürütülen komut', 'executed'], ['İşlemci döngüsü', 'cycles'], ['Yükleme döngüsü', 'loadCycles'], ['Başarısız deneme döngüsü', 'failedCycles'], ['Toplam döngü', 'totalCycles'], ['Komut başına döngü (CPI)', 'cpi', 2],
  ['Veri belleği okuma', 'memReads'], ['Veri belleği yazma', 'memWrites'], ['Toplam veri erişimi', 'memAccesses'], ['Program boyutu (bayt)', 'codeBytes'], ['Aktarılan veri (bayt)', 'bytesTransferred'],
  ['Dallanma komutu', 'branches'], ['Alınan / alınmayan', m => `${n(m.taken)} / ${n(m.notTaken)}`], ['Öngetirme isabeti / atılan', m => `${n(m.prefetchHits)} / ${n(m.prefetchFlushes)}`],
  ['Bu bilgisayarda ölçülen süre (µs)', null], ['Veri hazırlama', 'dataPrepUs', 1], ['Assembly üretimi', 'codegenUs', 1], ['Komut Motoru', 'optimizeUs', 1], ['Öğrenilmiş bölge kararları', 'siteUs', 1], ['  bunun model çıkarımı', 'siteInferUs', 1], ['Assembler', 'assembleUs', 1], ['Strateji seçici (öznitelik + çıkarım)', 'aiUs', 1], ['İşlemciyi simüle etme', 'simulateUs', 1], ['Uçtan uca', 'totalUs', 1]];

function table(keys, runs) {
  return `<div class="scroll"><table><thead><tr><th>Ölçüm</th>${keys.map(k => `<th class="r">${k}</th>`).join('')}</tr></thead><tbody>
  <tr><td>Strateji</td>${keys.map(k => `<td class="r"><code>${esc(runs[k].strategy)}</code></td>`).join('')}</tr><tr><td>Bölge kararları</td>${keys.map(k => `<td class="r small">${esc(runs[k].sitePolicy)}${runs[k].sitesChanged ? ` (${runs[k].sitesChanged} değişti)` : ''}</td>`).join('')}</tr>
  ${ROWS.map(([t, k, d = 0]) => k === null ? `<tr><th colspan="${keys.length + 1}" style="padding-top:14px">${t}</th></tr>` : `<tr><td>${t}</td>${keys.map(c => { const m = runs[c].metrics; return `<td class="r">${typeof k === 'function' ? k(m) : f(m[k], d)}</td>`; }).join('')}</tr>`).join('')}</tbody></table></div>`;
}
function compareView(c) {
  const K = ['A', 'B', 'C', 'D', 'E'], t = Object.fromEntries(K.map(k => [k, c.runs[k].metrics.totalCycles])), ok = K.every(k => c.runs[k].result.matches && !c.runs[k].result.validation);
  return `<p>${c.nodes} düğüm, ${c.arcs} yönlü kenar, ${c.spaces} yer. C++ referansı: ${spaceName(c.reference.target)}${c.reference.target >= 0 ? `, ${c.reference.distance} m` : ''}. ${ok ? '<span class="tag good">✓ beş yapılandırma da aynı sonucu verdi</span>' : '<span class="tag bad">✗ sonuçlar farklı</span>'}</p>
  <h3>Toplam döngü</h3>${bars(K.map(k => ({ name: CFG[k], v: t[k], text: n(t[k]), tip: `${CFG[k]}\nStrateji: ${c.runs[k].strategy}\nToplam döngü: ${n(t[k])}\nA'ya göre: ${f(t.A / t[k])}×` })), { label: 'Toplam döngü' })}
  <p class="small">A → B <b>${f(t.A / t.B)}×</b>, B → C <b>${f(t.B / t.C)}×</b>, C → D <b>${f(t.C / t.D, 3)}×</b> (yalnızca öğrenilmiş komut kararları), D → E <b>${f(t.D / t.E, 3)}×</b> (uyarlamalı strateji).</p>
  ${table(K, c.runs)}<h3>Kademeli katkı (bu senaryo, işlemci döngüsü)</h3>${bars(c.ladder.map(l => ({ name: l.name, v: l.cycles, text: n(l.cycles), tip: `${l.name}\n${l.category}\nişlemci ${n(l.cycles)}, toplam ${n(l.totalCycles)} döngü` })), { L: 380, label: 'Kademeli işlemci döngüsü' })}`;
}
const pairRow = (name, p, note = '') => `<tr><td>${name}${note ? `<br><span class="small muted">${note}</span>` : ''}</td><td class="r"><b>${f(p.geoSpeedup, 4)}×</b></td><td class="r">${f(p.meanSpeedup, 4)}×</td><td class="r">${f(p.medianSpeedup, 4)}×</td><td class="r">${f(p.totalRatio, 4)}×</td><td class="r">${p.wins} / ${p.ties} / ${p.losses}</td><td class="r">${f(p.worst, 3)}×</td><td class="r">${f(p.best, 3)}×</td></tr>`;
function aggTable(cfg) {
  const K = Object.keys(cfg), R = [['Doğru sonuç', a => `${a.correct} / ${a.n}`], ['Değişen bölge (toplam)', a => n(a.sitesChanged)], ['Toplam döngü, ortalama', a => n(a.totalCycles.mean)], ['Toplam döngü, ortanca', a => n(a.totalCycles.median)],
    ['İşlemci döngüsü, ortalama', a => n(a.cycles.mean)], ['Yükleme döngüsü, ortalama', a => n(a.loadCycles.mean)], ['Yürütülen komut, ortalama', a => n(a.executed.mean)], ['Statik komut, ortalama', a => f(a.staticInstr.mean, 1)],
    ['Veri erişimi, ortalama', a => n(a.memAccesses.mean)], ['Dallanma, ortalama', a => n(a.branches.mean)], ['Öngetirme isabeti / atılan', a => `${n(a.prefetchHits.mean)} / ${n(a.prefetchFlushes.mean)}`], ['Program / girdi (bayt)', a => `${n(a.codeBytes.mean)} / ${n(a.inputBytes.mean)}`],
    ['Komut Motoru (µs)', a => f(a.optimizeUs.mean, 1)], ['Bölge kararları (µs)', a => f(a.siteUs.mean, 1)], ['  bunun model çıkarımı (µs)', a => f(a.siteInferUs.mean, 2)], ['Strateji seçici (µs)', a => f(a.aiUs.mean, 2)], ['Uçtan uca (µs)', a => f(a.totalUs.mean, 0)]];
  return `<div class="scroll"><table><thead><tr><th></th>${K.map(k => `<th class="r">${k}</th>`).join('')}</tr></thead><tbody>${R.map(([t, g]) => `<tr><td>${t}</td>${K.map(k => `<td class="r">${g(cfg[k])}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`;
}
function ladderView(d) {
  return bars(d.map(l => ({ name: l.name, v: l.geoTotal, text: `${n(l.geoTotal)} (×${f(l.step, 3)})`, tip: `${l.name}\nKatkı türü: ${l.category}\nOrtalama toplam döngü: ${n(l.geoTotal)}\nBir önceki kademeye göre: ${f(l.step, 4)}×\nA'ya göre: ${f(l.fromA, 3)}×\nDoğru sonuç: ${l.correct}` })), { L: 380, label: 'Kademeli ortalama toplam döngü' }) +
    `<div class="scroll"><table class="small"><thead><tr><th>Kademe</th><th>Katkı türü</th><th class="r">Geometrik ort. toplam döngü</th><th class="r">Adım</th><th class="r">A'ya göre</th></tr></thead><tbody>${d.map(l => `<tr><td>${esc(l.name)}</td><td><span class="tag">${esc(l.category)}</span></td><td class="r">${n(l.geoTotal)}</td><td class="r">${f(l.step, 4)}×</td><td class="r">${f(l.fromA, 3)}×</td></tr>`).join('')}</tbody></table></div>`;
}
function benchView(b) {
  const c = b.controlled, P = c.pairs, cd = P.CD;
  return `<h3>Yapılandırmalar</h3><table class="small"><tbody>${b.configs.map(x => `<tr><td><b>${x.key}</b></td><td>${esc(x.desc)}</td></tr>`).join('')}</tbody></table>
  <h3>Görülmemiş ${n(c.n)} test senaryosu (tohum ${c.seed}; parmak izleri eğitim ve doğrulamadan ayrık)</h3>
  <div class="stats"><div><b>${f(P.AB.geoSpeedup)}×</b><span>A → B: mimari, özel komutlar, belirlenimci dönüşümler</span></div><div><b>${f(P.BC.geoSpeedup)}×</b><span>B → C: algoritma (erken duran arama) ve veri düzeni</span></div><div><b>${f(cd.geoSpeedup, 4)}×</b><span>C → D: yalnızca öğrenilmiş komut kararları; ${cd.wins} kazanç, ${cd.ties} eşit, ${cd.losses} kayıp</span></div><div><b>${f(P.DE.geoSpeedup, 4)}×</b><span>D → E: uyarlamalı strateji seçimi</span></div><div><b>${f(P.EF.geoSpeedup, 4)}×</b><span>E ile çevrimdışı en iyi (F) arasındaki pay</span></div></div>
  <p>C ve D aynı mimariyi, aynı stratejiyi, aynı veri düzenini ve aynı belirlenimci geçişleri kullanır; tek fark döngü açma ve dallanma yerleşimi kararlarını sabit kuralın mı yoksa öğrenilmiş modelin mi verdiğidir. Öğrenilmiş kararların katkısı küçüktür: geometrik ortalamada %${f((cd.geoSpeedup - 1) * 100, 2)}, en kötü senaryoda ${f(cd.worst, 3)}×. Sabit kuraldan çevrimdışı en iyiye (F) kalan pay %${f((P.CF.geoSpeedup - 1) * 100, 2)}; öğrenilmiş kararlar bunun %${f((cd.geoSpeedup - 1) * 100, 2)} kadarını kapatır.</p>
  <div class="scroll"><table><thead><tr><th>Karşılaştırma</th><th class="r">Geometrik ort.</th><th class="r">Ortalama</th><th class="r">Ortanca</th><th class="r">Toplamların oranı</th><th class="r">Kazanç / eşit / kayıp</th><th class="r">En kötü</th><th class="r">En iyi</th></tr></thead><tbody>
    ${pairRow('A → B', P.AB)}${pairRow('B → C', P.BC)}${pairRow('<b>C → D</b>', P.CD, 'kritik karşılaştırma: yalnızca komut kararları değişir')}${pairRow('D → E', P.DE)}${pairRow('C → E', P.CE)}${pairRow('A → E', P.AE)}${pairRow('C → F', P.CF, 'sabit kuraldan en iyiye kalan pay')}${pairRow('D → F', P.DF)}${pairRow('E → F', P.EF)}</tbody></table></div>
  <details><summary>Yapılandırma başına ortalamalar ve süreler</summary>${aggTable(c.configs)}<p class="small muted">Süreler bu bilgisayarda ölçülen ana bilgisayar süreleridir; simüle döngülerle karıştırılmamalıdır. F'nin süresi yalnızca seçilen son çalıştırmanındır; onu bulmak için yapılan yüzlerce ölçüm dahil değildir.</p></details>
  <details><summary>D'nin C'ye göre en çok kaybettiği ve kazandığı senaryolar</summary><div class="scroll"><table class="small"><thead><tr><th></th><th>Senaryo</th><th>Strateji</th><th class="r">C</th><th class="r">D</th><th class="r">F</th></tr></thead><tbody>${c.cdCases.map(x => `<tr><td><span class="tag ${/kay/i.test(x.kind) ? 'bad' : 'good'}">${esc(x.kind)}</span></td><td>${x.nodes} düğüm, ${x.spaces} yer, ${pct(x.occupancy, 0)} dolu, ${esc(x.pattern)}</td><td><code>${esc(x.strategy)}</code></td><td class="r">${n(x.C)}</td><td class="r">${n(x.D)}</td><td class="r">${n(x.F)}</td></tr>`).join('')}</tbody></table></div></details>
  <h3>Katkıların ayrıştırılması (test kümesi)</h3><p class="small">Her kademe bir öncekine tek bir değişiklik ekler. Mimari ve komut dönüşümü kazancı ile algoritma (erken durma) kazancı ayrı gösterilir; ikincisi fiziksel bir donanım hızlanması değildir.</p>${ladderView(b.ladderTest)}
  <h3>Sabit senaryolar</h3>
  <div>${DOT.map(([k, col]) => `<span class="key"><i class="dot" style="background:${col}"></i>${CFG[k]}</span>`).join('')}<span class="key"><svg width="16" height="16"><path d="M8 1l7 7-7 7-7-7z" fill="none" stroke="var(--ref)" stroke-width="2"/></svg>${CFG.F}</span></div>
  ${dotPlot(b.scenarios.map(x => ({ name: x.name, pts: [{ v: x.runs.F.metrics.totalCycles, color: 'var(--ref)', shape: 'd', label: CFG.F }, ...DOT.map(([k, col]) => ({ v: x.runs[k].metrics.totalCycles, color: col, label: CFG[k] }))] })), 'Toplam döngü, logaritmik eksen')}
  <details><summary>Senaryo tablosu (A–F)</summary><div class="scroll"><table class="small"><thead><tr><th>Senaryo</th>${'ABCDEF'.split('').map(k => `<th class="r">${k}</th>`).join('')}<th>C stratejisi</th><th>E stratejisi</th><th>F</th><th>Doğru</th></tr></thead><tbody>${b.scenarios.map(x => `<tr><td>${esc(x.name)}</td>${'ABCDEF'.split('').map(k => `<td class="r">${n(x.runs[k].metrics.totalCycles)}</td>`).join('')}<td><code>${esc(x.runs.C.strategy)}</code></td><td><code>${esc(x.runs.E.strategy)}</code></td><td class="small">${esc(x.runs.F.strategy)}</td><td>${Object.values(x.runs).every(r => r.result.matches) ? '✓' : '✗'}</td></tr>`).join('')}</tbody></table></div>
  <p class="small">Geometrik ortalama: A → B ${f(b.summary.AB)}×, B → C ${f(b.summary.BC)}×, C → D ${f(b.summary.CD, 4)}×, D → E ${f(b.summary.DE, 4)}×, A → E ${f(b.summary.AE)}×.</p></details>
  <details><summary>Katkıların ayrıştırılması (sabit senaryolar)</summary>${ladderView(b.ladder)}</details>
  <h3>Bir belirlenimci geçiş kapatılırsa Mod B ne kadar yavaşlar?</h3>${bars(b.passAblation.map(p => ({ name: p.name, v: Math.max(0, p.slowdown - 1), text: `%${f((p.slowdown - 1) * 100, 1)}`, tip: `${p.name}\n${p.applied} yerde uygulandı\nKapatılınca %${f((p.slowdown - 1) * 100, 1)} daha fazla döngü` })), { label: 'Geçiş çıkarma deneyi' })}
  <p class="small">Gereksiz yazmaç işlemi ve ölü komut geçişleri genel amaçlıdır: park programında uygulanacak yer bulmazlar, otomatik testlerde elle yazılmış programlarla doğrulanırlar.</p>`;
}
export async function show(root) {
  const b = await api('benchmark').catch(() => null);
  root.innerHTML = `<h1>Performans karşılaştırması</h1><p class="lead">Döngüler simüle edilen ParkISA işlemcisinin sayaçlarından, süreler bu bilgisayarın saatinden gelir. İkisi birbirinin yerine kullanılamaz. Özel komutlar gerçek bir donanımda saat periyodunu uzatabilir; döngü kazancı doğrudan donanım hızlanması değildir.</p>
  <div class="card"><div class="head"><h2>Son yer ataması</h2><button id="re">Yeniden ölç</button></div><div id="cmp"><p class="muted">Ölçülüyor…</p></div></div>
  <div class="card"><div class="head"><h2>Kontrollü karşılaştırma (A–F)</h2><button id="bench">Benchmark'ı çalıştır</button></div><div id="bm"></div></div>`;
  const cmp = guard(async () => { $('#cmp', root).innerHTML = compareView(await api('compare')); });
  const draw = x => { $('#bm', root).innerHTML = x?.controlled ? benchView(x) : '<p>Henüz ölçüm yok. "Benchmark\'ı çalıştır" düğmesine basın (yaklaşık 30 saniye) ya da <code>parkflow bench</code> çalıştırın.</p>'; };
  $('#re', root).onclick = cmp;
  $('#bench', root).onclick = guard(async e => { const t = e.target; t.disabled = true; t.textContent = 'Çalışıyor…'; try { draw(await post('benchmark')); } finally { t.disabled = false; t.textContent = "Benchmark'ı çalıştır"; } });
  draw(b); await cmp();
}
