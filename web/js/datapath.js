// ParkISA veri yolu diyagrami. Etkin parcalar yalnizca CPU'nun urettigi mikro islem kayitlarindan belirlenir.
const box = (id, x, y, w, h, t, s = '', cls = '') => `<g class="c ${cls}" id="c-${id}"><rect class="box" x="${x}" y="${y}" width="${w}" height="${h}" rx="3"/><text class="t" x="${x + w / 2}" y="${y + h / 2 + (s ? -2 : 4)}">${t}</text>${s ? `<text class="s" x="${x + w / 2}" y="${y + h / 2 + 13}">${s}</text>` : ''}</g>`;
const mux = (id, x, y, w, h, t) => `<g class="c" id="c-${id}"><path class="box" d="M${x} ${y}l${w} 10v${h - 20}l${-w} 10z"/><text class="s" x="${x + w / 2}" y="${y - 5}">${t}</text></g>`;
// [kimlik, tur, yol, deger konumu, sinif]
const WIRES = [
  ['pc_imem', 'addr', 'M108 288H150', [110, 280]], ['pc_add4', 'addr', 'M128 288V215H182V184'], ['add4_pcmux', 'addr', 'M150 167H104'], ['pcmux_pc', 'addr', 'M72 184V260', [22, 235]],
  ['imem_ir', 'data', 'M260 288H300'], ['imem_pfb', 'data', 'M205 330V372', null, 'enh'], ['pfb_ir', 'data', 'M260 394H280V310H300', null, 'enh'],
  ['ir_dec', 'data', 'M342 250V206'], ['dec_cu', 'ctrl', 'M342 150V56H430'],
  ['ir_rs1', 'addr', 'M384 260H450', [404, 254]], ['ir_rs2', 'addr', 'M384 286H450', [404, 280]], ['ir_rd', 'addr', 'M384 314H450', [404, 308]],
  ['ir_imm', 'data', 'M342 330V430H620V346H640', [440, 424]], ['imm_badd', 'data', 'M620 346V158H640'], ['pc4_badd', 'addr', 'M182 150V120H612V142H640', [470, 114]],
  ['badd_pcmux', 'addr', 'M730 150H748V104H72V140', [300, 98]], ['rf_a', 'data', 'M580 250H640', [584, 243]], ['rf_b', 'data', 'M580 322H640', [584, 315]],
  ['muxa_alu', 'data', 'M674 262H730', [680, 255]], ['muxb_alu', 'data', 'M674 334H730', [680, 350]], ['alu_dmem', 'addr', 'M820 296H890', [826, 289]],
  ['alu_wb', 'data', 'M850 296V400H1036V328H1060', [900, 394]], ['alu_flags', 'ctrl', 'M775 248V202'], ['flags_cu', 'ctrl', 'M775 168V72H630'],
  ['b_store', 'data', 'M602 322V452H866V336H890', [700, 446]], ['dmem_wb', 'data', 'M1010 300H1060', [1014, 293]], ['a_wb', 'data', 'M608 250V210H1032V278H1060', [880, 203], 'enh'],
  ['c_wb', 'data', 'M580 358H592V484H1048V344H1060', [700, 478], 'enh'], ['wb_rf', 'data', 'M1100 308H1130V520H420V352H450', [700, 514]],
  ['c_ir', 'ctrl', 'M430 74H398V232H370V250'], ['c_rf', 'ctrl', 'M515 88V220'], ['c_alu', 'ctrl', 'M630 56H838V226H796V254'], ['c_dmem', 'ctrl', 'M630 44H950V246'], ['c_wbm', 'ctrl', 'M630 32H1080V263'], ['c_pc', 'ctrl', 'M430 36H50V141'],
];
export function diagram(enhanced, plain = false) {
  return `<svg class="dp ${enhanced ? 'enhanced' : ''} ${plain ? 'plain' : ''}" viewBox="10 10 1150 530" role="img" aria-label="ParkISA veri yolu ve kontrol yolu">
  <defs>${['data', 'addr', 'ctrl'].map(k => `<marker id="m-${k}" viewBox="0 0 8 8" refX="7" refY="4" markerWidth="8" markerHeight="8" orient="auto" markerUnits="userSpaceOnUse"><path d="M0 0l8 4-8 4z" fill="var(--${k})"/></marker>`).join('')}</defs>
  <path class="uni" d="M140 236H270V470H880V236H1020V502H140z" fill="none" stroke="#9aa5ae" stroke-dasharray="2 5"/><text class="s uni" x="150" y="494" style="text-anchor:start">Tek kapılı tümleşik bellek: komut ve veri aynı bellekte</text>
  ${WIRES.map(([id, k, d, , c = '']) => `<path class="w ${k} ${c}" id="w-${id}" d="${d}" marker-end="url(#m-${k})"/>`).join('')}
  ${mux('PCMUX', 40, 140, 64, 44, '')}<text class="s" x="72" y="166">PCSrc</text>${box('PC', 36, 260, 72, 56, 'PC')}${box('ADD4', 150, 150, 64, 34, '+4')}
  ${box('IMEM', 150, 246, 110, 84, 'Komut', 'belleği')}${box('PFB', 150, 372, 110, 44, 'Öngetirme', 'tamponu', 'enh')}${box('IR', 300, 250, 84, 80, 'IR', 'komut yazmacı')}${box('DEC', 300, 150, 84, 56, 'Çözücü')}
  ${box('CU', 430, 24, 200, 64, 'Kontrol birimi')}${box('RF', 450, 220, 130, 150, 'Yazmaç', 'öbeği, 16×32')}
  ${mux('MUXA', 640, 232, 34, 58, enhanced ? 'A / A×4' : 'A')}${mux('MUXB', 640, 306, 34, 58, 'B / imm')}${box('BADD', 640, 132, 90, 38, 'PC+4+ofs·4')}
  <g class="c" id="c-ALU"><path class="box" d="M730 236l90 26v68l-90 26v-46l14-14-14-14z"/><text class="t" x="784" y="300">ALU</text></g>${box('FLAGS', 735, 168, 80, 34, 'Z N V')}
  ${box('DMEM', 890, 246, 120, 110, 'Veri', 'belleği')}${mux('WBMUX', 1060, 258, 40, 104, '')}<text class="s" x="1080" y="382">WBSel</text>
  <g id="vals"></g></svg>`;
}
// Bir mikro islem kaydini etkin bloklara, hatlara ve hat degerlerine cevirir.
function active(e) {
  const c = [], w = {}, s = e.sig, hex = v => '0x' + (v >>> 0).toString(16).toUpperCase();
  switch (e.stage) {
    case 'FETCH':
      c.push('IR', e.fromPrefetch ? 'PFB' : 'IMEM'); w.c_ir = '';
      if (e.fromPrefetch) w.pfb_ir = ''; else { c.push('PC'); w.pc_imem = hex(e.pc); w.imem_ir = ''; }
      break;
    case 'DECODE': c.push('IR', 'DEC', 'CU'); w.ir_dec = ''; w.dec_cu = ''; break;
    case 'OPREAD':
      c.push('RF'); w.c_rf = '';
      if (e.regA >= 0) { w.ir_rs1 = 'R' + e.regA; w.rf_a = e.valA; }
      if (e.regB >= 0) { w.ir_rs2 = 'R' + e.regB; w.rf_b = e.valB; }
      break;
    case 'EXEC':
      if (s.ALUEnable) {
        c.push('ALU'); w.c_alu = '';
        if (s.ALUSrcA !== '-') { c.push('MUXA'); w.muxa_alu = e.aluA; }
        if (s.ALUSrcB !== '-') { c.push('MUXB'); w.muxb_alu = e.aluB; if (s.ALUSrcB === 'IMM') w.ir_imm = e.aluB | 0; }
        if (s.FlagWrite) { c.push('FLAGS'); w.alu_flags = ''; }
      }
      if (s.Branch || s.Jump) {
        c.push('BADD', 'CU'); w.pc4_badd = hex(e.pc + 4); w.ir_imm ??= ''; w.imm_badd = '';
        if (s.Branch && !s.ALUEnable) { c.push('FLAGS'); w.flags_cu = ''; }
      }
      break;
    case 'MEM': c.push('DMEM'); w.c_dmem = ''; w.alu_dmem = hex(e.memAddr); if (s.MemWrite) w.b_store = e.memData; break;
    case 'WB': case 'WB2':
      c.push('WBMUX', 'RF'); w.c_wbm = ''; w.wb_rf = e.wbVal; w.ir_rd = 'R' + e.wbReg;
      w[{ ALU: 'alu_wb', MEM: 'dmem_wb', REGA: 'a_wb', REGC: 'c_wb' }[s.WBSel]] = e.wbVal; break;
    case 'PCUPD':
      c.push('PC'); if (!s.PCWrite) break;
      c.push('PCMUX'); w.c_pc = ''; w.pcmux_pc = hex(e.nextPc);
      if (s.PCSrc === 'HEDEF') { c.push('BADD'); w.badd_pcmux = hex(e.target); } else { c.push('ADD4'); w.pc_add4 = ''; w.add4_pcmux = ''; }
      if (e.prefetchIssued) { c.push('IMEM', 'PFB'); w.imem_pfb = ''; }
      break;
  }
  return { c, w };
}
export function highlight(svg, events) {
  svg.querySelectorAll('.on').forEach(x => x.classList.remove('on'));
  const vals = {};
  for (const e of events) {
    const a = active(e);
    a.c.forEach(id => svg.querySelector('#c-' + id)?.classList.add('on'));
    for (const [id, v] of Object.entries(a.w)) { svg.querySelector('#w-' + id)?.classList.add('on'); if (v !== '') vals[id] = v; }
  }
  svg.querySelector('#vals').innerHTML = WIRES.filter(([id, , , p]) => p && id in vals).map(([id, , , p]) => `<text class="v" x="${p[0]}" y="${p[1]}">${vals[id]}</text>`).join('');
}
