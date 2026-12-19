// 32 bitlik komutun alan alan gosterimi. Genislikler src/architecture/isa.cpp encode() ile aynidir.
const FIELDS = {
  N: [['op', 6], ['', 26]], R3: [['op', 6], ['rd', 4], ['rs1', 4], ['rs2', 4], ['', 14]], R2: [['op', 6], ['rd', 4], ['rs1', 4], ['', 18]],
  C2: [['op', 6], ['', 4], ['rs1', 4], ['rs2', 4], ['', 14]], I: [['op', 6], ['rd', 4], ['rs1', 4], ['imm18', 18]], LI: [['op', 6], ['rd', 4], ['', 4], ['imm18', 18]],
  M: [['op', 6], ['rd', 4], ['rs1', 4], ['imm18', 18]], MX: [['op', 6], ['rd', 4], ['rs1', 4], ['imm18', 18]], J: [['op', 6], ['off26', 26]],
  CB: [['op', 6], ['ra', 4, 'rd'], ['rb', 4, 'rs1'], ['off18', 18]], CM: [['op', 6], ['rd', 4], ['rs1', 4], ['rs2', 4], ['rx', 4], ['', 10]],
};
export function bitFields(bin, fmt) {
  const bits = bin.replace(/[^01]/g, '');
  let p = 0;
  return `<div class="bits">${FIELDS[fmt].map(([name, w, c]) => { const b = bits.slice(p, p + w); p += w; return `<span class="${name ? c || name : ''}">${b}<small>${name || 'ayrılmış'}</small></span>`; }).join('')}</div>`;
}
