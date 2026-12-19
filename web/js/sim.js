// Islemci simulatoru ekrani. Her dugme sunucudaki CPU nesnesini ilerletir, donen durum cizilir.
import { $, $$, api, post, guard, esc, n, codeTable } from './util.js';
import { diagram, highlight } from './datapath.js';
import { bitFields } from './fields.js';

const STAGE = { FETCH: 'Getirme', DECODE: 'Çözme', OPREAD: 'İşlenen okuma', EXEC: 'Yürütme', MEM: 'Bellek', WB: 'Geri yazma', WB2: 'Geri yazma 2', PCUPD: 'PC güncelleme' };
const h = v => '0x' + (v >>> 0).toString(16).toUpperCase();

// Bir mikro islem kaydinin Turkce aciklamasi (yalnizca kayittaki degerlerle)
function explain(e) {
  const s = e.sig;
  switch (e.stage) {
    case 'FETCH': return e.fromPrefetch ? `Komut öngetirme tamponundan alındı, ek döngü harcanmadı: IR ← ${e.ir}.` : `IR ← KomutBelleği[${h(e.pc)}] = ${e.ir}.`;
    case 'DECODE': return `${e.ir} çözüldü: ${e.disasm}. Kontrol birimi bu işlem kodunun kontrol kelimesini seçti.`;
    case 'OPREAD': {
      const r = [e.regA >= 0 && `A ← R${e.regA} = ${e.valA}`, e.regB >= 0 && `B ← R${e.regB} = ${e.valB}`].filter(Boolean);
      return r.length ? `Yazmaç öbeğinden okundu: ${r.join(', ')} (çözme ile aynı döngü).` : 'Bu komut yazmaç okumaz.';
    }
    case 'EXEC': {
      const p = [];
      if (s.ALUEnable) p.push(`ALU ${s.ALUOp}: ${[s.ALUSrcA !== '-' && e.aluA, s.ALUSrcB !== '-' && e.aluB].filter(x => x !== false).join(', ')} → ${e.aluOut}`);
      if (s.FlagWrite) p.push(`bayraklar Z=${+e.Z} N=${+e.N} V=${+e.V}`);
      if (s.Branch) p.push(`koşul ${e.take ? 'sağlandı, dallanılacak' : 'sağlanmadı'}; hedef ${h(e.target)}`);
      if (s.Jump) p.push(`koşulsuz dallanma, hedef ${h(e.target)}`);
      if (e.disasm.startsWith('CMIN')) p.push(e.take ? 'aday daha küçük, iki yazmaç güncellenecek' : 'aday daha küçük değil, geri yazma atlanır');
      return p.length ? p.join('; ') + '.' : 'Bu komut için yürütme işi yok.';
    }
    case 'MEM': return s.MemRead ? `VeriBelleği[${h(e.memAddr)}] okundu: ${e.memData}.` : `VeriBelleği[${h(e.memAddr)}] ← ${e.memData}.`;
    case 'WB': return `R${e.wbReg} ← ${e.wbVal} (kaynak: ${s.WBSel})${e.wbReg === 0 ? '; R0 sabit sıfırdır, yazma yok sayılır' : ''}${e.regC >= 0 ? `; aynı döngüde R${e.regC} = ${e.valC} okundu` : ''}.`;
    case 'WB2': return `R${e.wbReg} ← ${e.wbVal} (CMIN'in ikinci yazması).`;
    default: return !s.PCWrite ? 'HALT: işlemci durdu.' : `PC ← ${h(e.nextPc)} (${s.PCSrc}). ` + (e.prefetchFlushed ? `Öngetirilen ${h(e.prefetchAddr)} atıldı.` : e.prefetchIssued ? `Aynı döngüde ${h(e.prefetchAddr)} öngetirildi.` : e.portConflict ? 'Bellek kapısı dolu, öngetirme yapılamadı.' : '');
  }
}

export async function show(root) {
  let prog = await api('sim/program'), st = await api('sim/state'), mem = null, maddr = '0x2000';
  let sel = null, kind = 'step', timer = null, alive = true;
  root.innerHTML = `
  <div class="head"><h1>İşlemci simülasyonu</h1><span id="title" class="muted small"></span></div>
  <div class="card"><div class="row">
      <div class="seg" id="load"><button data-m="A">Mod A yükle</button><button data-m="B">Mod B yükle</button><button data-m="C">Mod C yükle</button></div>
      <button id="run" class="primary">Çalıştır</button><button data-op="micro">Sonraki mikro işlem</button><button data-op="cycle">Sonraki döngü</button><button data-op="step">Sonraki komut</button><button id="end">Sonuna kadar</button><button id="reset">Sıfırla</button>
      <label class="small">Hız <select id="rate"><option value="1">saniyede 1 komut</option><option value="4" selected>saniyede 4 komut</option><option value="15">saniyede 15 komut</option><option value="200">saniyede 200 komut</option></select></label>
    </div><div id="status" style="margin-top:10px"></div></div>
  <div class="card"><div class="scroll" id="dia"></div>
    <div><span class="key"><i class="ln" style="background:var(--data)"></i>Veri yolu</span><span class="key"><i class="ln" style="background:var(--addr)"></i>Adres yolu</span><span class="key"><i class="ln" style="background:var(--ctrl)"></i>Kontrol yolu</span><span class="small muted">Kalın çizilen parçalar son adımda gerçekten kullanılanlardır.</span></div></div>
  <div class="simgrid">
    <div><div class="card" id="cur"></div><div class="card"><h2>Yazmaç öbeği</h2><div class="regs" id="regs"></div><p class="small muted" style="margin:8px 0 0">Mavi: okundu. Yeşil: yazıldı.</p></div></div>
    <div><div class="card"><h2>Program</h2><p class="small muted">Kesme noktası koymak veya kaldırmak için bir satıra tıklayın.</p><div id="code"></div></div>
      <div class="card"><h2>Sayaçlar</h2><dl class="kv" id="ctr"></dl></div></div></div>
  <div class="card"><div class="head"><h2>Veri belleği</h2><div class="row"><label class="small">Adres <input id="maddr" value="0x2000" size="9" class="mono" aria-label="Gösterilecek veri belleği adresi"></label><button id="mgo">64 kelimeyi göster</button></div></div>
    <div id="mwin"></div><div id="mtouch"></div><div id="mem"></div>
    <p class="small muted" style="margin:8px 0 0">Simülatör sunucuda tek bir oturum tutar: iki sekme ya da iki kullanıcı aynı anda kullanırsa aynı işlemci durumunu paylaşırlar.</p></div>
  <div class="card"><details id="own"><summary>Kendi assembly programını dene</summary>
    <div class="row" style="margin:8px 0"><label class="small">Örnek <select id="sample"><option value="toplam">1…5 toplamı (Base)</option><option value="enkucuk">En küçük eleman (LDX, CMIN)</option><option value="bitsay">Boş bitleri say (BTEST)</option></select></label>
      <label class="small"><input type="checkbox" id="enh"> ParkISA Enhanced</label><button id="asm" class="primary">Birleştir ve yükle</button></div>
    <textarea id="src" spellcheck="false" aria-label="Assembly kaynak kodu"></textarea></details></div>
  <p class="small muted">Getirme, yürütme, bellek ve geri yazma birer saat döngüsüdür. İşlenen okuma çözme döngüsünü, PC güncelleme ise komutun son döngüsünü paylaşır; bu yüzden bir mikro işlem her zaman yeni bir döngü başlatmaz.</p>`;

  function drawProgram() {
    $('#title', root).textContent = `${prog.title}, ${prog.enhanced ? 'ParkISA Enhanced' : 'ParkISA Base'}, ${prog.code.length} komut`;
    $('#dia', root).innerHTML = diagram(prog.harvard);
    $('#code', root).innerHTML = codeTable(prog.code, prog.lines.length ? { comments: prog.lines } : {});
    $('#code .code', root).style.maxHeight = '430px';
  }
  // Son dugmeye gore gosterilecek mikro islemler
  function visible() {
    const ev = st.events, last = ev[ev.length - 1];
    if (!last) return [];
    if (sel !== null && ev[sel]) return [ev[sel]];
    return kind === 'micro' ? [last] : kind === 'cycle' ? ev.filter(e => e.cycle === last.cycle) : ev;
  }
  function draw() {
    const ev = st.events, last = ev[ev.length - 1], shown = visible();
    highlight($('#dia svg', root), shown);
    const pc = last ? last.pc : st.pc, ins = prog.code[pc / 4], names = {}, rd = new Set(), wr = new Set(), sigs = {};
    prog.regs.forEach(r => { (names[r.reg] ??= []).push(r.name); });
    for (const e of shown) {
      [e.regA, e.regB, e.regC].forEach(r => r >= 0 && rd.add(r));
      if (e.wbReg > 0) wr.add(e.wbReg);
      for (const [k, v] of Object.entries(e.sig)) if (!(k in sigs) || (v !== false && v !== '-')) sigs[k] = v;
    }
    $('#status', root).innerHTML = st.fault ? `<span class="tag bad">Hata: ${esc(st.fault)}</span>` : st.halted ? '<span class="tag good">Program tamamlandı (HALT)</span>' : st.breakHit ? '<span class="tag warn">Kesme noktasında durdu</span>' : `<span class="small muted">Sıradaki aşama: ${STAGE[st.nextStage] ?? st.nextStage}</span>`;
    $('#cur', root).innerHTML = !last ? '<h2>Etkin komut</h2><p style="margin:0">Program yüklendi, PC = 0. Başlamak için "Sonraki döngü" veya "Sonraki komut" düğmesine basın.</p>' : `<h2>Etkin komut</h2>
      <p class="mono" style="font-size:1.05rem;margin:0"><b>${esc(ins?.text ?? last.disasm)}</b></p><p class="small muted">${esc(ins?.semantics ?? '')}<br>adres ${h(pc)}, makine kodu ${last.ir}</p>
      ${ins ? bitFields(ins.bin, ins.fmt) : ''}
      <h3>Aşamalar</h3><div class="chips">${ev.map((e, i) => `<button data-ev="${i}" aria-pressed="${shown.includes(e)}">${STAGE[e.stage]} <small>${e.fromPrefetch ? 'ek döngü yok' : 'döngü ' + n(e.cycle)}</small></button>`).join('')}</div>
      <ul class="small" style="padding-left:18px;margin:10px 0">${shown.map(e => `<li>${esc(explain(e))}</li>`).join('')}</ul>
      <h3>Kontrol sinyalleri</h3><div class="sigs">${Object.entries(sigs).map(([k, v]) => { const on = v !== false && v !== '-'; return `<span class="${on ? 'on' : ''}">${k}${typeof v === 'string' && on ? '=' + v : ''}</span>`; }).join('')}</div>`;
    $('#regs', root).innerHTML = st.regs.map((v, i) => `<div class="${wr.has(i) ? 'wr' : rd.has(i) ? 'rd' : ''}"><small title="${esc((names[i] || []).join(', '))}">R${i}${i === 0 ? ' = 0' : names[i] ? ' ' + esc(names[i].join(', ')) : ''}</small>${v}</div>`).join('') +
      `<div><small>Bayraklar</small>Z${+st.Z} N${+st.N} V${+st.V}</div><div><small>PC</small>${h(st.pc)}</div><div><small>IR</small>${st.ir.replace('0x', '')}</div>${st.prefetch.enabled ? `<div><small>Öngetirme</small>${st.prefetch.valid ? h(st.prefetch.addr) : 'boş'}</div>` : ''}`;
    const c = st.ctr;
    $('#ctr', root).innerHTML = [['Saat döngüsü', n(c.cycles)], ['Yürütülen komut', n(c.executed)], ['Komut belleği okuma', n(c.imemReads)], ['Veri okuma', n(c.dmemReads)], ['Veri yazma', n(c.dmemWrites)], ['Dallanma (alınan)', `${n(c.branches)} (${n(c.taken)})`], ['Öngetirme isabeti / atılan', `${n(c.prefetchHits)} / ${n(c.prefetchFlushes)}`]].map(([k, v]) => `<dt>${k}</dt><dd>${v}</dd>`).join('');
    $$('#code tr.pc', root).forEach(r => r.classList.remove('pc'));
    const row = $(`#code tr[data-i="${pc / 4}"]`, root);
    if (row) {
      row.classList.add('pc');
      const b = $('#code .code', root), d = row.offsetTop - b.scrollTop;
      if (d < 20 || d > b.clientHeight - 40) b.scrollTop = row.offsetTop - b.clientHeight / 2;
    }
    $$('#code tr[data-i]', root).forEach(r => r.classList.toggle('brk', st.breaks.includes(+r.dataset.i)));
    drawMem(shown);
  }
  function drawMem(shown) {
    if (!mem) return;
    const rdA = new Set(), wrA = new Set();
    for (const e of shown) if (e.stage === 'MEM') (e.sig.MemWrite ? wrA : rdA).add(e.memAddr);
    const cls = a => wrA.has(a) ? 'wr' : rdA.has(a) ? 'rdm' : '';
    const w = mem.window;
    $('#mwin', root).innerHTML = w ? `<h3>${h(w.addr)} adresinden 64 kelime <span class="small muted">(veri belleği ${n(mem.size)} bayt${mem.harvard ? ', komut belleğinden ayrı' : ', program ile ortak'})</span></h3><div class="scroll"><table class="mono small"><tbody>${Array.from({ length: Math.ceil(w.words.length / 8) }, (_, r) => `<tr><th>${h(w.addr + r * 32)}</th>${w.words.slice(r * 8, r * 8 + 8).map((v, i) => `<td class="r ${cls(w.addr + r * 32 + i * 4)}">${v}</td>`).join('')}</tr>`).join('')}</tbody></table></div>` : '';
    $('#mtouch', root).innerHTML = mem.touched.length ? `<details><summary>Programın okuduğu veya yazdığı adresler (${n(mem.touched.length)})</summary><div class="words">${mem.touched.slice(0, 256).map(t => `<span class="${cls(t.addr)}" title="${h(t.addr)}">${h(t.addr)}: ${t.value}</span>`).join('')}${mem.touched.length > 256 ? '<span class="muted">…</span>' : ''}</div></details>` : '<p class="small muted">Program henüz veri belleğine erişmedi.</p>';
    $('#mem', root).innerHTML = mem.symbols.length ? `<div class="scroll"><table><thead><tr><th>Alan</th><th>Adres</th><th>İçerik</th></tr></thead><tbody>${mem.symbols.map(s => `<tr><td style="min-width:150px"><code>${esc(s.name)}</code><br><span class="small muted">${esc(s.desc)}</span></td><td class="mono">${h(s.addr)}</td><td><div class="words">${s.words.slice(0, 80).map((v, i) => { const a = s.addr + i * 4; return `<span class="${wrA.has(a) ? 'wr' : rdA.has(a) ? 'rdm' : ''}" title="${esc(s.name)}[${i}]">${v}</span>`; }).join('')}${s.count > Math.min(80, s.words.length) ? `<span class="muted">+${n(s.count - Math.min(80, s.words.length))} kelime</span>` : ''}</div></td></tr>`).join('')}</tbody></table></div>` : '<p class="muted small">Bu program veri alanı tanımlamıyor.</p>';
  }
  const refresh = async s => {
    if (!mem || s.halted || s.events.some(e => e.stage === 'MEM')) mem = await api('sim/memory?addr=' + encodeURIComponent(maddr));
    st = s; sel = null;
    if (alive) draw();
  };
  const stop = () => { clearTimeout(timer); timer = null; if (alive) $('#run', root).textContent = 'Çalıştır'; };
  async function tick() {
    const r = +$('#rate', root).value, batch = r > 15 ? 20 : 1;
    try { kind = 'step'; await refresh(await post('sim/run?n=' + batch)); } catch { return stop(); }
    if (!alive || timer === null) return;
    if (st.halted || st.breakHit) return stop();
    timer = setTimeout(tick, 1000 * batch / r);
  }
  const reload = async p => { stop(); prog = p; mem = null; drawProgram(); await refresh(await api('sim/state')); };

  root.addEventListener('click', guard(async e => {
    const t = e.target.closest('button, #code tr[data-i]');
    if (!t) return;
    if (t.dataset.m) return reload(await post('sim/load?mode=' + t.dataset.m));
    if (t.dataset.ev) { sel = +t.dataset.ev; return draw(); }
    if (t.dataset.op) { stop(); kind = t.dataset.op; return refresh(await post('sim/' + t.dataset.op)); }
    if (t.dataset.i) return refresh(await post('sim/break?i=' + t.dataset.i));
    if (t.id === 'run') { if (timer) return stop(); t.textContent = 'Duraklat'; timer = setTimeout(tick, 0); }
    if (t.id === 'end') { stop(); kind = 'step'; return refresh(await post('sim/run?n=5000000')); }
    if (t.id === 'mgo') { maddr = $('#maddr', root).value.trim() || '0'; mem = await api('sim/memory?addr=' + encodeURIComponent(maddr)); return draw(); }
    if (t.id === 'reset') { stop(); mem = null; return refresh(await post('sim/reset')); }
    if (t.id === 'asm') { await reload(await post('sim/source?enhanced=' + (+$('#enh', root).checked), $('#src', root).value)); scrollTo(0, 0); }
  }));
  const sample = guard(async () => { const v = $('#sample', root).value; $('#src', root).value = (await api('sample?name=' + v)).source; $('#enh', root).checked = v !== 'toplam'; });
  $('#sample', root).onchange = sample; sample();
  drawProgram(); await refresh(st);
  return () => { alive = false; clearTimeout(timer); };
}
