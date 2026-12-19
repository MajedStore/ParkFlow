// Ortak yardimcilar: API cagrisi, guvenli HTML, sayi bicimi, ipucu ve hata bildirimi.
export const $ = (s, r = document) => r.querySelector(s);
export const $$ = (s, r = document) => [...r.querySelectorAll(s)];
export const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const nf = new Intl.NumberFormat('tr-TR');
export const n = v => nf.format(Math.round(v));
export const f = (v, d = 2) => new Intl.NumberFormat('tr-TR', { minimumFractionDigits: d, maximumFractionDigits: d }).format(v);
export const pct = (v, d = 1) => '%' + f(v * 100, d);
export const spaceName = i => i < 0 ? 'yok' : 'P' + (i + 1);

let toastTimer;
export function toast(msg) {
  const t = $('#toast'); t.textContent = msg; t.hidden = false;
  clearTimeout(toastTimer); toastTimer = setTimeout(() => { t.hidden = true; }, 4500);
}
export async function api(path, opts) {
  let r;
  try { r = await fetch('/api/' + path, opts); }
  catch { throw new Error('ParkFlow sunucusuna ulaşılamıyor. start.bat penceresinin açık olduğunu kontrol edin.'); }
  const j = await r.json();
  if (!r.ok) throw new Error(j.error || 'İstek başarısız');
  return j;
}
export const post = (path, body) => api(path, { method: 'POST', body });
// Olay isleyicilerinde hatayi kullaniciya gosterir.
export const guard = fn => async (...a) => { try { return await fn(...a); } catch (e) { toast(e.message); } };

// data-tip tasiyan her oge icin fare ve klavye ipucu
const tip = $('#tip');
function showTip(el, x, y) {
  tip.textContent = el.dataset.tip; tip.hidden = false;
  const b = tip.getBoundingClientRect();
  tip.style.left = Math.max(6, Math.min(x + 14, innerWidth - b.width - 8)) + 'px';
  tip.style.top = (y + 16 + b.height > innerHeight ? y - b.height - 10 : y + 16) + 'px';
}
document.addEventListener('pointermove', e => { const el = e.target.closest?.('[data-tip]'); el ? showTip(el, e.clientX, e.clientY) : tip.hidden = true; });
document.addEventListener('focusin', e => { const el = e.target.closest?.('[data-tip]'); if (el) { const b = el.getBoundingClientRect(); showTip(el, b.left, b.bottom - 10); } });
document.addEventListener('focusout', () => { tip.hidden = true; });

// Assembly/makine kodu listesi. rows: {text, hex, bin, labels, line, custom}
export function codeTable(rows, { bin = false, comments = null, profile = null } = {}) {
  let h = '', last = -1;
  rows.forEach((r, i) => {
    for (const l of r.labels) h += `<tr class="lab"><td></td><td colspan="5">${esc(l)}:</td></tr>`;
    const cm = comments && r.line !== last && r.line >= 0 ? comments[r.line].trim() : '';
    last = r.line;
    h += `<tr data-i="${i}" data-line="${r.line}" class="${r.custom ? 'cust' : ''}"><td>${(i * 4).toString(16).toUpperCase().padStart(4, '0')}</td><td>${r.hex.slice(2)}</td>${bin ? `<td>${r.bin}</td>` : ''}<td class="t">${esc(r.text)}</td>${profile ? `<td style="text-align:right">${n(profile[i])}×</td>` : ''}${comments ? `<td class="cm">${esc(cm)}</td>` : ''}</tr>`;
  });
  return `<div class="code" tabindex="0"><table><tbody>${h}</tbody></table></div>`;
}
