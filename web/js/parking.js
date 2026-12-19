// Otopark paneli. Butun durum (yer, rota, arac konumu) sunucudan gelir; burada yalnizca cizilir.
import { $, $$, api, post, guard, esc, n, f, spaceName } from './util.js';

const STATE = { free: 'boş', occupied: 'dolu', reserved: 'rezerve', blocked: 'hizmet dışı' };
const VEH = { enroute: 'yerine gidiyor', waiting: 'boş yer bekliyor', leaving: 'çıkıyor' };
const SW = 1.15, SH = 2.4;          // park yeri yari genislik / yari yukseklik (m)

// Kapali yol isareti: yalnizca o yol parcasinin uzerinde, kavsaklara tasmadan.
function closure(a, b) {
  const dx = b.x - a.x, dy = b.y - a.y, L = Math.hypot(dx, dy), ux = dx / L, uy = dy / L, k = Math.min(3.2, L / 4);
  const x1 = a.x + ux * k, y1 = a.y + uy * k, x2 = b.x - ux * k, y2 = b.y - uy * k, mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2, ang = Math.atan2(dy, dx) * 180 / Math.PI;
  return `<line class="closed-band" x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}"/><line class="closed-mid" x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}"/>` +
    `<rect class="barrier" x="-.4" y="-2.3" width=".8" height="4.6" rx=".2" transform="translate(${mx} ${my}) rotate(${ang})"/>`;
}
// Rotanin son noktasi park yerinin merkezidir; cizim yerin kenarinda biter (rota degismez, yalnizca numara ortulmez).
function trimToSpace(pts, sp) {
  if (pts.length < 2) return pts;
  const [ex, ey] = pts[pts.length - 1], [px, py] = pts[pts.length - 2], dx = ex - px, dy = ey - py, L = Math.hypot(dx, dy);
  if (L < 1e-6) return pts;
  const ux = dx / L, uy = dy / L, back = Math.min(Math.abs(ux) > 1e-9 ? SW / Math.abs(ux) : Infinity, Math.abs(uy) > 1e-9 ? SH / Math.abs(uy) : Infinity);
  if (back >= L) return pts;
  return [...pts.slice(0, -1), [ex - ux * (back + .25), ey - uy * (back + .25)]];
}
const turn = (a, b) => ((b - a + 540) % 360) - 180;   // en kisa donus acisi

export async function show(root) {
  let map = await api('map'), state = await api('state'), alive = true, timer, raf;
  let seq = 0;                     // eski bir sorgunun yeni bir eylemin sonucunu ezmesini onler
  const cars = new Map();          // id -> {el, x, y, h, hedef}

  root.innerHTML = `
  <div class="head"><h1>Otopark</h1>
    <div class="row"><span class="small muted">İşlemci modu</span>
      <div class="seg" id="mode">${[['A', 'Geleneksel mimari'], ['B', 'Geliştirilmiş mimari'], ['C', 'Geliştirilmiş mimari + yapay zekâ']].map(([m, t]) => `<button data-m="${m}" data-tip="${t}">Mod ${m}</button>`).join('')}</div></div></div>
  <div class="stats" id="stats"></div>
  <div class="park">
    <div class="card mapcard"><div id="mapwrap"></div>
      <div style="margin-top:8px">
        <span class="key"><i style="background:var(--free-bg);border:1px solid var(--free)"></i>Boş</span><span class="key"><i style="background:var(--occ)"></i>Dolu</span>
        <span class="key"><i style="background:var(--res-bg);border:1px dashed var(--res)"></i>Rezerve</span><span class="key"><i style="background:repeating-linear-gradient(45deg,#fae3e1 0 3px,#eab3ae 3px 5px);border:1px solid var(--bad)"></i>Hizmet dışı</span>
        <span class="key"><svg width="20" height="12" aria-hidden="true"><rect x="0" y="2" width="20" height="8" fill="rgba(179,55,47,.18)"/><rect x="8" y="0" width="4" height="12" rx="1" fill="var(--bad)"/></svg>Kapalı yol</span>
        <span class="key"><svg width="22" height="10" aria-hidden="true"><path d="M1 5H15" stroke="var(--accent)" stroke-width="2.4"/><path d="M14 1l7 4-7 4z" fill="var(--accent)"/></svg>Hesaplanan rota</span>
        <span class="key"><svg width="14" height="14" aria-hidden="true"><circle cx="7" cy="7" r="6" fill="#fff" stroke="var(--ink)"/><text x="7" y="10.5" font-size="9" font-weight="700" text-anchor="middle" fill="var(--ink)">3</text></svg>Aynı noktada sıradaki araç sayısı</span></div>
      <p class="small muted" style="margin:6px 0 0">Durumunu değiştirmek için bir park yerine, açıp kapatmak için bir yola tıklayın.</p>
      <div id="pop" class="pop" hidden></div></div>
    <div>
      <div class="card"><h2>Araç girişi</h2><div class="row" id="gates"></div>
        <h3>Trafik</h3><div class="row"><button id="t5">5 araç gönder</button><button id="o5">5 araç çıkar</button><button id="auto"></button></div>
        <h3>Canlandırma hızı</h3><div class="seg" id="speed">${[1, 2, 4].map(v => `<button data-v="${v}">${v}×</button>`).join('')}</div></div>
      <div class="card" id="last"></div>
      <div class="card"><h2>Olaylar</h2><ul class="log" id="log"></ul></div>
      <div class="card"><h2>Senaryo</h2><div class="row"><select id="layout" aria-label="Otopark boyutu"><option value="kucuk">Küçük, 32 yer</option><option value="orta">Orta, 72 yer</option><option value="buyuk">Büyük, 200 yer</option></select>
        <label class="small">Doluluk % <input id="occ" type="number" min="0" max="100" value="45" style="width:72px"></label><button id="reset">Sıfırla</button></div></div>
    </div></div>`;

  function drawMap() {
    const xs = map.nodes.map(p => p.x), ys = map.nodes.map(p => p.y);
    const x0 = Math.min(...xs) - 5, x1 = Math.max(...xs) + 5, y0 = Math.min(...ys) - 10, y1 = Math.max(...ys) + 10;
    const L = (e, c, extra = '') => `<line class="${c}" x1="${map.nodes[e.a].x}" y1="${map.nodes[e.a].y}" x2="${map.nodes[e.b].x}" y2="${map.nodes[e.b].y}" ${extra}/>`;
    $('#mapwrap', root).innerHTML = `<svg id="map" viewBox="${x0} ${y0} ${x1 - x0} ${y1 - y0}" role="group" aria-label="Otopark haritası">
      <defs><pattern id="hatch" width=".8" height=".8" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width=".8" height=".8" fill="#fae3e1"/><rect width=".22" height=".8" fill="#eab3ae"/></pattern>
        <marker id="arrow" viewBox="0 0 10 10" refX="7" refY="5" markerWidth="1.5" markerHeight="1.5" markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0L10 5 0 10z" fill="var(--accent)"/></marker></defs>
      ${map.edges.map(e => L(e, 'road')).join('')}${map.edges.map(e => L(e, 'roadmid')).join('')}<g id="bad"></g>
      ${map.edges.map((e, i) => L(e, 'edgehit', `data-e="${i}" tabindex="0" role="button" aria-label="Yol ${e.a}–${e.b}" data-tip="Yol ${e.a}–${e.b}, ${e.w} m. Açmak veya kapatmak için tıklayın."`)).join('')}
      ${map.spaces.map((s, i) => `<g class="sp" data-s="${i}" tabindex="0" role="button" transform="translate(${s.x} ${s.y})"><rect class="slot" x="${-SW}" y="${-SH}" width="${2 * SW}" height="${2 * SH}" rx=".25"/><rect class="carbody" x="-.8" y="-1.9" width="1.6" height="3.8" rx=".35"/><text y=".37">${i + 1}</text></g>`).join('')}
      <g id="routes"></g><g id="cars"></g><g id="badges"></g>
      ${map.nodes.map(p => p.kind === 'entrance' || p.kind === 'exit' ? `<text class="gate" x="${p.x}" y="${p.y - 4}">${p.kind === 'exit' ? 'ÇIKIŞ' : 'GİRİŞ'}</text>` : '').join('')}</svg>`;
    $('#gates', root).innerHTML = map.entrances.map((e, i) => `<button class="primary" data-g="${i}">${map.entrances.length > 1 ? `${i + 1}. girişten araç` : 'Araç gönder'}</button>`).join('');
    cars.clear();
  }

  function render() {
    const s = state.stats, last = state.last;
    $('#stats', root).innerHTML = [['Toplam yer', s.total], ['Boş', s.free], ['Dolu', s.occupied], ['Rezerve', s.reserved], ['Hizmet dışı', s.blocked], ['Bekleyen araç', s.waiting], ['Ortalama rota', f(s.avgDistance, 0) + ' m']].map(([k, v]) => `<div><b>${v}</b><span>${k}</span></div>`).join('');
    $$('#mode button', root).forEach(b => b.setAttribute('aria-pressed', b.dataset.m === state.mode));
    $$('#speed button', root).forEach(b => b.setAttribute('aria-pressed', +b.dataset.v === state.speed));
    $('#auto', root).textContent = state.auto ? 'Sürekli trafiği durdur' : 'Sürekli trafik başlat';
    $$('#map .sp', root).forEach((g, i) => {
      const st = state.spaces[i], t = `${spaceName(i)}: ${STATE[st]}${state.plates[i] ? ', ' + state.plates[i] : ''}`;
      if (g.dataset.tip !== t) { g.setAttribute('class', 'sp ' + st); g.dataset.tip = t; g.setAttribute('aria-label', t); }
    });
    $('#bad', root).innerHTML = map.edges.map((e, i) => state.edges[i] ? closure(map.nodes[e.a], map.nodes[e.b]) : '').join('');
    // Her rota sunucunun hesapladigi noktalardan cizilir; yalnizca hedefe giden rotanin ucu yerin kenarinda biter.
    const routes = state.vehicles.filter(v => v.route.length > 1).map(v => ({ v, pts: v.state === 'enroute' ? trimToSpace(v.route, map.spaces[v.space]) : v.route }));
    const pl = (pts, cls, extra = '') => `<polyline class="${cls}" points="${pts.map(p => p.join(',')).join(' ')}" ${extra}/>`;
    $('#routes', root).innerHTML = routes.map(({ pts }) => pl(pts, 'route-case')).join('') +
      routes.map(({ v, pts }) => pl(pts, 'route ' + v.state, v.state === 'enroute' ? 'marker-end="url(#arrow)"' : '')).join('');
    const seen = new Set(), spots = new Map();
    for (const v of state.vehicles) {
      seen.add(v.id);
      let c = cars.get(v.id);
      if (!c) {
        const el = document.createElementNS('http://www.w3.org/2000/svg', 'g');
        el.innerHTML = '<rect class="b" x="-2" y="-.9" width="4" height="1.8" rx=".5"/><rect class="g" x=".4" y="-.7" width=".8" height="1.4" rx=".2"/>';
        $('#cars', root).append(el);
        c = { el, x: v.x, y: v.y }; cars.set(v.id, c);
      }
      if (c.h === undefined) c.h = v.heading;
      Object.assign(c, { sx: c.x, sy: c.y, tx: v.x, ty: v.y, sh: c.h, th: c.h + turn(c.h, v.heading), t: performance.now() });
      c.el.setAttribute('class', 'car ' + v.state + (v.queued ? ' queued' : ''));
      c.el.dataset.tip = `${v.plate}: ${v.queued ? 'giriş kapısında sırada' : VEH[v.state]}${v.state === 'enroute' ? ` (${spaceName(v.space)}, ${v.distance} m)` : ''}`;
      const key = `${Math.round(v.x * 2)},${Math.round(v.y * 2)}`;
      (spots.get(key) ?? spots.set(key, []).get(key)).push(v);
    }
    for (const [id, c] of cars) if (!seen.has(id)) { c.el.remove(); cars.delete(id); }
    // Ayni noktada duran araclar (kapida sira bekleyen ya da bos yer bekleyen) ust uste biner; sayisi rozetle gosterilir.
    $('#badges', root).innerHTML = [...spots.values()].filter(g => g.length > 1).map(g => {
      const v = g[g.length - 1];
      return `<g class="badge" transform="translate(${v.x + 1.7} ${v.y - 1.7})" data-tip="${esc(g.length + ' araç: ' + g.map(x => x.plate).join(', '))}"><circle r="1.05"/><text y=".4">${g.length}</text></g>`;
    }).join('');
    $('#last', root).innerHTML = '<h2>Son yer ataması</h2>' + (last ? `<dl class="kv">
      <dt>Araç</dt><dd>${esc(last.plate)}</dd><dt>Seçilen yer</dt><dd><b>${spaceName(last.space)}</b></dd><dt>Rota</dt><dd>${last.distance < 0 ? '–' : last.distance + ' m'}</dd>
      <dt>İşlemci döngüsü</dt><dd>${n(last.cycles)}</dd><dt>Yürütülen komut</dt><dd>${n(last.instructions)}</dd><dt>Yükleme döngüsü</dt><dd>${n(last.load)}</dd>
      <dt>Strateji</dt><dd><code>${esc(last.strategy)}</code></dd><dt>C++ referansı</dt><dd>${last.verified ? '<span class="tag good">✓ eşleşti</span>' : '<span class="tag bad">✗ farklı</span>'}</dd></dl>
      <p class="small" style="margin:10px 0 0"><a href="#simulasyon" id="watch">Bu hesabı işlemcide adım adım izle</a></p>` : '<p class="muted small" style="margin:0">Araç gönderildiğinde yer ve rota ParkISA işlemcisinde hesaplanır ve burada gösterilir.</p>');
    $('#log', root).innerHTML = state.events.map(e => `<li>${esc(e.text)}</li>`).join('') || '<li class="muted">Henüz olay yok.</li>';
  }
  function frame(t) {
    for (const c of cars.values()) {
      const k = Math.max(0, Math.min(1, (t - c.t) / 260));
      c.x = c.sx + (c.tx - c.sx) * k; c.y = c.sy + (c.ty - c.sy) * k; c.h = c.sh + (c.th - c.sh) * k;
      c.el.setAttribute('transform', `translate(${c.x} ${c.y}) rotate(${c.h})`);
    }
    raf = requestAnimationFrame(frame);
  }
  const act = guard(async path => { const my = ++seq, s = await post(path); if (alive && my === seq) { state = s; render(); } });
  async function poll() {
    const my = seq;
    try { const s = await api('state'); if (alive && my === seq) { state = s; render(); } }
    catch (e) { if (alive) $('#log', root).innerHTML = `<li>${esc(e.message)}</li>`; }
    if (alive) timer = setTimeout(poll, 250);
  }
  const reset = guard(async () => {
    const my = ++seq, s = await post(`reset?layout=${$('#layout', root).value}&occ=${Math.max(0, Math.min(100, +$('#occ', root).value || 0))}`), m = await api('map');
    if (alive && my === seq) { seq++; state = s; map = m; drawMap(); render(); }
  });

  function openSpace(i, g) {
    const st = state.spaces[i], pop = $('#pop', root), idle = [['occupy', 'Dolu yap'], ['block', 'Hizmet dışı bırak']];
    const acts = { free: idle, reserved: idle, occupied: [['release', 'Yeri boşalt']], blocked: [['unblock', 'Hizmete al']] }[st];
    pop.innerHTML = `<p><b>${spaceName(i)}</b>, ${STATE[st]}</p><div class="row">${acts.map(([a, t]) => `<button data-a="${a}">${t}</button>`).join('')}<button data-a="">Vazgeç</button></div>`;
    pop.hidden = false;
    const b = g.getBoundingClientRect(), c = pop.parentElement.getBoundingClientRect();
    pop.style.left = Math.max(6, Math.min(b.left - c.left, c.width - pop.offsetWidth - 6)) + 'px';
    pop.style.top = (b.bottom - c.top + 6) + 'px';
    pop.onclick = e => { const a = e.target.dataset.a; if (a === undefined) return; pop.hidden = true; if (a) act(`space?id=${i}&action=${a}`); g.focus(); };
    $('button', pop).focus();
  }
  root.addEventListener('click', e => {
    const t = e.target, sp = t.closest('.sp'), ed = t.closest('.edgehit');
    if (t.id === 'watch') { e.preventDefault(); return guard(async () => { await post('sim/load?mode=' + state.last.mode); location.hash = 'simulasyon'; })(); }
    if (sp) return openSpace(+sp.dataset.s, sp);
    if (!t.closest('#pop')) $('#pop', root).hidden = true;
    if (ed) return act('edge?id=' + ed.dataset.e);
    if (t.dataset.m) return act('mode?m=' + t.dataset.m);
    if (t.dataset.v) return act('speed?v=' + t.dataset.v);
    if (t.dataset.g) return act('vehicle?entrance=' + t.dataset.g);
    if (t.id === 't5') return act('traffic?in=5');
    if (t.id === 'o5') return act('traffic?out=5');
    if (t.id === 'auto') return act('auto?on=' + (state.auto ? 0 : 1));
    if (t.id === 'reset') return reset();
  });
  root.addEventListener('keydown', e => {
    if (e.key === 'Escape') $('#pop', root).hidden = true;
    if ((e.key === 'Enter' || e.key === ' ') && e.target.matches('.sp, .edgehit')) { e.preventDefault(); e.target.dispatchEvent(new MouseEvent('click', { bubbles: true })); }
  });
  $('#layout', root).value = map.preset;
  drawMap(); render(); timer = setTimeout(poll, 250); raf = requestAnimationFrame(frame);
  return () => { alive = false; clearTimeout(timer); cancelAnimationFrame(raf); };
}
