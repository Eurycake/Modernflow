// Append new UI strings to the reference translation files.
const fs = require('fs');
const path = require('path');

const TRANS = 'reference/vpk_extracted/translations';
const CODES = ['EN', 'EN_USA', 'DE', 'FR', 'IT', 'SP', 'PT', 'PT_BR', 'NL', 'SW', 'DA', 'NO', 'FI', 'PL', 'RU', 'TR', 'HU', 'JA', 'KO', 'CN_T', 'CN_S'];

const rows = [
  ...require('./_keys_settings.js'),
  ...require('./_keys_details.js'),
  ...require('./_keys_common.js'),
];

// Skip rows that carry no real translation (only "-").
const clean = rows.filter(r => r.slice(1).some(v => v !== '-'));
if (clean.length !== rows.length) console.log('skipped ' + (rows.length - clean.length) + ' empty rows');

function esc(v) {
  return v.replace(/\\/g, '\\\\').replace(/"/g, '\\"');
}

// Rows hold: key, EN, DE, FR, IT, ES, PT, PT_BR, NL, SV, DA, NO, FI, PL, RU, TR, HU, JA, KO, CN_T, CN_S
// EN_USA uses the EN text, so map the language code to its column.
function col(code) {
  if (code === 'EN' || code === 'EN_USA') return 1;
  return CODES.indexOf(code);
}

function stripOld(text) {
  const i = text.lastIndexOf('-- ModernFlow C UI');
  if (i < 0) return text;
  return text.slice(0, i).replace(/\s*$/, '') + '\n\n}\n';
}

let added = 0;
for (let ci = 0; ci < CODES.length; ci++) {
  const code = CODES[ci];
  const file = path.join(TRANS, code + '.lua');
  let text = stripOld(fs.readFileSync(file, 'utf8'));
  const existing = new Set();
  const pat = /\[\s*"((?:[^"\\]|\\.)*)"\s*\]/g;
  let m;
  while ((m = pat.exec(text))) existing.add(m[1]);

  const lines = [];
  for (const r of clean) {
    const key = r[0];
    if (existing.has(key)) continue;
    let val = r[col(code)];
    if (val === '-' || val === undefined || val === '') val = r[1];
    lines.push(`["${key}"] = "${esc(val)}",`);
  }
  if (!lines.length) continue;

  const idx = text.lastIndexOf('}');
  if (idx < 0) throw new Error('no closing brace in ' + file);
  text = text.slice(0, idx) + '\n-- ModernFlow C UI\n' + lines.join('\n') + '\n' + text.slice(idx);
  fs.writeFileSync(file, text, 'utf8');
  added += lines.length;
  console.log(code + ': +' + lines.length);
}

// Japanese (Ryukyu) uses the Japanese text for these new strings.
const ja = fs.readFileSync(path.join(TRANS, 'JA.lua'), 'utf8');
let jaryu = stripOld(fs.readFileSync(path.join(TRANS, 'JA_ryu.lua'), 'utf8'));
const have = new Set();
const pat2 = /\[\s*"((?:[^"\\]|\\.)*)"\s*\]/g;
let m2;
while ((m2 = pat2.exec(jaryu))) have.add(m2[1]);
const copy = clean.filter(r => !have.has(r[0])).map(r => {
  const hit = ja.match(new RegExp('\\["' + r[0].replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '"\\]\\s*=\\s*"((?:[^"\\\\]|\\\\.)*)"'));
  return `["${r[0]}"] = "${hit ? hit[1] : esc(r[1])}",`;
});
if (copy.length) {
  const idx = jaryu.lastIndexOf('}');
  jaryu = jaryu.slice(0, idx) + '\n-- ModernFlow C UI\n' + copy.join('\n') + '\n' + jaryu.slice(idx);
  fs.writeFileSync(path.join(TRANS, 'JA_ryu.lua'), jaryu, 'utf8');
  console.log('JA_ryu: +' + copy.length);
}
console.log('total lines added: ' + added);
