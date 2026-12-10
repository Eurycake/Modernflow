// Node replacement for tools/gen_translations.py (no Python on this machine).
// Reads reference/vpk_extracted/translations/*.lua and writes
// src/core/lang_keys.h + assets/DATA/lang/<CODE>.mfl
const fs = require('fs');
const path = require('path');

const TRANS = 'reference/vpk_extracted/translations';
const OUT_HDR = 'src/core/lang_keys.h';
const OUT_LANG = 'assets/DATA/lang';

function unescape(s) {
  let out = '';
  for (let i = 0; i < s.length; i++) {
    const ch = s[i];
    if (ch === '\\' && i + 1 < s.length) {
      const n = s[i + 1];
      if (n === 'n') { out += '\n'; i++; }
      else if (n === 'r') { out += '\r'; i++; }
      else if (n === 't') { out += '\t'; i++; }
      else { out += n; i++; }
      continue;
    }
    out += ch;
  }
  return out;
}

function parseLua(file) {
  const text = fs.readFileSync(file, 'utf8');
  const map = new Map();
  const pat = /\[\s*"((?:[^"\\]|\\.)*)"\s*\]\s*=\s*"((?:[^"\\]|\\.)*)"/g;
  let m;
  while ((m = pat.exec(text))) map.set(unescape(m[1]), unescape(m[2]));
  return map;
}

fs.mkdirSync(OUT_LANG, { recursive: true });

const files = fs.readdirSync(TRANS).filter(f => f.endsWith('.lua')).sort();
const langs = new Map();
const allKeys = [];
const seen = new Set();

const en = parseLua(path.join(TRANS, 'EN.lua'));
for (const k of en.keys()) { seen.add(k); allKeys.push(k); }

for (const f of files) {
  const code = path.basename(f, '.lua');
  const m = parseLua(path.join(TRANS, f));
  langs.set(code, m);
  for (const k of m.keys()) {
    if (!seen.has(k)) { seen.add(k); allKeys.push(k); }
  }
}

const header = [
  '#ifndef MODERNFLOW_LANG_KEYS_H',
  '#define MODERNFLOW_LANG_KEYS_H',
  '',
  `#define MF_LANG_KEY_COUNT ${allKeys.length}`,
  '',
  'typedef enum {',
];
for (let i = 0; i < allKeys.length; i++) {
  let ident = allKeys[i].replace(/[^A-Za-z0-9_]/g, '_');
  if (/^[0-9]/.test(ident)) ident = 'K_' + ident;
  header.push(`    LK_${ident} = ${i},`);
}
header.push('    LK_COUNT', '} LangKey;', '', '#endif /* MODERNFLOW_LANG_KEYS_H */', '');
fs.writeFileSync(OUT_HDR, header.join('\n'), 'utf8');

let written = 0;
for (const [code, map] of langs) {
  const chunks = [];
  let off = 0;
  const offsets = [];
  for (const k of allKeys) {
    const val = map.has(k) ? map.get(k) : (en.has(k) ? en.get(k) : k);
    offsets.push(off);
    const buf = Buffer.from(val, 'utf8');
    chunks.push(buf, Buffer.from([0]));
    off += buf.length + 1;
  }
  const head = Buffer.alloc(8 + offsets.length * 4);
  head.write('MFL1', 0, 'ascii');
  head.writeUInt32LE(allKeys.length, 4);
  offsets.forEach((o, i) => head.writeUInt32LE(o, 8 + i * 4));
  fs.writeFileSync(path.join(OUT_LANG, code + '.mfl'), Buffer.concat([head, ...chunks]));
  written++;
}
console.log(`Generated ${OUT_HDR} (${allKeys.length} keys) and ${written} .mfl files.`);
