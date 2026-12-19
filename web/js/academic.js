// Mimari, komut seti, assembly, yapay zeka ve akis ekranlari. Hepsi ayni calistirma hattinin verisini gosterir.
import { $, $$, api, esc, n, f, pct, spaceName, codeTable, guard } from './util.js';
import { diagram } from './datapath.js';
import { bitFields } from './fields.js';
import { scatter } from './charts.js';

const STAGE = { FETCH: 'Getirme', DECODE: 'Çözme', OPREAD: 'İşlenen okuma', EXEC: 'Yürütme', MEM: 'Bellek', WB: 'Geri yazma', WB2: 'Geri yazma 2', PCUPD: 'PC' };
const scenario = p => `${p.nodes} düğüm, ${p.spaces} yer`;
const rows = list => list.map(r => `<tr>${r.map((c, i) => `<td>${i ? c : `<b>${c}</b>`}</td>`).join('')}</tr>`).join('');

export async function architecture(root) {
  root.innerHTML = `<h1>Mimari</h1><p class="lead">ParkISA, RISC ilkelerinden esinlenen, 32 bit sabit uzunlukta komutlar kullanan çok döngülü bir eğitim işlemcisidir. İki yapılandırması aynı komut kodlamasını paylaşır.</p>
  <div class="row" style="margin-bottom:12px"><div class="seg" id="cfg"><button data-c="0">ParkISA Base</button><button data-c="1">ParkISA Enhanced</button></div></div>
  <div class="card"><div class="scroll" id="d"></div><span class="key"><i class="ln" style="background:var(--data)"></i>Veri yolu</span><span class="key"><i class="ln" style="background:var(--addr)"></i>Adres yolu</span><span class="key"><i class="ln" style="background:var(--ctrl)"></i>Kontrol yolu</span></div>
  <div class="card"><h2>İki yapılandırmanın farkı</h2><div class="scroll"><table><thead><tr><th>Özellik</th><th>Base (Mod A)</th><th>Enhanced (Mod B ve C)</th><th>Neden</th></tr></thead><tbody>${rows([
    ['Bellek', '64 KB tümleşik, tek kapı', '16 KB komut + 64 KB veri, ayrı kapılar', 'STORE sırasında da komut öngetirilebilir; program ve veri paralel yüklenir'],
    ['Öngetirme', 'Yok', 'Tek kelimelik tampon', 'Getirme döngüsü önceki komutun son döngüsüyle örtüşür'],
    ['Komutlar', '24 temel komut', '24 temel + 8 özel komut', 'Park programında en sık yinelenen kalıplar kısalır'],
    ['Adres üretimi', 'rs1 + imm', 'rs1 + imm ya da rs1×4 + imm', 'dizi[i] erişimi tek komuta iner'],
    ['Dallanma', 'CMP, sonra bayrak okuyan Bxx', 'Ek olarak kaynaşık CBxx', 'Karşılaştırma ve karar aynı yürütme döngüsünde'],
    ['Geri yazma kaynağı', 'ALU, bellek', 'ALU, bellek, A, C', 'CMIN iki yazmacı ardışık iki döngüde yazar'],
    ['Veri gösterimi', 'Alan başına bir kelime', 'Paketli kenar ve yer kayıtları, isteğe bağlı doluluk bitleri', 'Daha az bellek erişimi ve aktarım']])}</tbody></table></div></div>
  <div class="grid2"><div class="card"><h2>Yürütme döngüsü</h2><div class="scroll"><table><thead><tr><th>Aşama</th><th>Döngü</th><th>İş</th></tr></thead><tbody>${rows([
    ['Getirme', '1 veya 0', 'IR ← komut belleği[PC]. Öngetirme isabetinde ek döngü yoktur.'], ['Çözme', '1', 'İşlem kodu kontrol kelimesini seçer.'], ['İşlenen okuma', 'çözmeyle aynı', 'En fazla iki yazmaç okunur.'], ['Yürütme', '1', 'ALU işlemi, dallanma kararı ve hedef adresi.'], ['Bellek', '1', 'Yalnızca LOAD, STORE, LDX, STX.'], ['Geri yazma', '1 (CMIN: 0 veya 2)', 'Sonuç yazmaç öbeğine yazılır.'], ['PC güncelleme', 'son döngüyle aynı', 'PC ← PC+4 ya da dallanma hedefi; öngetirme başlar.']])}</tbody></table></div></div>
  <div class="card"><h2>Temel kurallar</h2><ul><li>16 adet 32 bit yazmaç; R0 sabit sıfırdır.</li><li>Bellek bayt adresli, little-endian; yalnızca 4'ün katına hizalı kelime erişimi.</li><li>Dallanma hedefi = PC + 4 + ofset × 4.</li><li>Z, N, V bayrakları yalnızca CMP ile değişir.</li><li>Tanımsız işlem kodu, sıfır olmayan ayrılmış bit, hizasız veya sınır dışı erişim işlemciyi hata iletisiyle durdurur.</li><li>Sıfırlama yazmaçları, bayrakları, PC'yi ve sayaçları temizler; belleği korur.</li></ul></div></div>`;
  const set = c => { $('#d', root).innerHTML = diagram(!!c, true); $$('#cfg button', root).forEach(b => b.setAttribute('aria-pressed', +b.dataset.c === c)); };
  $('#cfg', root).onclick = e => { if (e.target.dataset.c) set(+e.target.dataset.c); };
  set(1);
}

const CUSTOM = [
  ['LDX', 'SHLI t, i, 2\nLOAD rd, [t+taban]', 'dizi[i] okuması Dijkstra ve yer taramasında sürekli geçer.', 'Yalnızca 4 baytlık elemanlar; taban, komutun 18 bitlik sabitine sığmalıdır.'],
  ['STX', 'SHLI t, i, 2\nSTORE rd, [t+taban]', 'dist[v], prev[v] ve vis[u] güncellemeleri.', 'LDX ile aynı.'],
  ['CMIN', 'CMP aday, eniyi\nBGE atla\nMOV eniyi, aday\nMOV etiket, adayEtiket\natla:', 'En küçük mesafeli düğümü ve en yakın yeri arayan döngülerin çekirdeği.', 'Döngü sayısı veriye bağlıdır (3 veya 5). Yalnızca "küçükse" koşulu; eşitlikte eski değer korunur.'],
  ['BTEST', 'SHR rd, kelime, i\nANDI rd, rd, 1', 'Bit paketli doluluk bilgisini okumak için.', 'Bit numarasının alt 5 biti kullanılır; bit yazan bir karşılığı yoktur.'],
  ['CBEQ, CBNE, CBLT, CBGE', 'CMP ra, rb\nBxx etiket', 'Programdaki karşılaştırmaların hemen ardından dallanma gelir.', 'Ofset 18 bittir; Z, N, V bayraklarını güncellemez.'],
];
export async function isa(root) {
  const list = await api('isa');
  root.innerHTML = `<h1>Komut seti</h1><p class="lead">${list.length} komut. Özel komutları (işlem kodu 0x20 ve üzeri) yalnızca ParkISA Enhanced tanır. Örneklerin makine kodu, çalışan assembler'dan gelir.</p>
  <div class="row" style="margin-bottom:12px"><div class="seg" id="flt"><button data-f="all">Tümü</button><button data-f="base">Temel</button><button data-f="custom">Özel</button></div></div>
  <div class="card"><div class="scroll"><table><thead><tr><th>Komut</th><th>Kod</th><th style="min-width:220px">Anlam</th><th style="min-width:330px">Örnek ve makine kodu</th><th style="min-width:200px">Aşamalar ve kontrol sinyalleri</th><th class="r">Döngü</th></tr></thead><tbody id="rows"></tbody></table></div></div>
  <div class="card"><h2>Özel komutların gerekçesi</h2><div class="scroll"><table><thead><tr><th>Komut</th><th>Base karşılığı</th><th>Neden eklendi</th><th>Sınırlılığı</th></tr></thead><tbody>${CUSTOM.map(v => `<tr><td><code>${v[0]}</code></td><td><pre class="mono" style="margin:0">${esc(v[1])}</pre></td><td>${v[2]}</td><td>${v[3]}</td></tr>`).join('')}</tbody></table></div></div>`;
  const draw = flt => {
    $$('#flt button', root).forEach(b => b.setAttribute('aria-pressed', b.dataset.f === flt));
    $('#rows', root).innerHTML = list.filter(i => flt === 'all' || i.custom === (flt === 'custom')).map(i => `<tr><td><b class="mono">${i.name}</b><br><span class="tag ${i.custom ? 'custom' : ''}">${i.custom ? 'özel' : esc(i.category)}</span></td><td class="mono">0x${i.opcode.toString(16).toUpperCase().padStart(2, '0')}</td>
      <td><span class="mono">${esc(i.semantics)}</span><br><span class="small muted">${esc(i.desc)}</span></td><td><code>${esc(i.example)}</code> <span class="mono muted">${i.hex}</span>${bitFields(i.bin, i.fmt)}</td>
      <td class="small">${i.stages.map(s => STAGE[s] ?? s).join(' → ')}<br><span class="muted">${Object.entries(i.control).filter(([, v]) => v !== false && v !== '-').map(([k, v]) => v === true ? k : `${k}=${v}`).join(', ')}</span></td><td class="r">${i.cycles === i.cyclesTaken ? i.cycles : `${i.cycles} / ${i.cyclesTaken}`}</td></tr>`).join('');
  };
  $('#flt', root).onclick = e => { if (e.target.dataset.f) draw(e.target.dataset.f); };
  draw('all');
}

export async function assembly(root) {
  const data = {}, get = async m => data[m] ??= await api('program?mode=' + m);
  let left = 'A:final', right = 'C:final', bin = false;
  const [, , C] = await Promise.all(['A', 'B', 'C'].map(get));
  const opts = [['A:final', 'Mod A: geleneksel assembly'], ['B:final', 'Mod B: Komut Motoru çıktısı'], ['C:conventional', 'Mod C: Komut Motoru öncesi'], ['C:final', 'Mod C: yapay zekânın seçtiği program']];
  root.innerHTML = `<h1>Assembly</h1><p class="lead">Son yer atamasının programı (${scenario(C)}). Her satırda adres, onaltılık makine kodu, komut, yürütülme sayısı ve komutun ait olduğu algoritma adımı bulunur.</p>
  <div class="card"><div class="row"><label class="small"><input type="checkbox" id="bin"> İkili makine kodunu göster</label><span class="small muted">Bir satırın üzerine gelince aynı algoritma adımından üretilen komutlar işaretlenir. Yeşil komutlar ParkISA'ya özeldir. Komutu çalışırken izlemek için <a href="#simulasyon">işlemci simülasyonunu</a> açın.</span></div></div>
  <div class="grid2" id="cols"></div>
  <div class="grid2"><div class="card"><h2>Üst düzey algoritma (Mod C)</h2><div class="pseudo" data-p="C">${C.lines.map((l, i) => `<div data-line="${i}">${esc(l)}</div>`).join('')}</div></div>
  <div class="card"><h2>Ara gösterim (Mod C)</h2><div class="pseudo" data-p="C">${C.ir.map(o => `<div data-line="${o.line}">${esc(o.text)}</div>`).join('')}</div></div></div>`;
  const col = (side, v) => {
    const [m, k] = v.split(':'), p = data[m], list = p[k];
    return `<div class="card"><div class="row" style="margin-bottom:8px"><select data-side="${side}" aria-label="Gösterilen program">${opts.map(o => `<option value="${o[0]}" ${o[0] === v ? 'selected' : ''}>${o[1]}</option>`).join('')}</select><span class="small muted">${list.length} komut${k === 'final' ? `, ${n(p.metrics.executed)} yürütme, ${n(p.metrics.cycles)} döngü` : ''}</span></div><div data-p="${m}">${codeTable(list, { bin, comments: p.lines, profile: k === 'final' ? p.profile : null })}</div></div>`;
  };
  const draw = () => { $('#cols', root).innerHTML = col('l', left) + col('r', right); };
  root.addEventListener('change', e => {
    if (e.target.id === 'bin') bin = e.target.checked;
    else if (e.target.dataset.side === 'l') left = e.target.value; else if (e.target.dataset.side === 'r') right = e.target.value;
    draw();
  });
  root.addEventListener('pointerover', e => {
    const r = e.target.closest('[data-line]');
    $$('.hl', root).forEach(x => x.classList.remove('hl'));
    if (!r || r.dataset.line < 0) return;
    $$(`[data-p="${r.closest('[data-p]').dataset.p}"] [data-line="${r.dataset.line}"]`, root).forEach(x => x.classList.add('hl'));
  });
  draw();
}

export async function ai(root) {
  const [C, M] = await Promise.all([api('program?mode=C'), api('model')]);
  const a = C.ai, ev = M.evaluation, I = M.instr, ie = I.evaluation, onPath = new Set();
  if (M.ready) for (let i = 0; ;) { onPath.add(i); const nd = M.nodes[i]; if (nd.feature < 0) break; i = a.features[nd.feature].value <= nd.threshold ? nd.left : nd.right; }
  const g3 = v => Number(v).toLocaleString('tr-TR', { maximumSignificantDigits: 4 });
  const tree = k => {
    const nd = M.nodes[k], c = onPath.has(k) ? 'on' : '';
    return nd.feature < 0 ? `<li><span class="${c}">→ <code>${esc(M.codes[nd.best])}</code> <span class="muted">(${n(nd.samples)} örnek)</span></span></li>`
      : `<li><span class="${c}">${esc(M.features[nd.feature])} ≤ ${g3(nd.threshold)} ise</span><ul>${tree(nd.left)}</ul></li><li><span class="muted">değilse</span><ul>${tree(nd.right)}</ul></li>`;
  };
  const itree = (t, k = 0) => {
    const nd = t.nodes[k];
    return nd.feature < 0 ? `<li>→ <code>${esc(t.candidates[nd.best])}</code> <span class="muted">(${n(nd.samples)} örnek)</span></li>`
      : `<li>${esc(I.features[nd.feature])} ≤ ${g3(nd.threshold)} ise<ul>${itree(t, nd.left)}</ul></li><li><span class="muted">değilse</span><ul>${itree(t, nd.right)}</ul></li>`;
  };
  const ch = a.strategies.find(s => s.id === a.chosen), groups = {};
  C.transforms.forEach(t => (groups[t.pass] ??= []).push(t));
  const changed = C.sites.filter(d => d.applied).length;
  const siteRow = (d, i) => `<details class="site" data-key="${d.key}" ${i === 0 ? 'open' : ''}><summary><span class="tag">${esc(d.kind)}</span> <b>${esc(d.roleName)}</b> <code>${esc(d.label)}</code> → <b>${esc(d.chosenName)}</b>${d.applied ? ' <span class="tag custom">uygulandı</span>' : ''}${d.chosen !== d.fixedChoice ? ' <span class="tag warn">sabit kuraldan farklı</span>' : ''}<span class="small muted"> · ${n(d.executions)} kez yürütüldü</span></summary>
    <div class="grid2"><div><h3>Öznitelikler (çalıştırmadan önce)</h3><table class="small"><tbody>${d.features.map((x, j) => `<tr><td>${esc(x.name)}</td><td class="r">${j === 0 ? esc(d.roleName) + ' (' + x.value + ')' : g3(x.value)}</td></tr>`).join('')}</tbody></table></div>
    <div><h3>Karar yolu</h3>${d.path.length ? `<ol class="small">${d.path.map(p => `<li>${esc(p)}</li>`).join('')}</ol>` : '<p class="small muted">Ağaç tek yapraktan oluşuyor: öznitelikler kararı değiştirmiyor.</p>'}
      <p class="small">Yapraktaki ${n(d.leafSamples)} eğitim örneği. Sabit kuralın seçimi: <b>${esc(d.fixedName)}</b>. Çıkarım ${f(d.inferUs, 1)} µs.</p>${d.note ? `<p class="small"><span class="tag warn">Not</span> ${esc(d.note)}</p>` : ''}
      <table class="small"><thead><tr><th>Aday</th><th>Geçerli mi?</th><th class="r">Beklenen göreli maliyet</th><th class="r">Ölçülen toplam döngü</th></tr></thead><tbody>${d.candidates.map((c, k) => `<tr ${k === d.chosen ? 'style="background:var(--accent-bg)"' : ''}><td data-tip="${esc(c.desc)}">${esc(c.name)}${k === d.chosen ? ' <span class="tag custom">seçildi</span>' : ''}</td><td>${c.valid ? '<span class="tag good">evet</span>' : '<span class="tag bad">hayır</span>'}</td><td class="r">${c.expectedRel != null ? f(c.expectedRel, 4) : '–'}</td><td class="r meas" data-k="${k}">–</td></tr>`).join('')}</tbody></table></div></div>
    <div class="grid2"><div><h3>Özgün assembly</h3><pre class="mono">${esc(d.before.join('\n'))}</pre></div><div><h3>Seçilen aday: ${esc(d.chosenName)}</h3><pre class="mono">${esc((d.candidates[d.chosen].asm.length ? d.candidates[d.chosen].asm : d.before).join('\n'))}</pre></div></div>
    ${d.candidates.filter((c, k) => k !== d.chosen && c.valid && k > 0).map(c => `<details><summary class="small">Seçilmeyen geçerli aday: ${esc(c.name)}</summary><pre class="mono">${esc(c.asm.join('\n'))}</pre></details>`).join('')}</details>`;
  const kindEval = (t, e) => e ? `<tr><td>${t}</td><td class="r">${n(e.rows)}</td><td class="r">${pct(e.accuracy)}</td><td class="r"><b>${f(e.relModel, 5)}</b></td><td class="r">${f(e.relFixed, 5)}</td><td class="r">${f(e.relDefault, 5)}</td><td class="r">${e.better} / ${e.same} / ${e.worse}</td></tr>` : '';
  root.innerHTML = `<h1>Yapay zekâ optimizasyonu</h1><p class="lead">Yapay zekâ iki ayrı yerde karar verir. İkisi de bu bilgisayarda gerçek ParkISA çalıştırmalarından öğrenilmiş küçük karar ağaçlarıdır; dış bir model ya da servis kullanılmaz. Karar her zaman çalıştırmadan önce, yalnızca özniteliklerden verilir.</p>
  <div class="card"><h2>Hangi karar kimden gelir?</h2><div class="scroll"><table><thead><tr><th>Karar</th><th>Veren</th><th>Neden</th></tr></thead><tbody>
    <tr><td><b>1. Strateji seçimi</b>: arama türü, doluluk düzeni, tarama açma (8 strateji)</td><td><span class="tag custom">öğrenilmiş</span> karar ağacı (${M.nodes.length} düğüm)</td><td class="small">En iyi strateji senaryoya göre değişir; tek bir sabit seçim her senaryoda en iyi değildir.</td></tr>
    <tr><td><b>2. Assembly dönüşümü</b>: en iç döngüyü 1/2/4 kat açma, kısa dallanma bloğunu satır içinde ya da dışarıda tutma</td><td><span class="tag custom">öğrenilmiş</span> iki maliyet ağacı (${I.ready ? I.loop.nodes.length + ' ve ' + I.branch.nodes.length + ' düğüm' : 'model yok'})</td><td class="small">Açma yürütülen komutu azaltır ama programı büyütür. Harvard yüklemesi max(kod, veri) olduğundan kazanç senaryoya göre artı ya da eksi olabilir: gerçek bir ödünleşim.</td></tr>
    <tr><td>CMIN, LDX/STX, BTEST, kaynaşık dallanma, döngü ters çevirme</td><td><span class="tag">belirlenimci kural</span></td><td class="small">Güvenlik koşulu sağlandığında her zaman kazandırır; öğrenmeye gerek yoktur.</td></tr>
    <tr><td>Gereksiz yazmaç işlemi, ölü komut silme</td><td><span class="tag">belirlenimci kural</span> (genel amaçlı)</td><td class="small">Park programında uygulanacak yer bulmaz; elle yazılan programlar için tutulur ve testlerle doğrulanır.</td></tr>
    <tr><td>Bağımlılık, canlılık, dallanma hedefi, bellek ve komut belleği sınırı denetimleri; strateji uygunluk kuralı</td><td><span class="tag">belirlenimci kural</span></td><td class="small">Model bu denetimleri hiçbir zaman atlayamaz. Geçersiz aday seçilemez.</td></tr></tbody></table></div></div>

  <h2>1. Strateji seçimi</h2>
  ${a.fallback ? `<div class="card"><span class="tag warn">Güvenli geri dönüş</span> ${esc(a.fallbackReason)}</div>` : ''}
  <div class="grid2"><div class="card"><h3>Bu senaryonun öznitelikleri</h3><table><tbody>${a.features.map(x => `<tr><td>${esc(x.name)}</td><td class="r">${g3(x.value)}</td></tr>`).join('')}</tbody></table></div>
  <div class="card"><h3>Karar: <code>${esc(ch.code)}</code></h3><p>${esc(ch.desc)}</p><h3>Ağaçta izlenen yol</h3><ol class="small">${a.path.map(p => `<li>${esc(p)}</li>`).join('')}</ol>
    ${a.fallback ? '' : `<p class="small">Bu yaprağa düşen ${n(a.leafSamples)} eğitim örneğinde seçilen strateji, her örneğin en iyi stratejisinin ortalama ${f(ch.rel, 3)} katı döngü harcadı.</p>`}<p class="small">Öznitelik çıkarma ${f(a.featureUs, 1)} µs, çıkarım ${f(a.inferUs, 1)} µs.</p></div></div>
  <div class="card"><div class="head"><h3>Stratejiler: beklenen maliyet</h3><button id="analyze">Tüm adayları ölç (analiz)</button></div><p class="small muted">Yer atamasında adaylar çalıştırılmaz. "Tüm adayları ölç" düğmesi yalnızca bu tabloyu doldurmak için 8 stratejiyi ve her komut bölgesinin her adayını gerçekten çalıştırır. Toplam döngü = işlemci + yükleme döngüsü.</p><div class="scroll"><table><thead><tr><th>Strateji</th><th>Açıklama</th><th class="r">Beklenen göreli maliyet</th><th class="r">Tahmini döngü</th><th class="r">Ölçülen döngü</th><th></th></tr></thead><tbody>
    ${a.strategies.map(s => `<tr ${s.id === a.chosen ? 'style="background:var(--accent-bg)"' : ''}><td><code>${esc(s.code)}</code></td><td class="small">${esc(s.desc)}</td><td class="r">${f(s.rel, 3)}</td><td class="r">${n(s.predicted)}</td><td class="r smeas" data-id="${s.id}">–</td><td style="white-space:nowrap">${s.id === a.chosen ? '<span class="tag custom">seçildi</span> ' : ''}${s.eligible ? '' : `<span class="tag bad" data-tip="${esc(s.why)}">uygun değil</span>`}<span class="best" data-id="${s.id}"></span></td></tr>`).join('')}</tbody></table></div></div>
  <div class="grid2"><div class="card"><h3>Strateji modeli</h3><p class="small">${n(M.trainingSamples)} eğitim senaryosunun 8 stratejiyle de çalıştırılıp ölçülmesinden öğrenildi. Mavi satırlar bu senaryonun izlediği yoldur.</p><div class="tree scroll"><ul>${M.ready ? tree(0) : '<li>Model yok. <code>parkflow train</code> çalıştırın.</li>'}</ul></div></div>
  <div class="card"><h3>Görülmemiş test senaryolarında</h3>${ev ? `<p class="small">${n(ev.nTest)} test senaryosu; parmak izi eğitim ve doğrulama kümelerinin hiçbirinde yok (${ev.dataset.overlapTrainTest} ortak). Göreli maliyette 1, her senaryoda gerçek en iyi stratejiyi bilmek demektir.</p><table><tbody>
    <tr><td>Tam en iyiyi seçme oranı</td><td class="r">${pct(ev.test.accuracy)}</td></tr><tr><td>En iyiye %2'den yakın seçim oranı</td><td class="r">${pct(ev.test.within2)}</td></tr>
    <tr><td>Göreli maliyet, yapay zekâ</td><td class="r"><b>${f(ev.test.relModel, 4)}</b></td></tr><tr><td>Göreli maliyet, en iyi sabit strateji (<code>${esc(M.codes[M.bestStatic])}</code>)</td><td class="r">${f(ev.test.relStatic, 4)}</td></tr><tr><td>Göreli maliyet, Mod B stratejisi</td><td class="r">${f(ev.test.relB, 4)}</td></tr>
    <tr><td>Döngü tahmininin ortalama mutlak hatası</td><td class="r">${pct(ev.test.mape)}</td></tr><tr><td>Sabit stratejiye göre daha iyi / aynı / daha kötü</td><td class="r">${ev.test.better} / ${ev.test.same} / ${ev.test.worse}</td></tr></tbody></table>
    <h3>Tahmin edilen ve ölçülen döngü</h3>${scatter(ev.points)}` : '<p>Değerlendirme dosyası yok. <code>parkflow train</code> çalıştırın.</p>'}</div></div>

  <h2>2. Öğrenilmiş assembly dönüşümü</h2>
  <div class="card"><p>Komut Motoru'nun belirlenimci geçişlerinden sonra program ${C.sites.length} karar bölgesi içeriyor (${esc(C.sitePolicy)} politika). Her bölge için geçerli adaylar belirlenimci olarak üretilir, öznitelikler çıkarılır, model her adayın beklenen göreli maliyetini verir ve en düşük beklenen maliyetli <i>geçerli</i> aday uygulanır. Bu senaryoda ${changed} bölge değişti. Sonra program assembler'dan geçer ve işlemcide çalışır.</p>
    <div id="sitesum" class="small muted">Her adayın ölçülen etkisi için yukarıdaki "Tüm adayları ölç" düğmesine basın.</div></div>
  <div class="card">${C.sites.map(siteRow).join('') || '<p class="muted">Karar bölgesi yok.</p>'}</div>
  <div class="grid2"><div class="card"><h3>Komut modeli</h3>${I.ready ? `<p class="small">${n(I.trainingRows)} bölge örneği, ${n(I.trainingScenarios)} eğitim senaryosu. Her örnekte adaylar, önceki bölgelerin en iyi adayı uygulanmış program üzerinde gerçekten çalıştırılıp referansla doğrulandı.</p><h3>Döngü açma ağacı</h3><div class="tree scroll"><ul>${itree(I.loop)}</ul></div><h3>Dallanma yerleşimi ağacı</h3><div class="tree scroll"><ul>${itree(I.branch)}</ul></div>` : '<p>Komut modeli yok. <code>parkflow train</code> çalıştırın.</p>'}</div>
  <div class="card"><h3>Görülmemiş test bölgelerinde</h3>${ie ? `<p class="small">Göreli maliyet: seçilen adayın toplam döngüsü / o bölgedeki en iyi adayınki. "Sabit kural" eğitimde her (strateji, tür, görev) için en iyi olan tek adaydır.</p><div class="scroll"><table class="small"><thead><tr><th>Tür</th><th class="r">Bölge</th><th class="r">En iyi aday</th><th class="r">Model</th><th class="r">Sabit kural</th><th class="r">Dönüşümsüz</th><th class="r">Sabite göre iyi / aynı / kötü</th></tr></thead><tbody>${kindEval('Döngü açma', ie.loopTest)}${kindEval('Dallanma yerleşimi', ie.branchTest)}</tbody></table></div>
    <p class="small">${I.branch.nodes.length === 1 ? "Dallanma ağacı tek yapraktır: eğitim verisinde dışarı taşıma hiçbir öznitelik bölgesinde ortalamada kazandırmadı; model ve sabit kural aynı kararı verir. " : ""}Programın tamamındaki etki <a href="#performans">performans bölümündeki C–D karşılaştırmasındadır</a>.</p>` : '<p>Değerlendirme yok.</p>'}</div></div>

  <h2>Belirlenimci dönüşümler</h2>
  <div class="card"><h3>Komut Motoru'nun uyguladığı ${C.transforms.length} dönüşüm</h3>${Object.entries(groups).map(([k, ts]) => `<details><summary>${esc(k)}: ${ts.length} yerde</summary><p class="small">${esc(ts[0].reason)}<br><b>Güvenlik koşulu:</b> ${esc(ts[0].safety)}</p><div class="scroll"><table><thead><tr><th>Önce</th><th>Sonra</th><th class="r">Komut farkı</th><th class="r">Bir geçişte döngü</th><th class="r">Yürütülme</th></tr></thead><tbody>${ts.map(t => `<tr><td><pre class="mono" style="margin:0">${esc(t.before.join('\n'))}</pre></td><td><pre class="mono" style="margin:0">${esc(t.after.join('\n'))}</pre></td><td class="r">${t.staticDelta}</td><td class="r">${t.cyclesBefore} → ${t.cyclesAfter}</td><td class="r">${n(t.executions)}</td></tr>`).join('')}</tbody></table></div></details>`).join('')}<p class="small muted" style="margin:8px 0 0">Gereksiz yazmaç işlemi ve ölü komut geçişleri genel amaçlıdır; üretilen park programında silinecek komut olmadığından burada listelenmezler. Bir geçişteki döngü, öngetirme etkisi hariç komut maliyetidir.</p></div>`;
  $('#analyze', root).onclick = guard(async e => {
    const b = e.target; b.disabled = true; b.textContent = 'Ölçülüyor…';
    try {
      const r = await api('analysis'), tot = r.strategies, best = Math.min(...tot.filter(x => x != null));
      $$('.smeas', root).forEach(td => { const v = tot[+td.dataset.id]; td.textContent = v == null ? '–' : n(v); });
      $$('.best', root).forEach(sp => { sp.innerHTML = tot[+sp.dataset.id] === best ? ' <span class="tag good">ölçülen en iyi</span>' : ''; });
      for (const s of r.sites.sites) {
        const el = $(`details.site[data-key="${s.key}"]`, root); if (!el) continue;
        const ok = s.measured.filter(x => x), lo = Math.min(...ok.map(x => x.total));
        $$('.meas', el).forEach(td => { const m = s.measured[+td.dataset.k]; td.innerHTML = m ? `${n(m.total)}${m.total === lo ? ' <span class="tag good">en iyi</span>' : ''}<br><span class="muted">${n(m.cycles)} + ${n(m.load)} yükleme, ${n(m.words)} kelime</span>` : '–'; });
      }
      $('#sitesum', root).innerHTML = `Ölçülen: tüm bölgeler dönüşümsüz <b>${n(r.sites.baseTotal)}</b> toplam döngü, modelin seçimleriyle <b>${n(r.sites.chosenTotal)}</b> (${r.sites.chosenCorrect ? 'sonuç referansla aynı' : 'SONUÇ FARKLI'}). Tablolardaki ölçümlerde her aday, diğer bölgeler dönüştürülmeden tek başına uygulanır.`;
    } finally { b.disabled = false; b.textContent = 'Tüm adayları ölç (analiz)'; }
  });
}

export async function flow(root) {
  const [A, C] = await Promise.all([api('program?mode=A'), api('program?mode=C')]);
  const packed = (p, s) => p.mode !== 'A' && ['edge', 'spInfo', 'freeBits'].includes(s.name);
  const img = p => `<div class="scroll"><table><thead><tr><th>Alan</th><th class="r">Adres</th><th class="r">Kelime</th><th>İlk kelimeler</th></tr></thead><tbody>${p.image.symbols.map(s => `<tr><td style="min-width:150px"><code>${esc(s.name)}</code>${s.input ? '' : ' <span class="tag">çalışma</span>'}<br><span class="small muted">${esc(s.desc)}</span></td><td class="r mono">0x${s.addr.toString(16).toUpperCase()}</td><td class="r">${n(s.words)}</td><td>${s.input ? `<div class="words">${s.sample.map(v => `<span>${packed(p, s) ? (v >>> 0).toString(16).toUpperCase().padStart(8, '0') : v}</span>`).join('')}${s.words > s.sample.length ? '<span class="muted">…</span>' : ''}</div>` : ''}</td></tr>`).join('')}</tbody></table></div>`;
  const m = C.metrics, bits = C.image.symbols.find(s => s.name === 'freeBits'), step = (t, v, s) => `<div><b>${t}</b><span class="num">${v}</span><p class="small muted">${s}</p></div>`;
  root.innerHTML = `<h1>Veri ve komut akışı</h1><p class="lead">Komutlar ve veriler iki ayrı motorda hazırlanır ve iki ayrı belleğe yüklenir. Değerler son yer atamasından gelir (${scenario(C)}, Mod C).</p>
  <h2>Komut İşleme Motoru</h2><div class="flow">${step('Algoritma', C.lines.length + ' satır', C.ir.length + ' ara gösterim işlemi')}${step('Geleneksel assembly', C.conventional.length + ' komut', `kural tabanlı üretim, ${f(m.codegenUs, 0)} µs`)}${step('Komut Motoru', C.final.length + ' komut', `${C.transforms.length} dönüşüm, ${f(m.optimizeUs, 0)} µs`)}${step('Assembler', n(m.codeBytes) + ' bayt', `makine kodu, ${f(m.assembleUs, 0)} µs`)}${step('Komut belleği', C.final.length + ' kelime', `Mod A'da ${A.final.length} kelime`)}</div>
  <h2>Veri İşleme Motoru</h2><div class="flow">${step('Otopark durumu', C.spaces + ' yer', C.nodes + ' düğümlü yol ağı')}${step('Veri Motoru', n(C.image.prepOps) + ' işlem', `düzenleme ve paketleme, ${f(m.dataPrepUs, 1)} µs`)}${step('Aktarılan girdi', n(m.inputBytes) + ' bayt', `geleneksel düzende ${n(A.metrics.inputBytes)} bayt`)}${step('Veri belleği', n(C.image.totalWords) + ' kelime', 'girdi ve çalışma alanları')}${step('Sonuç', spaceName(C.result.target), C.result.target >= 0 ? `${C.result.distance} m, OUT alanından okunur` : 'uygun yer yok')}</div>
  <div class="card"><p style="margin:0">Bellek kapısı döngüde bir kelime yükler. Mod A'da program ve veri tek kapıdan sırayla (${n(A.metrics.loadCycles)} döngü), Mod C'de iki kapıdan paralel (${n(m.loadCycles)} döngü) yüklenir. ${bits ? `Doluluk bilgisi yer başına bir kelime yerine toplam ${bits.words} kelimede taşınır. İşlemci bunu <code>BTEST</code> ile doğrudan okur; ayrı bir açma adımı yoktur.` : 'Yapay zekâ bu senaryoda doluluğu yer başına bir kelimede tutan düzeni seçti.'}</p></div>
  <div class="grid2"><div class="card"><h2>Geleneksel düzen (Mod A)</h2>${img(A)}</div><div class="card"><h2>Geliştirilmiş düzen (Mod C)</h2><p class="small muted">${esc(C.image.layout)}. Paketli alanlar onaltılık gösterilir.</p>${img(C)}</div></div>`;
}
