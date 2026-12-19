// Yonlendirici: adres cubugundaki #bolum -> ilgili modul.
import { $, $$, esc } from './util.js';
import * as parking from './parking.js';
import * as academic from './academic.js';
import * as sim from './sim.js';
import * as perf from './perf.js';

const routes = {
  'otopark': parking.show, 'mimari': academic.architecture, 'komut-seti': academic.isa, 'assembly': academic.assembly,
  'yapay-zeka': academic.ai, 'akis': academic.flow, 'simulasyon': sim.show, 'performans': perf.show,
};
let leave = null, token = 0;
async function go() {
  const id = location.hash.slice(1) in routes ? location.hash.slice(1) : 'otopark';
  const mine = ++token;
  if (leave) { leave(); leave = null; }
  $$('.side a').forEach(a => { const on = a.getAttribute('href') === '#' + id && !a.classList.contains('brand'); a.classList.toggle('on', on); on ? a.setAttribute('aria-current', 'page') : a.removeAttribute('aria-current'); });
  const root = document.createElement('div');
  root.innerHTML = '<p class="muted">Yükleniyor…</p>';
  $('#view').replaceChildren(root); scrollTo(0, 0);
  try {
    const off = await routes[id](root);
    if (mine === token) leave = off || null; else if (off) off();
  } catch (e) { root.innerHTML = `<div class="card"><h2>Bu bölüm yüklenemedi</h2><p>${esc(e.message)}</p></div>`; }
}
addEventListener('hashchange', go);
go();
