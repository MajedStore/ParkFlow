// Bagimsiz SVG grafikleri. Degerler data-tip ile ipucunda, ayrica tablolarda verilir.
import { esc, n, f } from './util.js';
const compact = v => v >= 1e6 ? f(v / 1e6, 0) + ' milyon' : v >= 1e3 ? f(v / 1e3, 0) + ' bin' : n(v);

// Yatay logaritmik nokta grafigi. rows: {name, pts:[{v,color,shape,label}]}
export function dotPlot(rows, label) {
  const W = 900, L = 190, R = 24, rh = 34, H = rows.length * rh + 50, all = rows.flatMap(r => r.pts.map(p => p.v));
  const lo = Math.log10(Math.min(...all)) - .08, hi = Math.log10(Math.max(...all)) + .08, x = v => L + (Math.log10(v) - lo) / (hi - lo) * (W - L - R);
  const ticks = [];
  for (let e = 0; e <= 8; e++) for (const m of [1, 2, 5]) { const t = m * 10 ** e, l = Math.log10(t); if (l >= lo && l <= hi) ticks.push(t); }
  return `<svg class="chart" style="max-width:${W}px" viewBox="0 0 ${W} ${H}" role="img" aria-label="${esc(label)}">${ticks.map(t => `<line class="ax" x1="${x(t)}" x2="${x(t)}" y1="6" y2="${H - 42}"/><text x="${x(t)}" y="${H - 26}" text-anchor="middle">${compact(t)}</text>`).join('')}<text x="${W - R}" y="${H - 6}" text-anchor="end">${esc(label)}</text>
  ${rows.map((r, i) => {
    const y = 24 + i * rh, v = r.pts.map(p => p.v);
    return `<text x="${L - 14}" y="${y + 4}" text-anchor="end">${esc(r.name)}</text><line x1="${x(Math.min(...v))}" x2="${x(Math.max(...v))}" y1="${y}" y2="${y}" stroke="#c3ccd3" stroke-width="2"/>${r.pts.map(p => `<g data-tip="${esc(`${r.name}\n${p.label}: ${n(p.v)} döngü`)}"><circle cx="${x(p.v)}" cy="${y}" r="12" fill="transparent"/>${p.shape === 'd' ? `<path d="M${x(p.v)} ${y - 10}l10 10-10 10-10-10z" fill="none" stroke="${p.color}" stroke-width="2"/>` : `<circle cx="${x(p.v)}" cy="${y}" r="6" fill="${p.color}" stroke="#fff" stroke-width="2"/>`}</g>`).join('')}`;
  }).join('')}</svg>`;
}
// Tek olculu yatay cubuk. rows: {name, v, text, tip, color?}
export function bars(rows, { L = 270, color = '#5b7f9e', label = '' } = {}) {
  const W = 860, R = 90, rh = 32, H = rows.length * rh + 8, max = Math.max(...rows.map(r => r.v), 1e-9);
  return `<svg class="chart" style="max-width:860px" viewBox="0 0 ${W} ${H}" role="img" aria-label="${esc(label)}"><line class="ax" x1="${L}" x2="${L}" y1="2" y2="${H - 4}"/>${rows.map((r, i) => {
    const y = 6 + i * rh, b = Math.max(0, r.v / max * (W - L - R)), q = Math.min(4, b);
    return `<g data-tip="${esc(r.tip || r.name + ': ' + r.text)}"><rect x="0" y="${y - 4}" width="${W}" height="${rh}" fill="transparent"/><text x="${L - 10}" y="${y + 14}" text-anchor="end">${esc(r.name)}</text><path d="M${L} ${y}h${b - q}q${q} 0 ${q} ${q}v${20 - 2 * q}q0 ${q} ${-q} ${q}h${q - b}z" fill="${r.color || color}"/><text class="val" x="${L + b + 7}" y="${y + 14}">${esc(r.text)}</text></g>`;
  }).join('')}</svg>`;
}
// Tahmin-olcum sacilimi (iki eksen de logaritmik ve ayni olcekte)
export function scatter(points) {
  const W = 460, P = 58, vals = points.flatMap(p => [p[0], p[1]]), lo = Math.log10(Math.min(...vals)) - .05, hi = Math.log10(Math.max(...vals)) + .05;
  const s = v => (Math.log10(v) - lo) / (hi - lo) * (W - P - 14), X = v => P + s(v), Y = v => W - P - s(v), ticks = [1e2, 1e3, 1e4, 1e5].filter(t => Math.log10(t) > lo && Math.log10(t) < hi);
  return `<svg class="chart" style="max-width:520px" viewBox="0 0 ${W} ${W}" role="img" aria-label="Tahmin edilen ve ölçülen döngü saçılımı">${ticks.map(t => `<line class="ax" x1="${X(t)}" x2="${X(t)}" y1="14" y2="${W - P}"/><line class="ax" x1="${P}" x2="${W - 14}" y1="${Y(t)}" y2="${Y(t)}"/><text x="${X(t)}" y="${W - P + 18}" text-anchor="middle">${compact(t)}</text><text x="${P - 8}" y="${Y(t) + 4}" text-anchor="end">${compact(t)}</text>`).join('')}
  <line x1="${P}" y1="${W - P}" x2="${W - 14}" y2="14" stroke="var(--ref)" stroke-width="1.5" stroke-dasharray="6 4"/><text x="${W - 64}" y="30" text-anchor="end">tahmin = ölçüm</text>
  ${points.map(p => `<g data-tip="Tahmin: ${n(p[0])}&#10;Ölçüm: ${n(p[1])}"><circle cx="${X(p[0])}" cy="${Y(p[1])}" r="4" fill="var(--mC)" fill-opacity=".55" stroke="#fff" stroke-width=".8"/></g>`).join('')}
  <text x="${(W + P) / 2}" y="${W - 16}" text-anchor="middle">Tahmini toplam döngü</text><text transform="translate(12 ${(W - P) / 2}) rotate(-90)" text-anchor="middle">Ölçülen toplam döngü</text></svg>`;
}
